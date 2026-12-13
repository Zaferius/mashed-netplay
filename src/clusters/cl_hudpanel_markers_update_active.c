// cluster-entries: hudpanel_markers_update_active
/* Installed cluster hudpanel_markers_update_active (tools/cluster_install.py from output/cluster_pilot_zx/hudpanel_markers_update_active.c); entries are patched at their original addresses by build_overlay.py --clusters. */
#include "mfl_tier2.h"
#include "mfl_fix.h"
typedef struct HudMarker HudMarker; /* defined in clusters/cl_hudpanel_marker_place.c */
/* DECLS-BEGIN */
/* DECLS-END */
/*0041be50*/ extern int hudpanel_particles_flush(void);
/*0041d050*/ extern int hudpanel_markers_update_all_slots();
/*00486c40*/ extern int particles_flush();
extern int menu_markers_enabled_for_event(void);
/*00658450*/ extern undefined g_hudpanel_658450[0x1000];
/*006584f8*/ extern undefined g_hudpanel_6584f8;
/*00658538*/ extern undefined g_hudpanel_658538[0x1000];

extern char g_load_6586e8[];

#define MARKER_SLOT_STRIDE (0x6c)
#define MARKER_SLOT_ACTIVE_OFFSET (0x34)
#define MARKER_ENTRY_STRIDE (0x54)

/* hudpanel_markers_update_active
 * Per-frame HUD marker update. Does nothing unless menu_markers_enabled_for_event()
 * returns nonzero. Takes no parameters and returns nothing.
 * (was: "for each active 0x6C byte slot from 0x658538 when ui_fn_4353e0 is set")
 */

static int hudpanel_cursor_update_r(float * p0);
extern void hudpanel_cursor_update(void);
extern void hudpanel_marker_place_n(HudMarker *marker);
void hudpanel_markers_update_active(void)

{
  int markers_enabled;
  undefined4 particles_flush_result;
  undefined *entry;

  markers_enabled = menu_markers_enabled_for_event();
  if (markers_enabled != 0) {
    /* Cursor pass: walk the slot table in g_hudpanel_658538 up to g_load_6586e8,
       and update each slot whose active field is nonzero (inferred). */
    entry = g_hudpanel_658538;
    do {
      if (*(int *)(entry + MARKER_SLOT_ACTIVE_OFFSET) != 0) {
        hudpanel_cursor_update_r((float *)entry);
      }
      entry = entry + MARKER_SLOT_STRIDE;
    } while ((int)entry < ((int)&g_load_6586e8));
    /* Refresh all slots, then flush the particle queues. */
    hudpanel_markers_update_all_slots();
    particles_flush_result = particles_flush(&g_hudpanel_6584f8);
    hudpanel_particles_flush();
    /* Marker pass: place each entry in the table at g_hudpanel_658450, up to g_hudpanel_6584f8. */
    entry = g_hudpanel_658450;
    do {
      hudpanel_marker_place_n((HudMarker *)((void *)entry));
      entry = entry + MARKER_ENTRY_STRIDE;
    } while ((int)entry < ((int)&g_hudpanel_6584f8));
  }
  return;
}

/* hudpanel_cursor_update_r: C -> original hudpanel_cursor_update (registers esi) */
__declspec(naked) int hudpanel_cursor_update_r(float * p0)
{
    __asm {
        push esi
        mov esi, dword ptr [esp + 8]
        call hudpanel_cursor_update
        pop esi
        ret
    }
}


#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
#include "race_link.h"

typedef struct {
    float x, y;
    unsigned char unknown_08[0x2c];
    int state;
    unsigned char unknown_38[0x20];
    int hit;
    float hover;
    int locked, target_car;
    void *missile;
} AirstrikeCursor;

typedef struct {
    unsigned char unknown_00[0x40];
    RpAtomic *atomic;
    int state;
    unsigned char unknown_48[0x1c];
} AirstrikeMissile;

typedef struct {
    unsigned char parts[0x50];
    AirstrikeCursor *cursor;
} AirstrikeOverlay;

extern AirstrikeMissile g_load_6582c0[MFL_NETPLAY_CARS];
extern void hudpanel_slot_init_player(int slot, int active);
extern RwMatrix *RwMatrixUpdate(RwMatrix *);
extern RwFrame *RwFrameTransform(RwFrame *, RwMatrix *, enum RwOpCombineType);
extern void hudpanel_particle_slot_spawn(void);
extern void sfx_play_voice_at(int id, const float *position, int owner);
extern void sfx_move_playing_voice(int id, const float *position, int owner);
extern void sfx_voice_stop(int id, int owner);

static AirstrikeCursor *airstrike_cursors(void)
{
    return (AirstrikeCursor *)g_hudpanel_658538;
}

static RwFrame *airstrike_missile_frame(const AirstrikeMissile *missile)
{
    return *(RwFrame **)((char *)missile->atomic + 4);
}

void mfl_capture_airstrikes(MflNetplayFrame *frame)
{
    AirstrikeCursor *cursors = airstrike_cursors();
    int slot, col, axis;
    frame->airstrike_enabled = frame->phase == RACE_PHASE_RACING && menu_markers_enabled_for_event();
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const AirstrikeCursor *cursor = &cursors[slot];
        const AirstrikeMissile *missile = &g_load_6582c0[slot];
        MflNetplayAirstrike *v = &frame->airstrike[slot];
        *v = (MflNetplayAirstrike){0};
        if (!frame->airstrike_enabled)
            continue;
        if (cursor->state == 2) {
            v->flags = MFL_STRIKE_CURSOR | (cursor->hit ? MFL_STRIKE_HIT : 0) |
                (cursor->locked ? MFL_STRIKE_LOCK : 0);
            v->x = cursor->x;
            v->y = cursor->y;
            v->hover = cursor->hover > 0.9f ? 0.9f : cursor->hover;
        }
        if (missile->state == 1 && missile->atomic) {
            const RwMatrix *matrix = &RwFrame_modelling(airstrike_missile_frame(missile));
            v->flags |= MFL_STRIKE_MISSILE;
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    v->missile_pose[col * 3 + axis] = ((const float *)matrix)[col * 4 + axis];
        }
    }
}

static __declspec(naked) void airstrike_smoke(const RwV3d *pos)
{
    __asm {
        push edi
        mov edi, [esp + 8]
        call hudpanel_particle_slot_spawn
        pop edi
        ret
    }
}

void mfl_present_airstrikes(const MflNetplayFrame *frame)
{
    AirstrikeCursor *cursors = airstrike_cursors();
    AirstrikeOverlay *overlays = (AirstrikeOverlay *)g_hudpanel_658450;
    int slot, active = 0;
    int overlay_count = ((char *)&g_hudpanel_6584f8 - (char *)overlays) / sizeof *overlays;

    for (slot = 0; slot < overlay_count; ++slot)
        overlays[slot].cursor = 0;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        AirstrikeCursor *cursor = &cursors[slot];
        AirstrikeMissile *missile = &g_load_6582c0[slot];
        const MflNetplayAirstrike *v = &frame->airstrike[slot];
        int previous_flight = missile->state == 1;
        if ((v->flags & MFL_STRIKE_CURSOR) && active < overlay_count) {
            if (cursor->state != 2)
                hudpanel_slot_init_player(slot, 1);
            cursor->state = 2;
            cursor->x = v->x;
            cursor->y = v->y;
            cursor->hover = v->hover;
            cursor->hit = !!(v->flags & MFL_STRIKE_HIT);
            cursor->locked = !!(v->flags & MFL_STRIKE_LOCK);
            overlays[active++].cursor = cursor;
        } else {
            cursor->state = 0;
        }
        if ((v->flags & MFL_STRIKE_MISSILE) && missile->atomic) {
            RwMatrix matrix = {0};
            int col, axis;
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    ((float *)&matrix)[col * 4 + axis] = v->missile_pose[col * 3 + axis];
            RwMatrixUpdate(&matrix);
            RwFrameTransform(airstrike_missile_frame(missile), &matrix, rwCOMBINEREPLACE);
            airstrike_smoke(&matrix.pos);
            if (!previous_flight)
                sfx_play_voice_at(0x14, &matrix.pos.x, slot);
            else
                sfx_move_playing_voice(0x14, &matrix.pos.x, slot);
            missile->state = 1;
        } else {
            if (previous_flight)
                sfx_voice_stop(0x14, slot);
            missile->state = 0;
        }
    }
    for (slot = 0; slot < active; ++slot)
        hudpanel_marker_place_n((HudMarker *)&overlays[slot]);
    particles_flush(&g_hudpanel_6584f8);
    hudpanel_particles_flush();
}
#endif
