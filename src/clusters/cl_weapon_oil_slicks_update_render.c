// cluster-entries: weapon_oil_slicks_update_render
/* Installed cluster weapon_oil_slicks_update_render (tools/cluster_install.py from output/cluster_pilot_j1/weapon_oil_slicks_update_render.c); entries are patched at their original addresses by build_overlay.py --clusters. */
#include "mfl_tier2.h"
#include "mfl_fix.h"
/*004757a0*/ extern int get_viewport_camera_matrix();
/*00481fd0*/ extern double random_range();
/*00486840*/ extern int particles_set_color();
/*00486860*/ extern int gfx_set_fx_matrix();
/*004868d0*/ extern int gfx_set_params_6c5124();
/*00486b50*/ extern int particles_add();
/*00486c40*/ extern int particles_flush();
/*00498fe0*/ extern int fx_decal_stamp_matrix(RwReal *param_2, float param_3, int param_4);
/*0049fd50*/ extern int fx_smoke_particle_spawn_tinted();
/*004b2b48*/ extern int _ftol();
/*004d3d40*/ extern int MatrixOrthoNormalize_004d3d50();
/*004d46e0*/ extern RwMatrix * RwMatrixScale(RwMatrix *p0, struct RwV3d *p1, enum RwOpCombineType p2);
/*004d4870*/ extern RwMatrix * RwMatrixTranslate(RwMatrix *p0, struct RwV3d *p1, enum RwOpCombineType p2);
/*004d5670*/ extern struct RwV3d * RwV3dTransformPoints(struct RwV3d *p0, struct RwV3d *p1, RwInt32 p2, RwMatrix *p3);
/*005dd330*/ extern float float_1_0;
/*005dd340*/ extern float k_f_0_5;
/*005dda24*/ extern float k_f_0_75;
/*005e64a4*/ extern float k_f_0;
/*005de1d0*/ extern float k_f_1_25;
/*005de25c*/ extern float k_f_0_005;
/*005de270*/ extern float k_f_n0_1;
/*005df458*/ extern float k_f_200;
/*005df7dc*/ extern float k_f_0_995;
/*005dec28*/ extern float k_f_220;
/*005df5c4*/ extern float k_f_35;
/*005df7e4*/ extern float k_f_81;
/*005df7e0*/ extern float k_f_0_012345679;
/*005ddb28*/ extern float k_f_128;
/*005ddb0c*/ extern float k_f_15;
/*005df7e8*/ extern float k_f_n0_02;
/*005df7ec*/ extern float k_f_0_014285714;
/*006a6250*/ extern undefined4 g_weapon_oil_6a6250;
/*006a7c38*/ extern undefined g_weapon_6a7c38;
/*006a7ce8*/ extern undefined g_weapon_6a7ce8;
/*006a7d28*/ extern undefined1 g_weapon_6a7d28;
/*007ef7f4*/ extern float g_tick_seconds;
static int weapon_oil_register_trigger_sphere_r(void *slick_age_ptr);
extern void weapon_oil_register_trigger_sphere(void);
__declspec(naked) int weapon_oil_register_trigger_sphere_r(void *slick_age_ptr)
{
    __asm {
        mov eax, dword ptr [esp + 4]
        call weapon_oil_register_trigger_sphere
        ret
    }
}

/* Submit the oil decal and its shine to the native particle pools.
   The camera still controls the texture coordinates and shine opacity. */
static void oil_visual_submit(const RwMatrix *base, float life, float size)
{
  RwMatrix matrix = *base;
  RwV3d scale = {size, size, size};
  RwV3d lift, corners[4] = {
    {0.5f, -0.5f, 0.0f}, {-0.5f, -0.5f, 0.0f}, {-0.5f, 0.5f, 0.0f}, {0.5f, 0.5f, 0.0f}
  };
  const RwMatrix *camera;
  float uv[8];
  unsigned char color[4] = {0x80, 0x80, 0x80, 0xff};
  double dx, dy, dz, distance_sq;
  double u, v;
  int i;

  RwMatrixScale(&matrix,&scale,rwCOMBINEPRECONCAT);
  color[3] = (byte)(int)((float_1_0 - life) * k_f_220 + k_f_35);
  particles_set_color(color);
  gfx_set_fx_matrix(&matrix);
  particles_add(&g_weapon_6a7ce8);

  matrix = *base;
  lift.x = matrix.at.x * k_f_n0_02;
  lift.y = matrix.at.y * k_f_n0_02;
  lift.z = matrix.at.z * k_f_n0_02;
  RwMatrixTranslate(&matrix,&lift,rwCOMBINEPOSTCONCAT);
  camera = (const RwMatrix *)get_viewport_camera_matrix(0);
  dx = (double)camera->pos.x - (double)matrix.pos.x;
  dy = (double)camera->pos.y - (double)matrix.pos.y;
  dz = (double)camera->pos.z - (double)matrix.pos.z;
  distance_sq = dx * dx + dy * dy;
  distance_sq += dz * dz;
  if (distance_sq > (double)k_f_81)
    distance_sq = (double)k_f_81;
  color[0] = color[1] = color[2] = 0xff;
  color[3] = (byte)(int)(distance_sq * k_f_0_012345679 * k_f_128 + k_f_15);
  RwV3dTransformPoints(corners,corners,4,&matrix);
  u = (double)(camera->pos.x * k_f_n0_1 - camera->at.x);
  v = (double)(camera->pos.z * k_f_n0_1 + camera->at.y);
  for (i = 0; i < 4; ++i) {
    double corner_u = (double)corners[i].x * k_f_0_5 + u;
    double corner_v = (double)corners[i].z * k_f_0_5 + v;
    uv[i * 2] = (float)(corner_u + k_f_0_5);
    uv[i * 2 + 1] = (float)(corner_v + k_f_0_5);
  }
  particles_set_color(color);
  gfx_set_params_6c5124(uv);
  gfx_set_fx_matrix(&matrix);
  particles_add(&g_weapon_6a7c38);
}

static void flush_oil_visuals(void)
{
  particles_flush(&g_weapon_6a7ce8);
  particles_flush(&g_weapon_6a7c38);
}

#if MFL_FIX_DEVELOPER_NETPLAY
void mfl_submit_oil_visual(const RwMatrix *matrix, float life, float size)
{
  oil_visual_submit(matrix, life, size);
}

void mfl_flush_oil_visuals(void)
{
  flush_oil_visuals();
}
#endif

/* weapon_oil_slicks_update_render */

/* "updates and renders the oil slicks: camera relative matrices, particles and the slippery area"
    */

void weapon_oil_slicks_update_render(void)

{
  float *slick_age_ptr;
  byte live_byte;
  float t_val;
  float one;
  undefined4 ortho_result;
  byte live_bit;
  RwReal *slick;
  int slot;
  float10 rand_val;
  struct {
    undefined1 smoke_color_r;
    undefined1 smoke_color_g;
    undefined1 smoke_color_b;
    undefined1 smoke_color_a;
    float smoke_pos_x;
    RwReal smoke_pos_y;
    RwReal smoke_pos_z;
    int slot_index;
    RwReal ortho_matrix[16];
  } frame;

  /* 26 floats per slick record (g_weapon_oil_6a6250): matrix at +0, age at -6, life fraction at -5, scale at -1; liveness bitmap g_weapon_6a7d28 */
  slot = 0;
  frame.slot_index = 0;
  slick = (RwReal *)&g_weapon_oil_6a6250;
  do {
    live_byte = (&g_weapon_6a7d28)[slot >> 3];
    live_bit = (byte)slot & 7;
    if ((live_byte & (byte)(1 << live_bit)) == 0) {
LAB_00463233:
      slot = frame.slot_index + 1;
      slick = slick + 0x1a;
      frame.slot_index = slot;
    }
    else {
      slick_age_ptr = slick + -6;
      t_val = g_tick_seconds + *slick_age_ptr;
      *slick_age_ptr = t_val;
      one = float_1_0;
      t_val = t_val * k_f_0_014285714;
      /* life fraction = age / 70 s; scale grows quickly (x200) then slowly */
      slick[-5] = t_val;
      if (!(t_val > one)) {      /* NaN stays in range (original: fcom / test ah,0x41 / jne; test ah,5 / jp) */
        if (!(t_val < k_f_0_005)) {
          t_val = t_val * k_f_0_5 + k_f_1_25;
        }
        else {
          t_val = t_val * k_f_200;      /* one product per statement: cl would fold (200 * 1.25) first */
          t_val = t_val * k_f_1_25;
        }
        slick[-1] = t_val;
        oil_visual_submit((const RwMatrix *)slick,slick[-5],slick[-1]);
        weapon_oil_register_trigger_sphere_r((void *)slick_age_ptr);
        if ((*(int *)&slick[0x12] == 0) && (*(int *)&slick[0x10] == 1)) {
          t_val = slick[0x11] - g_tick_seconds;
          slick[0x11] = t_val;
          if (t_val <= k_f_0) {
            ortho_result = MatrixOrthoNormalize_004d3d50(frame.ortho_matrix,slick);
            fx_decal_stamp_matrix(frame.ortho_matrix,1.2,1);
            *(int *)&slick[0x12] = 1;
            slick[0x10] = 0.0;
            slick[0x11] = 0.1;
          }
        }
        if ((*(int *)&slick[0x12] == 1) && (slick[-5] < k_f_0_75)) {
          frame.smoke_color_r = 0x20;
          frame.smoke_color_g = 0x20;
          frame.smoke_color_b = 0x20;
          frame.smoke_color_a = 200;
          rand_val = (float10)random_range(0,0x3f800000);
          if ((float10)k_f_0_995 < rand_val) {
            frame.smoke_pos_x = slick[0xc];
            frame.smoke_pos_y = slick[0xd];
            frame.smoke_pos_z = slick[0xe];
            rand_val = (float10)random_range(0xbdcccccd,0x3dcccccd);
            frame.smoke_pos_x = (float)(rand_val + (float10)frame.smoke_pos_x);
            rand_val = (float10)random_range(0xbdcccccd,0x3dcccccd);
            frame.smoke_pos_y = (RwReal)(rand_val + (float10)frame.smoke_pos_y);
            rand_val = (float10)random_range(0xbdcccccd,0x3dcccccd);
            frame.smoke_pos_z = (RwReal)(rand_val + (float10)frame.smoke_pos_z);
            fx_smoke_particle_spawn_tinted(&frame.smoke_pos_x,0x3ecccccd,&frame.smoke_color_r,0x40a00000,0x3f000000);
          }
        }
        goto LAB_00463233;
      }
      (&g_weapon_6a7d28)[slot >> 3] = ~('\x01' << live_bit) & live_byte;
    }
    if ((int)&g_weapon_6a7c38 + 0x17 < (int)slick) {
      flush_oil_visuals();
      return;
    }
  } while( true );
}

