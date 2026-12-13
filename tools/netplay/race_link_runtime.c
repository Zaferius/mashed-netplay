#include "mfl_tier2.h"
#include "mfl_fix.h"
#include "player2_input.h"
#include "race_link.h"
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
#include <math.h>
extern void mfl_capture_weapon_flames(int slot, MflNetplayWeaponVisual *visual);
extern void mfl_capture_weapon_laser(int slot, MflNetplayWeaponVisual *visual);
extern void mfl_present_weapon_flames(int slot, const MflNetplayWeaponVisual *visual);
extern void mfl_present_weapon_laser_glows(const MflNetplayWeaponVisual *visual);
extern void mfl_draw_weapon_laser(int slot, const MflNetplayWeaponVisual *visual);
extern void mfl_start_flashbang_visual(const float *position), mfl_present_flashbang_visuals(void);
extern void mfl_draw_cup_point_winner(int slot);
extern void hud_labels_age_and_fade(unsigned int step);
extern void hud_pickup_icons_update_render(void);
extern void trail_set_param(int slot, int icon, int visible);
extern void fx_trail_particle_spawn_interpolated(void *particle, float t, float extra, int source);
extern void matrix_interpolate_rotation_translation(RwMatrix *, RwMatrix *, RwMatrix *, float, float);
extern RwMatrix *RwMatrixUpdate(RwMatrix *matrix);
extern char *rwp_owner_object_get(RpAtomic *atomic);
extern RwMatrix *rwp_object_get_matrix(int index);
extern RwCamera *get_viewport_camera(int index);
extern RwCamera *RwCameraSetViewWindow(RwCamera *, RwV2d *);
#if MFL_FIX_WIDESCREEN
extern void mfl_widescreen_standings_window(void *camera);
#endif
extern int rwp_object_get_type(int index);
extern void rwp_object_activate(int index, const RwV3d *force, const RwV3d *point);
extern RwpObjectDesc g_rwp_objects[32];
extern RpGeometry *RpGeometryForAllMaterials(RpGeometry *geometry, RpMaterialCallBack callback, void *data);
extern void course_object_atomic_register_cb_473d50(float *hit_pos, char *collider);
extern void car_damage_smoke_update(void), fx_trail_batches_update(void), trail_render(void);
extern int car_is_active(int car);
extern int menu_markers_enabled_for_event(void);
extern void hud_player_markers_update(RwMatrix *camera);
extern void mfl_capture_airstrikes(MflNetplayFrame *frame), mfl_present_airstrikes(const MflNetplayFrame *frame);
extern void fx_explosion_spawn(int car, int part, float size, float alpha);
extern float *vehicle_part_ltm(int car, int part);
extern void fx_ring_add_point(float *position, float scale);
extern void weapon_particle_spark_emit(const float *position, float size);
extern void particles_flush(void *pool);
extern void fx_emitter_spawn_a_default(const RwV3d *position, const RwV3d *direction, float angle);
extern void fx_spawn_burst_default_scale(const float *position, int count, const float *velocity,
                                         const unsigned int *colour, const float *direction, float scale);
extern unsigned int g_weapon_6a6230;
extern char g_weapon_6a61f0[];
extern int g_course_object_count;
extern RpAtomic *g_rw_6fab78[MFL_RWP_OBJECTS];
extern unsigned int g_rw_6fa4b0[MFL_RWP_OBJECTS];
extern char g_car_6af6e4[];
extern char g_car_6af658[];
typedef struct { float fade; int reserved, fading_in; } NetplayIconSlot;
extern NetplayIconSlot g_particles_653168[MFL_NETPLAY_CARS][5];
static MflNetplayWorldObject world_baseline[MFL_WORLD_OBJECTS];
static unsigned char world_dirty[MFL_WORLD_OBJECTS];
static unsigned int marker_bits;
static unsigned int point_label_serial, point_label_tick, point_label_received;
static unsigned int point_label_pending;
unsigned int g_mfl_point_labels, g_mfl_warning_masks, g_mfl_world_moved;
static const MflNetplayFrame *presenting_markers;
static int test_weapon_fx;
static int test_scene;
static int test_wreck_fire, test_airstrike;
extern void car_kill(int car);
unsigned int g_mfl_airstrike_impacts;
unsigned int g_mfl_wreck_flames, g_mfl_wreck_part_flames;
float g_mfl_wreck_flame_position[3];
static const int test_weapons[][MFL_NETPLAY_CARS] = {
    {WEAPON_MACHINEGUN, WEAPON_FLAMETHROWER, WEAPON_SHOTGUN, WEAPON_FLARE},
    {WEAPON_MORTAR, WEAPON_MISSILE, WEAPON_MINE, WEAPON_OIL},
    {WEAPON_DEPTHCHARGE, WEAPON_NONE, WEAPON_NONE, WEAPON_NONE}
};
unsigned int g_mfl_world_applied, g_mfl_flames_drawn, g_mfl_lasers_drawn;
unsigned int g_mfl_test_barrel_label;
unsigned int g_mfl_render_barrel_label;
unsigned int g_mfl_gun_turns_drawn;

enum { RENDER_SNAPSHOTS = 8, RENDER_DELAY_TICKS = 2 };
typedef struct {
    unsigned int tick, phase, round;
    float camera_fov, elapsed;
    float camera[MFL_MATRIX_COMPONENTS];
    float car[MFL_NETPLAY_CARS][MFL_MATRIX_COMPONENTS];
    unsigned int spawn[MFL_NETPLAY_CARS];
} NetplayRenderSample;
static NetplayRenderSample render_samples[RENDER_SNAPSHOTS];
static unsigned int render_samples_used, render_clock;
static double render_tick;
static float render_step, standings_elapsed;
unsigned int g_mfl_render_samples, g_mfl_render_blends;
float g_mfl_render_view_y, g_mfl_render_elapsed;
RwV2d g_mfl_cup_view_window;
#endif

extern int g_race_phase, g_tick_number, g_race_clock_a, game_mode, player_count;
extern int player_points[4], g_round_8d8b60[4], g_round_8d8b80[4];
extern int g_phase_timer, g_race_7ef7fc, g_race_652f5c;
extern int g_camera_7ef7d8, g_intro_banner_text_id;
extern int g_frontend_state, g_menu_69cc48, g_message_state, g_message_code;
extern int g_menu_next_page, g_menu_current, g_menu_start_race_requested, g_menu_69d1f0, g_ui_69d1f4;
extern struct MenuRecord g_menu_records[14];
extern void message_start_confirmed_event(void);
extern float g_race_652de8, g_intro_banner_slide_step, k_f_3_3333333en4;
extern int g_car_652df8, g_car_7ef7b0, g_intro_652df0;
extern float g_intro_652df4, g_game_652e00;
extern float g_hudpanel_659aa8, g_tick_seconds;
extern struct GameState g_game_state;
extern struct PlayerSlot g_player_slots[4];
extern struct PlayerInput g_player_inputs[12];
extern struct PlayerInput g_player_inputs_previous[12];
extern struct Car player_car[16];
extern char g_car_8c7460[];
extern int g_car_801b0c;
extern void grid_position(int key, int slot, int count, RwV3d *position, float *heading);
extern unsigned int car_spawn(unsigned int slot, float x, float y, float z, float heading, unsigned int probe);
extern void camera_update_view_window(char *record);
extern int g_powerup_count;
extern Powerup g_powerups[MFL_MAX_PICKUPS];
extern void weapon_powerup_set_icon_texture(Powerup *item);
extern RwFrame *RwFrameTranslate(RwFrame *frame, RwV3d *position, enum RwOpCombineType op);
extern RwFrame *RwFrameRotate(RwFrame *frame, RwV3d *axis, float angle, enum RwOpCombineType op);
extern void mfl_present_pickup_glow(void);
extern void mfl_submit_oil_visual(const RwMatrix *matrix, float life, float size);
extern void mfl_flush_oil_visuals(void);
extern WeaponSlot player_weapon_slots[4];
extern int player_get_weapon_id(int slot);
extern void player_equip_weapon_by_index(int slot, int weapon);
extern void player_unequip_weapon_n(WeaponSlot *weapon_slot);
extern float weapon_machinegun_ammo_fraction(WeaponSlot *slot), weapon_flashbang_ammo_fraction(WeaponSlot *slot);
extern double weapon_mortar_ammo_fraction(WeaponSlot *slot), weapon_drum_ammo_fraction(WeaponSlot *slot);
extern double weapon_rocket_ammo_fraction(WeaponSlot *slot), weapon_flamethrower_ammo_fraction(WeaponSlot *slot);
extern double weapon_shotgun_ammo_fraction(WeaponSlot *slot), weapon_oil_ammo_fraction(WeaponSlot *slot);
extern char g_weapon_6a29b8[], g_weapon_6a5c60[], g_rocket_state[], g_weapon_6a8af8[];
extern char g_weapon_6a9588[], g_weapon_shotgun_6aab80[], g_weapon_6a5d78[], g_weapon_6a7c78[];
extern MachinegunState MachinegunState_ARRAY_006a60d0[4];
extern RpWorld *clump_get_world(RpClump *clump);
extern RwMatrix *RwFrameGetLTM(RwFrame *frame);
extern RpClump *RpClumpRender(RpClump *clump);
extern RpClump *RpClumpForAllAtomics(RpClump *clump, RpAtomicCallBack cb, void *data);
extern void clump_set_flag_on_atomics(RpClump *clump, unsigned int on);
extern void weapon_mortar_trail_particles_add_n(int shell);
extern void fx_system_flush(char *batch);
extern void particles_render(char *pool);
extern int sfx_play_at(int id, const float *position);
extern void sfx_play_voice_at(int id, const float *position, int owner);
extern void sfx_move_playing_voice(int id, const float *position, int owner);
extern void sfx_voice_stop(int id, int owner);
extern void fx_system_reset_positions(char *ribbon, const RwV3d *position);
extern void fx_ribbon_add_point(char *ribbon, const RwV3d *position, const RwV3d *velocity, const void *colour);
extern void sfx_play_player_set_at(const float *position);
extern void fx_emitter_spawn_b_default(const RwV3d *position, const RwV3d *direction, float angle, float scale);
extern void effect_sprite_spawn(int kind, RwMatrix *matrix, const unsigned char *colour, float start, float end);
extern void particle_pool_find_oldest_or_free(int kind, RwMatrix *matrix, int options);
extern void fx_spawn_from_matrix_2(RwMatrix *matrix, float scale);
extern int explosion_decal(const RwV3d *position, float scale);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
extern void mfl_fx_ring_update_visual(void);
#endif
extern void particle_pools_update_and_draw(void);
extern void particle_emitters_update_all(void);
extern void fx_smoke_particle_spawn_tinted(const float *position, float size, const unsigned char *colour,
                                           float unused, float scale);
extern void effect_sprites_update_all(void);
extern void fx_ptank_particles_update(float elapsed);
extern void fx_ptank_a_lock_and_fill(RwMatrix *camera);
extern RwMatrix *get_viewport_camera_matrix(int viewport);
extern RwV3d g_car_62ac68, g_car_62ac74;
extern RwMatrix *RwMatrixRotate(RwMatrix *matrix, RwV3d *axis, float angle, enum RwOpCombineType op);
extern RwMatrix *RwMatrixTranslate(RwMatrix *matrix, RwV3d *position, enum RwOpCombineType op);
extern struct RwGlobalsRelease *RwEngineInstance;
extern void spline_tween_b(RwMatrix *out, void *path, float time);
extern RwFrame *RwFrameTransform(RwFrame *frame, RwMatrix *matrix, enum RwOpCombineType op);
extern void frame_rotate_around_own_origin(char *object, float angle);
extern void mfl_spline_hazard_pose(undefined4 *object, float cursor, RwMatrix *matrix);
extern undefined4 g_course_spline_8c5500[MFL_SPLINE_HAZARDS][0x16];
extern undefined4 g_course_8c53e0[];
float g_mfl_hazard_sample[MFL_SPLINE_HAZARDS];

/* course_animated_objects_update, 0x429e80. The local clump owns its three
   atomics. Only the path cursor and child rotation phase cross the socket. */
typedef struct {
    char *clump, *body, *child[2];
    char unused[0x24];
    RwV3d position;
    float time;
    char *path;
    int tail[2];
} CourseMover;
typedef char CourseMoverSize[sizeof(CourseMover) == 0x50 ? 1 : -1];
extern CourseMover g_course_8c8860[MFL_PATH_SLOTS];
unsigned int g_mfl_path_turns[MFL_PATH_SLOTS];

/* Native lifetime and collision data stay in the host. Only these three
   fields of a live 0x68-byte slick are required for the renderer. */
typedef struct {
    float age, life;
    RwV3d impact;
    float scale;
    RwMatrix matrix;
    char simulation[0x10];
} NativeSlick;
typedef char NativeSlickSize[sizeof(NativeSlick) == 0x68 ? 1 : -1];
extern NativeSlick g_weapon_6a6238[MFL_OIL_SLOTS];
extern unsigned char g_weapon_6a7d28[8];

typedef struct {
    int target, active;
    char simulation_08[0xc];
    RwV3d position;
    char simulation_20[0x28];
    RpClump *clump;
    float age;
    char simulation_50[8];
    char *batch;
    RwV3d trail[15];
} NativeMortar;
typedef char NativeMortarSize[sizeof(NativeMortar) == 0x110 ? 1 : -1];
extern NativeMortar g_weapon_6a2a28[MFL_MORTAR_SLOTS];
static NativeMortar mortar_visuals[MFL_MORTAR_SLOTS];
static unsigned int mortar_birth[MFL_MORTAR_SLOTS];
static float mortar_origins[MFL_MORTAR_SLOTS][3];
static unsigned int mortar_sound_round[MFL_MORTAR_SLOTS], mortar_sound_tick[MFL_MORTAR_SLOTS];
static MflNetplayImpact mortar_marks[MFL_MORTAR_SLOTS];
static MflNetplayImpact impact_ring[MFL_IMPACTS];
static unsigned int impact_round, impact_serial;
static unsigned int impact_view_round, impact_view_serial, impact_view_tick;
enum { FX_PARTICLE_POOL = 0x10, FX_ACTIVE = 0x54, RIBBON_BATCH = 0x28 };
enum { ROCKET_LAUNCH_SOUND = 0x12, ROCKET_FLIGHT_SOUND = 0x14 };

typedef struct {
    RocketRecord flight;
    int render_enabled, reserved;
    char *ribbon;
} NativeRocket;
typedef char NativeRocketSize[sizeof(NativeRocket) == 0x6c ? 1 : -1];
extern NativeRocket g_weapon_6a5dd0[MFL_ROCKET_SLOTS];
static unsigned int rocket_birth[MFL_ROCKET_SLOTS], rocket_seen_birth[MFL_ROCKET_SLOTS];
static float rocket_origin[MFL_ROCKET_SLOTS][3];
static unsigned int rocket_displayed, rocket_voices, rocket_last_frame, rocket_fixture_launch;
extern int current_course_id(void);
extern int race_get_setup_index(void);
extern void race_set_setup_index(int index);
extern void car_set_field_8(int slot, int vehicle);
extern int g_event_type, g_menu_event_column, g_career_row, g_menu_event_course_index;
extern int g_menu_powerup_set, g_menu_race_length_choice, g_menu_markers_enabled;
extern int g_menu_multiplayer_kind, g_menu_game_mode_choice, g_menu_bot_skill_a;
extern char *g_race_setup;
extern char *race_setup_struct_5(void);
extern int race_setup_get_slot_type(int slot);
extern int is_team_mode(void);
extern int race_get_last_active_player(void);
extern double race_get_time_seconds(void);
extern void race_set_phase(int phase);
extern void race_set_view_player(unsigned int player);
extern void race_update_cameras(int arg);
extern void camera_records_warmup(int mode, int slot);
extern void intro_banner_start_by_event(void);
extern void hudpanel_reset_all(void);
extern void hudpanel_countdown_update(void);
extern void kc_panel_update(void);
extern void score_panel_update(void);
extern struct VehicleRecord g_vehicle_table[4];
extern int g_player_status[4];
extern float car_damage[];
extern void atomic_set_render_flag(char *atomic, int on);
extern void mfl_vehicle_present_pose(int slot, RwMatrix *matrix, unsigned int tick);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
extern void car_get_wheel_average(float *out, int car, int wheel);
extern void mfl_vehicle_present_wheels(const VehicleRecord *vehicle, const float spin[4], const float steering[4]);
#endif
extern int mfl_netplay_prepare_client_round(void);
void mfl_netplay_after_tick(void);
extern unsigned int timer_ticks(void);
extern void *mfl_load_backend_dll(const char *name);
extern __declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
extern __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);

typedef unsigned long (__stdcall *GetEnvironment)(const char *, char *, unsigned long);

static MflRaceLink exchange;
static int role, test_input, configured, passive, drop_results, test_advance;
static int test_delay_ready, next_requested, round_ready;
static int test_match_exit, drop_match_exit, test_rematch;
static int test_setup, drop_setup, drop_pickups;
static unsigned int room_race[4 + MFL_NETPLAY_CARS];
static unsigned int room_colours[MFL_NETPLAY_CARS];
static unsigned int room_model_group;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static unsigned int driver_count, driver_slot, setup_acks, round_acks;
static MflNetplayInput driver_inputs[MFL_NETPLAY_CARS];
static unsigned int driver_times[MFL_NETPLAY_CARS];
unsigned int g_mfl_group_throttles[MFL_NETPLAY_CARS], g_mfl_group_inputs[MFL_NETPLAY_CARS];
extern int race_setup_set_slot_type(int slot, int type);
#else
#define driver_count 2u
#endif
static int room_race_set;
static int test_hazard_steer, drop_hazards, test_inventory, drop_inventory;
static int drop_oil, test_oil_expiry, test_mortar, drop_mortar, drop_mortar_impact;
static int test_rocket, drop_rocket;
static int test_respawn;
static int test_prop, test_follow, shared_keyboard;
unsigned int g_mfl_keyboard_reads, g_mfl_keyboard_writes;
unsigned int g_mfl_prop_drawn[2], g_mfl_prop_draw_tick, g_mfl_prop_drops, g_mfl_prop_sounds;
static unsigned int prop_last_update;
unsigned int g_mfl_spawns[MFL_NETPLAY_CARS], g_mfl_spawn_drops;
unsigned int g_mfl_pickup_drops[2];
unsigned int g_mfl_hazard_drops;
unsigned int g_mfl_inventory_draws[MFL_NETPLAY_CARS];
unsigned int g_mfl_inventory_drawn_tick[MFL_NETPLAY_CARS];
unsigned int g_mfl_inventory_drops[2];
unsigned int g_mfl_oil_drops[2], g_mfl_oil_draw_tick, g_mfl_oil_draw_passes;
unsigned int g_mfl_mortar_drops[2], g_mfl_mortar_launch_sounds;
unsigned int g_mfl_mortar_draw_tick, g_mfl_mortar_draw_mask, g_mfl_mortar_draw_passes;
unsigned int g_mfl_impact_captured, g_mfl_impact_played, g_mfl_impact_play_tick, g_mfl_impact_drops;
MflNetplayImpact g_mfl_last_impact;
MflNetplayImpact g_mfl_last_sparks;
unsigned int g_mfl_fx_counts[MFL_FX_KINDS], g_mfl_spark_play_tick, g_mfl_spark_drops;
unsigned int g_mfl_exhaust_hash;
unsigned int g_mfl_rocket_drops[2], g_mfl_rocket_draw_mask, g_mfl_rocket_draw_tick;
unsigned int g_mfl_rocket_launch_audio, g_mfl_rocket_loop_start, g_mfl_rocket_loop_stop;
static unsigned short local_port, peer_port;
static unsigned int received_at, drawn_mask, result_started, client_prepared_at;
static unsigned int test_racing_ticks;
static unsigned int match_exit_started;
#if !MFL_FIX_DEVELOPER_NETPLAY_GROUP
static MflNetplayInput remote_controls;
#endif

int g_mfl_netplay_status;
unsigned int g_mfl_netplay_sent, g_mfl_netplay_received, g_mfl_netplay_native_steps;
unsigned int g_mfl_netplay_drawn_tick, g_mfl_netplay_remote_throttle;
unsigned int g_mfl_netplay_result_acked, g_mfl_netplay_result_dropped;
unsigned int g_mfl_netplay_score_rows_drawn, g_mfl_netplay_displayed_points[MFL_NETPLAY_CARS];
unsigned int g_mfl_netplay_cup_winner;
unsigned int g_mfl_netplay_countdown_waits;
unsigned int g_mfl_netplay_match_banner_slot, g_mfl_netplay_match_banner_text;
unsigned int g_mfl_netplay_match_exit_acked, g_mfl_netplay_match_exit_dropped;
unsigned int g_mfl_netplay_rematches;
MflNetplayFrame g_mfl_netplay_frame;
MflRaceSetup g_mfl_netplay_local_setup, g_mfl_netplay_setup;
unsigned int g_mfl_netplay_setup_sends, g_mfl_netplay_setup_dropped;
int g_mfl_netplay_setup_stage;

enum { SETUP_WAITING = 1, SETUP_SELECTED, SETUP_CONFIRMED };

static unsigned short read_port(GetEnvironment read, const char *name)
{
    char text[6];
    unsigned long i, length = read(name, text, sizeof text);
    unsigned int port = 0;
    if (!length || length >= sizeof text)
        return 0;
    for (i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9')
            return 0;
        port = port * 10 + (unsigned int)(text[i] - '0');
    }
    return port <= 65535 ? (unsigned short)port : 0;
}

/* The console supplies a frozen lobby plan to the host game only. Resolve the
   chosen index against the installed game's local Standard Play table. */
static int parse_room_race(const char *text, unsigned long length)
{
    static const unsigned int limits[] = {44, 2, 2, 1, 3, 3
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        , 3, 3
#endif
    };
    unsigned int i, cursor = 0;
    if (!length)
        return 0;
    for (i = 0; i < sizeof limits / sizeof limits[0]; ++i) {
        unsigned int value = 0, start = cursor;
        while (cursor < length && text[cursor] >= '0' && text[cursor] <= '9') {
            value = 10 * value + (unsigned int)(text[cursor++] - '0');
            if (value > limits[i])
                return -1;
        }
        if (cursor == start)
            return -1;
        room_race[i] = value;
        if (i + 1 == sizeof limits / sizeof limits[0])
            return cursor == length ? 1 : -1;
        if (cursor == length || text[cursor++] != ',')
            return -1;
    }
    return -1;
}

static int parse_room_colours(const char *text, unsigned long length)
{
    unsigned int slot, mask = 0;
    if (length && length != driver_count)
        return 0;
    for (slot = 0; slot < driver_count; ++slot) {
        unsigned int colour = length ? (unsigned int)(text[slot] - '0') : slot;
        if (colour >= 6 || (mask & (1u << colour)))
            return 0;
        mask |= 1u << colour;
        room_colours[slot] = colour;
    }

    return 1;
}

static int read_room_choices(GetEnvironment read)
{
    char text[8];
    unsigned long length = read("MFL_NETPLAY_ROOM_COLOURS", text, sizeof text);
    if (!parse_room_colours(text, length))
        return 0;
    length = read("MFL_NETPLAY_ROOM_MODEL", text, sizeof text);
    room_model_group = room_race[0] % 15;
    if (length) {
        if (length > 2 || (length == 2 && text[0] != '1') ||
            text[length - 1] < '0' || text[length - 1] > (length == 2 ? '4' : '9'))
            return 0;
        room_model_group = (length == 2 ? 10 : 0) + (unsigned int)(text[length - 1] - '0');
    }
    return 1;
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static void *room_link;
typedef int (__cdecl *RoomSocket)(int slot, unsigned short bridge);

int mfl_native_room_socket(int slot, unsigned short bridge)
{
    RoomSocket socket_control;
    if (!room_link && slot >= 0)
        room_link = mfl_load_backend_dll("mfl_race_link.dll");
    if (!room_link)
        return 0;
    socket_control = (RoomSocket)GetProcAddress(room_link, "mfl_race_link_room_v25");
    return socket_control ? socket_control(slot, bridge) : 0;
}
#endif

int mfl_netplay_enabled(void)
{
    if (!configured) {
        GetEnvironment read = (GetEnvironment)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                             "GetEnvironmentVariableA");
        unsigned short host, client;
        char value[2];
        void *dll;
        configured = 1;
        if (!read || read("MFL_NETPLAY_ROLE", value, sizeof value) != 1 ||
            (value[0] != 'H' && value[0] != 'C'))
            return 0;
        role = value[0] == 'H' ? MFL_NETPLAY_HOST : MFL_NETPLAY_CLIENT;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (read("MFL_NETPLAY_DRIVERS", value, sizeof value) != 1 ||
            (value[0] < '2' || value[0] > '4')) {
            g_mfl_netplay_status = -1;
            return 0;
        }
        driver_count = (unsigned int)(value[0] - '0');
        if (read("MFL_NETPLAY_SLOT", value, sizeof value) != 1 ||
            (role == MFL_NETPLAY_HOST ? value[0] != '1' :
                value[0] < '2' || value[0] > (char)('0' + driver_count))) {
            g_mfl_netplay_status = -1;
            return 0;
        }
        driver_slot = (unsigned int)(value[0] - '1');
#endif
        if (role == MFL_NETPLAY_HOST) {
            char race_options[20];
            unsigned long length = read("MFL_NETPLAY_ROOM_RACE", race_options, sizeof race_options);
            room_race_set = length < sizeof race_options ? parse_room_race(race_options, length) : -1;
        }
        if (room_race_set > 0 && !read_room_choices(read))
            room_race_set = -1;
        host = read_port(read, "MFL_NETPLAY_HOST_PORT");
        client = read_port(read, "MFL_NETPLAY_CLIENT_PORT");
        test_input = read("MFL_NETPLAY_TEST_INPUT", value, sizeof value) == 1 && value[0] == '1';
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (test_input && read("MFL_NETPLAY_TEST_WEAPON_FX", value, sizeof value) == 1 &&
            value[0] >= '1' && value[0] <= '3')
            test_weapon_fx = value[0] - '0';
        test_scene = test_input && read("MFL_NETPLAY_TEST_SCENE", value, sizeof value) == 1 && value[0] == '1';
        if (test_input && read("MFL_NETPLAY_TEST_AIRSTRIKE", value, sizeof value) == 1 &&
            value[0] >= '1' && value[0] <= '4')
            test_airstrike = value[0] - '0';
        test_wreck_fire = test_input && read("MFL_NETPLAY_TEST_WRECK_FIRE", value, sizeof value) == 1 && value[0] == '1';
#endif
#if !MFL_FIX_DEVELOPER_NETPLAY_GROUP
        shared_keyboard = read("MFL_NETPLAY_SHARED_KEYBOARD", value, sizeof value) == 1 && value[0] == '1';
#endif
        if (test_input) {
            if (read("MFL_NETPLAY_TEST_SETUP", value, sizeof value) == 1)
                test_setup = value[0];
            test_hazard_steer = read("MFL_NETPLAY_TEST_HAZARD_STEER", value, sizeof value) == 1 && value[0] == '1';
            drop_hazards = read("MFL_NETPLAY_TEST_DROP_HAZARDS", value, sizeof value) == 1 && value[0] == '1';
            test_inventory = read("MFL_NETPLAY_TEST_INVENTORY", value, sizeof value) == 1 && value[0] == '1';
            drop_inventory = read("MFL_NETPLAY_TEST_DROP_INVENTORY", value, sizeof value) == 1 && value[0] == '1';
            drop_oil = read("MFL_NETPLAY_TEST_DROP_OIL", value, sizeof value) == 1 && value[0] == '1';
            test_oil_expiry = read("MFL_NETPLAY_TEST_OIL_EXPIRY", value, sizeof value) == 1 && value[0] == '1';
            test_mortar = read("MFL_NETPLAY_TEST_MORTAR", value, sizeof value) == 1 && value[0] == '1';
            drop_mortar = read("MFL_NETPLAY_TEST_DROP_MORTAR", value, sizeof value) == 1 && value[0] == '1';
            drop_mortar_impact = read("MFL_NETPLAY_TEST_DROP_IMPACT", value, sizeof value) == 1 && value[0] == '1';
            test_rocket = read("MFL_NETPLAY_TEST_ROCKET", value, sizeof value) == 1 && value[0] == '1';
            test_follow = read("MFL_NETPLAY_TEST_FOLLOW", value, sizeof value) == 1 && value[0] == '1';
            test_respawn = read("MFL_NETPLAY_TEST_RESPAWN", value, sizeof value) == 1 && value[0] == '1';
            if (read("MFL_NETPLAY_TEST_PROP", value, sizeof value) == 1)
                test_prop = value[0] == 'M' ? WEAPON_MINE : value[0] == 'D' ? WEAPON_DEPTHCHARGE : 0;
            drop_rocket = read("MFL_NETPLAY_TEST_DROP_ROCKET", value, sizeof value) == 1 && value[0] == '1';
            drop_setup = read("MFL_NETPLAY_TEST_DROP_SETUP", value, sizeof value) == 1 && value[0] == '1';
            drop_pickups = read("MFL_NETPLAY_TEST_DROP_PICKUPS", value, sizeof value) == 1 && value[0] == '1';
            drop_results = read("MFL_NETPLAY_TEST_DROP_RESULTS", value, sizeof value) == 1 && value[0] == '1';
            if (read("MFL_NETPLAY_TEST_ADVANCE", value, sizeof value) == 1 &&
                (value[0] == '1' || value[0] == 'M'))
                test_advance = value[0];
            test_delay_ready = read("MFL_NETPLAY_TEST_DELAY_READY", value, sizeof value) == 1 && value[0] == '1';
            test_match_exit = read("MFL_NETPLAY_TEST_MATCH_EXIT", value, sizeof value) == 1 && value[0] == '1';
            test_rematch = read("MFL_NETPLAY_TEST_REMATCH", value, sizeof value) == 1 && value[0] == '1';
            drop_match_exit = read("MFL_NETPLAY_TEST_DROP_MATCH_EXIT", value, sizeof value) == 1 && value[0] == '1';
        }
        if (host && client && host != client) {
            local_port = role == MFL_NETPLAY_HOST ? host : client;
            peer_port = role == MFL_NETPLAY_HOST ? client : host;
            dll = mfl_load_backend_dll("mfl_race_link.dll");
            if (dll)
                exchange = (MflRaceLink)GetProcAddress(dll, MFL_RACE_LINK_ENTRY);
        }
        g_mfl_netplay_status = exchange ? 1 : -1;
    }
    return exchange != 0 && g_mfl_netplay_setup_stage >= 0;
}

/* DirectInput remains foreground-only. While racing, share just the peer's
   already mapped driving buttons with the other window on this machine. */
extern void *g_app_770f68;
extern struct ControllerCfg g_controller_cfg[4];
extern __declspec(dllimport) void *__stdcall GetForegroundWindow(void);
extern __declspec(dllimport) int __stdcall SetPropA(void *, const char *, void *);
extern __declspec(dllimport) void *__stdcall GetPropA(void *, const char *);
extern __declspec(dllimport) unsigned long __stdcall GetTickCount(void);

static void share_keyboard(int first, int second)
{
    static const char pair[] = "MFL.Netplay.Ports", driving[] = "MFL.Netplay.Driving";
    static const char updated[] = "MFL.Netplay.Updated";
    int owner = role == MFL_NETPLAY_HOST ? first : second;
    int other = role == MFL_NETPLAY_HOST ? second : first;
    void *window;
    unsigned int bits, now = GetTickCount(), stamp;
    MflInputSample sample = {0};
    if (!g_app_770f68 || g_mfl_netplay_setup_stage != SETUP_CONFIRMED ||
        (g_race_phase != RACE_PHASE_COUNTDOWN && g_race_phase != RACE_PHASE_RACING))
        return;
    /* The smoke harness can switch between its own two HWNDs without
       activating a window or synthesizing system-wide keyboard events. */
    window = test_input ? GetPropA(g_app_770f68, "MFL.Netplay.TestFocus") : GetForegroundWindow();
    if (window == g_app_770f68) {
        struct PlayerInput *input = &g_player_inputs[other];
        if (g_controller_cfg[other].device != 2)
            return;
        if (test_input && g_race_phase == RACE_PHASE_RACING) {
            g_player_inputs[first].accelerate = 255;
            g_player_inputs[second].accelerate = 177;
        }
        bits = 0x80000000u | input->accelerate | (input->brake << 8) |
               (!!input->left << 16) | (!!input->right << 17) |
               (!!input->fire << 18) | (!!input->drop << 19) | (!!input->insult << 20);
        if (SetPropA(window, pair, (void *)(((unsigned int)local_port << 16) | peer_port)) &&
            SetPropA(window, driving, (void *)bits) && SetPropA(window, updated, (void *)now))
            ++g_mfl_keyboard_writes;
        return;
    }
    if (g_controller_cfg[owner].device != 2)
        return;
    if (window && (unsigned int)GetPropA(window, pair) == (((unsigned int)peer_port << 16) | local_port)) {
        stamp = (unsigned int)GetPropA(window, updated);
        bits = (unsigned int)GetPropA(window, driving);
        if (stamp && now - stamp <= 100 && (bits & 0xffe00000u) == 0x80000000u) {
            sample.throttle = bits & 255;
            sample.brake = (bits >> 8) & 255;
            sample.steering = ((int)((bits >> 17) & 1) - (int)((bits >> 16) & 1)) * 255;
            if (g_game_state.mirror_mode)
                sample.steering = -sample.steering;
            sample.buttons = (bits >> 18) & 7;
            ++g_mfl_keyboard_reads;
        }
    }
    mfl_player2_apply(&g_player_inputs[owner], &sample, g_game_state.mirror_mode);
}

static int race_slots_valid(void)
{
    unsigned int i;
    if ((unsigned int)player_count != driver_count || game_mode != GAME_MODE_STANDARD || is_team_mode())
        return 0;
    for (i = 0; i < driver_count; ++i)
        if (race_setup_get_slot_type(i) != 1)
            return 0;
    return 1;
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
int mfl_netplay_group_grid(void)
{
    return driver_count >= 3 && driver_count <= 4 && g_mfl_netplay_setup_stage >= SETUP_SELECTED &&
           race_slots_valid();
}

int mfl_netplay_uses_remote_input(int slot)
{
    /* The first selected controller on each machine supplies its local
       input. Remaining engine controller records are filled over netplay. */
    return slot > 0 && slot < (int)driver_count &&
           g_mfl_netplay_setup_stage >= SETUP_SELECTED;
}

static unsigned int guest_mask(void)
{
    return (1u << driver_count) - 2u;
}

extern int mfl_room_primary_controller(void);

static int configure_group_controllers(void)
{
    unsigned int slot, controller = 0;
    int primary = mfl_room_primary_controller();
    if (primary < 0)
        primary = g_player_slots[0].controller;
    if ((unsigned int)primary >= 4)
        return 0;
    for (slot = 1; slot < 4; ++slot) {
        if (slot < driver_count) {
            if (controller == (unsigned int)primary)
                ++controller;
            g_player_slots[slot].controller = (int)controller++;
            g_player_slots[slot].team = slot;
            g_player_slots[slot].state = 1;
            race_setup_set_slot_type(slot, 1);
        } else {
            g_player_slots[slot].controller = -1;
            g_player_slots[slot].state = -1;
            race_setup_set_slot_type(slot, 0);
        }
    }
    g_player_slots[0].controller = primary;
    g_player_slots[0].team = 0;
    return 1;
}
#endif

static int network_step(int sending, MflNetplayFrame *frame, MflNetplayInput *controls)
{
    int result = exchange(role, local_port, peer_port, sending, frame, controls, 0);
    if (result < 0)
        g_mfl_netplay_status = -2;
    else if (result && sending)
        ++g_mfl_netplay_sent;
    return result > 0 ? result : 0;
}

static int setup_step(int sending, MflRaceSetup *setup)
{
    int result;
    if (sending && drop_setup && g_mfl_netplay_setup_dropped < 3) {
        ++g_mfl_netplay_setup_dropped;
        return 0;
    }
    result = exchange(role, local_port, peer_port, sending, 0, 0, setup);
    if (result < 0)
        g_mfl_netplay_status = -2;
    if (result > 0 && sending)
        ++g_mfl_netplay_setup_sends;
    return result > 0 ? result : 0;
}

/* The setup contains 45 local entry pointers before the four slot types at
   +0xb8. Some entries are empty. Never dereference a network-provided address. */
static int course_for_index(unsigned int index)
{
    const int *entry;
    if (index >= 45 || g_race_setup != race_setup_struct_5())
        return -1;
    entry = *(const int **)(g_race_setup + 4 + 4 * index);
    return entry ? entry[0] : -1;
}

static void capture_setup(MflRaceSetup *s)
{
    int i;
    s->index = race_get_setup_index();
    s->course = course_for_index(s->index);
    s->model_group = g_menu_event_course_index;
    s->powerups = g_menu_powerup_set;
    s->length = g_menu_race_length_choice;
    s->markers = g_menu_markers_enabled;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    s->drivers = driver_count;
    for (i = 0; i < MFL_NETPLAY_CARS; ++i) {
        s->vehicles[i] = 0;
        s->colours[i] = 0;
    }
#endif
    for (i = 0; i < (int)driver_count; ++i) {
        s->vehicles[i] = player_car[i].vehicle_id;
        s->colours[i] = g_player_slots[i].team;
    }
}

static int same_setup(const MflRaceSetup *a, const MflRaceSetup *b)
{
    int i;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (a->drivers != b->drivers)
        return 0;
#endif
    if (a->index != b->index || a->course != b->course || a->model_group != b->model_group ||
        a->powerups != b->powerups || a->length != b->length || a->markers != b->markers)
        return 0;
    for (i = 0; i < MFL_NETPLAY_CARS; ++i)
        if (a->vehicles[i] != b->vehicles[i] || a->colours[i] != b->colours[i])
            return 0;
    return 1;
}

static void select_setup(const MflRaceSetup *s)
{
    int i;
    race_set_setup_index(s->index);
    g_career_row = s->index % 15;
    g_menu_event_column = g_event_type = EVENT_MULTIPLAYER_6 + s->index / 15;
    g_menu_event_course_index = s->model_group;
    g_menu_powerup_set = s->powerups;
    g_menu_race_length_choice = s->length;
    g_menu_markers_enabled = s->markers;
    for (i = 0; i < (int)driver_count; ++i) {
        car_set_field_8(i, s->vehicles[i]);
        g_player_slots[i].team = s->colours[i];
    }
}

/* Called once per frontend iteration immediately before the native loader.
   player_count is rebuilt later by race phase 1, so inspect the slots here. */
int mfl_netplay_prepare_load(void)
{
    MflRaceSetup incoming;
    if (!mfl_netplay_enabled() || g_mfl_netplay_setup_stage >= SETUP_SELECTED)
        return 1;
    if (!g_mfl_netplay_setup_stage) {
        if (g_race_setup != race_setup_struct_5() || g_event_type < EVENT_MULTIPLAYER_6 ||
            g_event_type > EVENT_MULTIPLAYER_8 || g_menu_multiplayer_kind || is_team_mode() ||
            g_menu_game_mode_choice || game_mode != GAME_MODE_STANDARD || g_menu_bot_skill_a ||
            race_setup_get_slot_type(0) != 1 || race_setup_get_slot_type(1) != 1 ||
            race_setup_get_slot_type(2) || race_setup_get_slot_type(3))
            goto unsupported;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (!configure_group_controllers())
            goto unsupported;
#endif
        if (room_race_set < 0)
            goto unsupported;
        if (room_race_set) {
            capture_setup(&incoming);
            incoming.index = room_race[0];
            incoming.model_group = room_model_group;
            incoming.powerups = room_race[1];
            incoming.length = room_race[2];
            incoming.markers = room_race[3];
            unsigned int slot;
            for (slot = 0; slot < driver_count; ++slot) {
                incoming.vehicles[slot] = room_race[4 + slot];
                /* Use the same native team colours shown on the room's seat cards. */
                incoming.colours[slot] = room_colours[slot];
            }
            if (course_for_index(incoming.index) < 0 || course_for_index(incoming.model_group) < 0)
                goto unsupported;
            select_setup(&incoming);
        } else if (role == MFL_NETPLAY_HOST && (test_setup == 'R' || test_setup == 'T')) {
            capture_setup(&incoming);
            incoming.index = test_setup == 'R' ? 8 : 23;
            incoming.model_group = 8;
            select_setup(&incoming);
        } else if (test_setup == '1') {
            /* Deliberately diverge before the game resolves local course and model data. */
            capture_setup(&incoming);
            incoming.index = incoming.index == 0 ? 1 : 0;
            incoming.model_group = incoming.index;
            incoming.powerups = (incoming.powerups + 1) % 3;
            incoming.length = (incoming.length + 1) % 3;
            incoming.vehicles[0] = 2;
            incoming.vehicles[1] = 0;
            incoming.colours[0] = 3;
            incoming.colours[1] = 2;
            select_setup(&incoming);
        }
        capture_setup(&g_mfl_netplay_local_setup);
        if (!mfl_setup_valid(&g_mfl_netplay_local_setup))
            goto unsupported;
        g_mfl_netplay_setup_stage = SETUP_WAITING;
    }
    if (role == MFL_NETPLAY_CLIENT) {
        if (!setup_step(0, &incoming))
            return 0;
        if ((int)incoming.course != course_for_index(incoming.index) || course_for_index(incoming.model_group) < 0) {
            g_mfl_netplay_status = -4;
            return 0;
        }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (incoming.drivers != driver_count)
            goto unsupported;
#endif
        select_setup(&incoming);
        g_mfl_netplay_setup = incoming;
    } else {
        g_mfl_netplay_setup = g_mfl_netplay_local_setup;
        /* Let both peers load concurrently. Retry from the paused countdown. */
        setup_step(1, &g_mfl_netplay_setup);
    }
    g_mfl_netplay_setup_stage = SETUP_SELECTED;
    g_mfl_netplay_frame.round = 1;
    return 1;

unsupported:
    g_mfl_netplay_setup_stage = -1;
    g_mfl_netplay_status = -6;
    return 1;
}

/* vehicle_setup_references iterates slots 0..127. Only the host runs damage
   and trigger updates. Read the resolved part visibility after that step. */
static void capture_body(int slot, MflNetplayBody *body)
{
    const VehicleRecord *vehicle = &g_vehicle_table[slot];
    int part;
    body->flags = vehicle->flags & MFL_BODY_FLAGS;
    body->variant = vehicle->field_298;
    body->status = g_player_status[slot];
    body->controls_disabled = player_car[slot].controls_disabled != 0;
    body->damage[0] = car_damage[slot * 10];
    body->damage[1] = car_damage[slot * 10 + 1];
    for (part = 0; part < MFL_PART_WORDS; ++part)
        body->visible_parts[part] = 0;
    for (part = 0; part < 32 * MFL_PART_WORDS; ++part) {
        const char *atomic = (const char *)vehicle->part_frames[part];
        if (atomic && (atomic[2] & 4)) /* rpATOMICRENDER */
            body->visible_parts[part / 32] |= 1u << (part % 32);
    }
}

static void present_body(int slot, const MflNetplayBody *body)
{
    VehicleRecord *vehicle = &g_vehicle_table[slot];
    int part;
    vehicle->flags = (vehicle->flags & ~MFL_BODY_FLAGS) | (body->flags & MFL_BODY_FLAGS);
    vehicle->field_298 = body->variant;
    g_player_status[slot] = body->status;
    player_car[slot].controls_disabled = body->controls_disabled;
    car_damage[slot * 10] = body->damage[0];
    car_damage[slot * 10 + 1] = body->damage[1];
    for (part = 0; part < 32 * MFL_PART_WORDS; ++part) {
        char *atomic = (char *)vehicle->part_frames[part];
        int on = (body->visible_parts[part / 32] >> (part % 32)) & 1;
        if (atomic && ((atomic[2] & 4) != 0) != on)
            atomic_set_render_flag(atomic, on);
    }
}

static int capture_pickups(MflNetplayFrame *frame)
{
    int i, axis;
    if ((unsigned int)g_powerup_count > MFL_MAX_PICKUPS)
        return 0;
    frame->pickup_count = g_powerup_count;
    for (i = 0; i < g_powerup_count; ++i) {
        const Powerup *local = &g_powerups[i];
        MflNetplayPickup *out = &frame->pickups[i];
        if (local->state > 3 || (unsigned int)local->type > 22 || local->special > 1)
            return 0;
        out->state = (unsigned char)local->state;
        out->icon = (unsigned char)local->type;
        out->special = (unsigned char)local->special;
        out->reserved = 0;
        out->remaining = local->respawn_timer;
        out->angle = *(const float *)local->_gap_4;
        for (axis = 0; axis < 3; ++axis)
            out->position[axis] = local->spawn_position[axis];
    }
    return 1;
}

/* Match all slots to the locally loaded course before changing any of them.
   The fixed anchor is at +0x2c. The renderer uses the moving point at +0x38. */
static int pickups_match_course(const MflNetplayFrame *frame)
{
    int i, axis;
    if (frame->pickup_count != (unsigned int)g_powerup_count)
        return 0;
    for (i = 0; i < g_powerup_count; ++i) {
        const Powerup *local = &g_powerups[i];
        const MflNetplayPickup *p = &frame->pickups[i];
        if (!local->clump || !*(RwFrame **)(local->clump + 4) || p->special != local->special)
            return 0;
        if (!p->special) {
            if (p->icon != local->type)
                return 0;
        } else {
            switch (p->icon) {
            case 7: case 9: case 10: case 11: case 12: case 16: case 17: case 18: case 19:
                break;
            default:
                return 0;
            }
        }
        for (axis = 0; axis < 3; ++axis) {
            float offset = p->position[axis] - local->position[axis];
            if (offset < -16 || offset > 16)
                return 0;
        }
    }
    return 1;
}

static void present_pickups(const MflNetplayFrame *frame)
{
    int i, axis;
    for (i = 0; i < g_powerup_count; ++i) {
        Powerup *local = &g_powerups[i];
        const MflNetplayPickup *p = &frame->pickups[i];
        RwFrame *model = *(RwFrame **)(local->clump + 4);
        if (local->type != p->icon) {
            local->type = p->icon;
            weapon_powerup_set_icon_texture(local);
        }
        local->state = p->state;
        local->respawn_timer = p->remaining;
        *(float *)local->_gap_4 = p->angle;
        for (axis = 0; axis < 3; ++axis)
            local->spawn_position[axis] = p->position[axis];
        RwFrameTranslate(model, (RwV3d *)local->spawn_position, rwCOMBINEREPLACE);
        RwFrameRotate(model, (RwV3d *)(local->_gap_4 + 8), p->angle, rwCOMBINEPRECONCAT);
    }
    mfl_present_pickup_glow();
}

void mfl_path_advanced(int slot, unsigned int units)
{
    g_mfl_path_turns[slot] = (g_mfl_path_turns[slot] + units) % MFL_TURN_UNITS;
}

static void capture_paths(MflNetplayFrame *frame)
{
    int i;
    for (i = 0; i < MFL_PATH_SLOTS; ++i) {
        const CourseMover *local = &g_course_8c8860[i];
        int active = local->clump && local->path;
        frame->paths[i].turn = active ? 1 + g_mfl_path_turns[i] : 0;
        frame->paths[i].time = active ? local->time : 0;
    }
}

static int paths_match_course(const MflNetplayFrame *frame)
{
    int i, j;
    for (i = 0; i < MFL_PATH_SLOTS; ++i) {
        const CourseMover *local = &g_course_8c8860[i];
        const MflNetplayPath *p = &frame->paths[i];
        if (!!p->turn != (local->clump && local->path))
            return 0;
        if (!p->turn)
            continue;
        if (!*(RwFrame **)(local->clump + 4) || !(p->time <= *(float *)(local->path + 0xc)))
            return 0;
        for (j = 0; j < 2; ++j)
            if (!local->child[j] || !*(RwFrame **)(local->child[j] + 4))
                return 0;
    }
    return 1;
}

static void present_paths(const MflNetplayFrame *frame)
{
    int i;
    for (i = 0; i < MFL_PATH_SLOTS; ++i) {
        CourseMover *local = &g_course_8c8860[i];
        const MflNetplayPath *p = &frame->paths[i];
        RwMatrix pose;
        unsigned int delta;
        if (!p->turn)
            continue;
        local->time = p->time;
        spline_tween_b(&pose, local->path, p->time);
        RwFrameTransform(*(RwFrame **)(local->clump + 4), &pose, rwCOMBINEREPLACE);
        local->position = pose.pos;
        /* Reproduce fixed 50-unit increments through short packet gaps.
           Bound catch-up work for long gaps. Never run the particle or physics loop. */
        delta = (p->turn - 1 + MFL_TURN_UNITS - g_mfl_path_turns[i]) % MFL_TURN_UNITS;
        while (delta) {
            unsigned int step = delta > 400 || delta < 50 ? delta : 50;
            frame_rotate_around_own_origin(local->child[0], step * 0.05f);
            frame_rotate_around_own_origin(local->child[1], step * -0.05f);
            delta -= step;
        }
        g_mfl_path_turns[i] = p->turn - 1;
    }
}

void mfl_spline_hazard_sample(const void *object, float cursor)
{
    int i;
    for (i = 0; i < MFL_SPLINE_HAZARDS; ++i)
        if (object == g_course_spline_8c5500[i])
            g_mfl_hazard_sample[i] = cursor;
}

static RwFrame *hazard_model(const undefined4 *object, int slot)
{
    return object[slot] ? *(RwFrame **)(object[slot] + 4) : 0;
}

static int hazards_loaded(unsigned int course)
{
    int i;
    if (!mfl_course_has_hazards(course))
        return 1;
    for (i = 0; i < MFL_SPLINE_HAZARDS; ++i) {
        const undefined4 *object = g_course_spline_8c5500[i];
        if (!object[0] || !hazard_model(object, 1))
            return 0;
    }
    return hazard_model(g_course_8c53e0, 0) && hazard_model(g_course_8c53e0, 1);
}

/* Steer the test car towards the first obstacle using the loaded grid and
   local model. Contact and motion still come from the game simulation. */
static void steer_toward_hazard(struct PlayerInput *input)
{
    const RwFrame *target = hazard_model(g_course_spline_8c5500[0], 1);
    const struct Car *car = &player_car[0];
    const float *pose = car->matrices + 16 * (car->matrix_current & 1);
    const RwV3d *position;
    float x, z, length, steer;
    if (!target)
        return;
    position = &RwFrame_modelling(target).pos;
    x = position->x - pose[12];
    z = position->z - pose[14];
    length = (x < 0 ? -x : x) + (z < 0 ? -z : z);
    if (length < 0.1f)
        return;
    steer = (pose[10] * x - pose[8] * z) * (260.0f / length);
    input->left = steer > 0 ? (unsigned char)(steer < 255 ? steer : 255) : 0;
    input->right = steer < 0 ? (unsigned char)(steer > -255 ? -steer : 255) : 0;
}

static RwMatrix *rotating_matrix(int slot)
{
    if (slot < 2)
        return &RwFrame_modelling(hazard_model(g_course_8c53e0, slot));
    return (RwMatrix *)(g_course_8c53e0 + (slot == 2 ? 0x0d : 0x2a));
}

static void capture_hazards(MflNetplayFrame *frame)
{
    int i, col, axis;
    int active = mfl_course_has_hazards(frame->course);
    for (i = 0; i < MFL_SPLINE_HAZARDS; ++i)
        frame->hazard_cursor[i] = active ? g_mfl_hazard_sample[i] : 0.0f;
    if (!active)
        return;
    for (i = 0; i < MFL_ROTATING_MATRICES; ++i) {
        const float *matrix = (const float *)rotating_matrix(i);
        for (col = 0; col < 4; ++col)
            for (axis = 0; axis < 3; ++axis)
                frame->rotating[i][col * 3 + axis] = matrix[col * 4 + axis];
    }
    frame->shadow_length = *(float *)(g_course_8c53e0 + 0x42);
}

static void present_hazards(const MflNetplayFrame *frame)
{
    int i, col, axis;
    RwMatrix pose;
    if (!mfl_course_has_hazards(frame->course))
        return;
    for (i = 0; i < MFL_SPLINE_HAZARDS; ++i)
        mfl_spline_hazard_pose(g_course_spline_8c5500[i], frame->hazard_cursor[i], &pose);
    for (i = 0; i < MFL_ROTATING_MATRICES; ++i) {
        RwMatrix *local = rotating_matrix(i);
        pose = *local;
        for (col = 0; col < 4; ++col)
            for (axis = 0; axis < 3; ++axis)
                ((float *)&pose)[col * 4 + axis] = frame->rotating[i][col * 3 + axis];
        pose.flags &= ~rwMATRIXINTERNALIDENTITY;
        if (i < 2)
            RwFrameTransform(hazard_model(g_course_8c53e0, i), &pose, rwCOMBINEREPLACE);
        else
            *local = pose;
    }
    /* Both projected shadow edges use the same native length. */
    *(float *)(g_course_8c53e0 + 0x42) = frame->shadow_length;
    *(float *)(g_course_8c53e0 + 0x45) = frame->shadow_length;
}

typedef struct {
    unsigned int id;
    char *records;
    int stride, clump_offset;
} InventoryAsset;

/* The loader prepares four clones for each type. Some original equip
   callbacks claim a free pool entry. Both peers can address the same asset
   using their own records without sharing the host's pool index. */
static const InventoryAsset inventory_assets[] = {
    {WEAPON_MORTAR,         g_weapon_6a29b8,         0x1c, 0x14},
    {WEAPON_MACHINEGUN,     (char *)MachinegunState_ARRAY_006a60d0, 0x48, 0x08},
    {WEAPON_DEPTHCHARGE,    g_weapon_6a5c60,         0x2c, 0x20},
    {WEAPON_MISSILE,        g_rocket_state,          0x2c, 0x18},
    {WEAPON_MINE,           g_weapon_6a8af8,         0x18, 0x14},
    {WEAPON_FLAMETHROWER,   g_weapon_6a9588,         0x68, 0x20},
    {WEAPON_SHOTGUN,        g_weapon_shotgun_6aab80,  0x24, 0x1c},
    {WEAPON_FLARE,          g_weapon_6a5d78,         0x14, 0x10},
    {WEAPON_OIL,            g_weapon_6a7c78,         0x10, 0x0c}
};

static RpClump *inventory_model(unsigned int id, int slot, const char *live_state)
{
    int i;
    for (i = 0; i < sizeof inventory_assets / sizeof *inventory_assets; ++i) {
        const InventoryAsset *asset = &inventory_assets[i];
        if (id == asset->id) {
            const char *record = live_state ? live_state : asset->records + asset->stride * slot;
            return *(RpClump **)(record + asset->clump_offset);
        }
    }
    return 0;
}

static float inventory_charge(unsigned int id, WeaponSlot *slot)
{
    float amount;
    switch (id) {
    case WEAPON_MORTAR: amount = (float)weapon_mortar_ammo_fraction(slot); break;
    case WEAPON_MACHINEGUN: amount = weapon_machinegun_ammo_fraction(slot); break;
    case WEAPON_DEPTHCHARGE: case WEAPON_MINE: amount = (float)weapon_drum_ammo_fraction(slot); break;
    case WEAPON_MISSILE: amount = (float)weapon_rocket_ammo_fraction(slot); break;
    case WEAPON_FLAMETHROWER: amount = (float)weapon_flamethrower_ammo_fraction(slot); break;
    case WEAPON_SHOTGUN: amount = (float)weapon_shotgun_ammo_fraction(slot); break;
    case WEAPON_FLARE: amount = weapon_flashbang_ammo_fraction(slot); break;
    case WEAPON_OIL: amount = (float)weapon_oil_ammo_fraction(slot); break;
    default: return 0;
    }
    /* Some native counters briefly go below zero before the next unequip. */
    return amount > 0 ? (amount < 1 ? amount : 1) : 0;
}

typedef struct {
    unsigned int index, mask;
} InventoryAtomics;

static RpAtomic *read_inventory_atomic(RpAtomic *atomic, void *data)
{
    InventoryAtomics *parts = data;
    if (parts->index < 32 && (((unsigned char *)atomic)[2] & 4))
        parts->mask |= 1u << parts->index;
    ++parts->index;
    return atomic;
}

static RpAtomic *write_inventory_atomic(RpAtomic *atomic, void *data)
{
    InventoryAtomics *parts = data;
    atomic_set_render_flag((char *)atomic, parts->index < 32 && ((parts->mask >> parts->index) & 1));
    ++parts->index;
    return atomic;
}

static void capture_inventory(MflNetplayFrame *frame)
{
    int i, col, axis;
    for (i = 0; i < (int)driver_count; ++i) {
        MflNetplayInventory item = {0};
        WeaponSlot *slot = &player_weapon_slots[i];
        unsigned int id = player_get_weapon_id(i);
        if (slot->state && mfl_inventory_id_valid(id)) {
            RpClump *clump = inventory_model(id, i, slot->state);
            item.id = id;
            item.charge = inventory_charge(id, slot);
            if (clump && clump_get_world(clump) && *(RwFrame **)((char *)clump + 4)) {
                InventoryAtomics parts = {0};
                const float *matrix = (const float *)RwFrameGetLTM(*(RwFrame **)((char *)clump + 4));
                RpClumpForAllAtomics(clump, read_inventory_atomic, &parts);
                if (parts.mask && parts.index <= 32) {
                    item.has_model = 1;
                    item.visible_atomics = parts.mask;
                    for (col = 0; col < 4; ++col)
                        for (axis = 0; axis < 3; ++axis)
                            item.pose[col * 3 + axis] = matrix[col * 4 + axis];
                }
            }
        }
        frame->inventory[i] = item;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (item.has_model && item.id == WEAPON_MACHINEGUN) {
            const MachinegunState *gun = &MachinegunState_ARRAY_006a60d0[i];
            frame->gun_angles[i][0] = *(const float *)&gun->field_0x24;
            frame->gun_angles[i][1] = *(const float *)&gun->field_0x20;
            frame->gun_angles[i][2] = (float)fmod(*(const float *)&gun->field_0x1c - gun->spin, 360.0);
        }
#endif
    }
}

static int inventory_assets_loaded(const MflNetplayFrame *frame)
{
    int i;
    for (i = 0; i < (int)driver_count; ++i) {
        const MflNetplayInventory *item = &frame->inventory[i];
        if (item->has_model) {
            RpClump *clump = inventory_model(item->id, i, 0);
            InventoryAtomics parts = {0};
            if (!clump || !*(RwFrame **)((char *)clump + 4))
                return 0;
            RpClumpForAllAtomics(clump, read_inventory_atomic, &parts);
            if (!item->visible_atomics || parts.index > 32 ||
                (parts.index < 32 && (item->visible_atomics >> parts.index)))
                return 0;
        }
    }
    return 1;
}

/* Submit only the copied launcher during the native world pass. In
   particular, never run equip, fire, projectile or trigger callbacks here. */
void mfl_netplay_draw_inventory(void)
{
    int i, col, axis;
    if (!passive || !g_mfl_netplay_received || g_mfl_netplay_frame.phase != RACE_PHASE_RACING)
        return;
    for (i = 0; i < (int)driver_count; ++i) {
        const MflNetplayInventory *item = &g_mfl_netplay_frame.inventory[i];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (g_mfl_netplay_frame.weapon_visual[i].laser) {
            mfl_draw_weapon_laser(i, &g_mfl_netplay_frame.weapon_visual[i]);
            ++g_mfl_lasers_drawn;
        }
#endif
        if (item->has_model && g_mfl_netplay_frame.cars[i].active) {
            RpClump *clump = inventory_model(item->id, i, 0);
            RwFrame *frame = clump ? *(RwFrame **)((char *)clump + 4) : 0;
            if (frame && !clump_get_world(clump)) {
                InventoryAtomics parts = {0, item->visible_atomics};
                RwMatrix pose = {0};
                for (col = 0; col < 4; ++col)
                    for (axis = 0; axis < 3; ++axis)
                        ((float *)&pose)[col * 4 + axis] = item->pose[col * 3 + axis];
                RwFrameTransform(frame, &pose, rwCOMBINEREPLACE);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
                if (item->id == WEAPON_MACHINEGUN) {
                    static const int mounts[3] = {0x38, 0x40, 0x3c};
                    RwV3d axes[3] = {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}};
                    for (axis = 0; axis < 3; ++axis) {
                        char *part = *(char **)((char *)&MachinegunState_ARRAY_006a60d0[i] + mounts[axis]);
                        if (part)
                            RwFrameRotate(*(RwFrame **)(part + 4), &axes[axis],
                                          g_mfl_netplay_frame.gun_angles[i][axis], rwCOMBINEREPLACE);
                    }
                    if (g_mfl_netplay_frame.gun_angles[i][2])
                        ++g_mfl_gun_turns_drawn;
                }
#endif
                RpClumpForAllAtomics(clump, write_inventory_atomic, &parts);
                RpClumpRender(clump);
                g_mfl_inventory_drawn_tick[i] = g_mfl_netplay_frame.tick;
                ++g_mfl_inventory_draws[i];
            }
        }
    }
}

/* Only local assets are dereferenced. The host owns all collision and lifetime state. */
typedef struct {
    RwMatrix surface;
    float bounds[4];
    void *mesh, *light;
    RpClump *model;
    int reserved, state;
    float time;
    int frames;
} NetplayMine;
typedef struct {
    char reserved[0x2c];
    int state;
    RpAtomic *atomic;
    RwFrame *root, *spin;
    float time, angle;
} NetplayDrum;
typedef char MineSize[sizeof(NetplayMine) == 0x6c ? 1 : -1];
typedef char DrumSize[sizeof(NetplayDrum) == 0x44 ? 1 : -1];
extern NetplayMine g_weapon_6a7d38[MFL_MINES];
extern NetplayDrum g_weapon_6a5a40[MFL_DRUMS];
extern void mfl_netplay_mine_light(void *mine, int state, float time);
extern void particles_flush(void *batch);
extern char g_weapon_6a8ab8[];
extern RwFrame *RwFrameSetIdentity(RwFrame *frame);

static void capture_props(MflNetplayFrame *frame)
{
    int slot, i;
    frame->props[0] = frame->props[1] = frame->omit_props = 0;
    for (slot = 0; slot < MFL_PROPS; ++slot) {
        MflNetplayProp *prop = &frame->prop[slot];
        RwFrame *model;
        const float *matrix;
        if (slot < MFL_MINES) {
            const NetplayMine *mine = &g_weapon_6a7d38[slot];
            if ((mine->state != 2 && mine->state != 3) || !mine->model || !clump_get_world(mine->model))
                continue;
            model = *(RwFrame **)((char *)mine->model + 4);
            prop->state = mine->state;
            prop->time = mine->time;
        } else {
            const NetplayDrum *drum = &g_weapon_6a5a40[slot - MFL_MINES];
            if ((drum->state != 1 && drum->state != 2) || !drum->atomic)
                continue;
            model = drum->spin;
            prop->state = drum->state;
            prop->time = drum->state == 2 ? drum->time : 0;
        }
        if (!model)
            continue;
        matrix = (const float *)RwFrameGetLTM(model);
        for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
            prop->pose[i] = matrix[i + i / 3];
        frame->props[slot / 32] |= 1u << (slot & 31);
        if (test_prop && prop->state == 2 && frame->round == 1 && g_mfl_prop_drops < 3)
            frame->omit_props = 1;
    }
    if (frame->omit_props)
        ++g_mfl_prop_drops;
    frame->prop_visible[0] = frame->props[0];
    frame->prop_visible[1] = frame->props[1];
    for (i = 0; i < MFL_PROP_BANKS; ++i)
        frame->prop_tick[i] = frame->tick;
}

static void present_props(const MflNetplayFrame *frame)
{
    int slot, i;
    prop_last_update = timer_ticks();
    for (slot = 0; slot < MFL_PROPS; ++slot) {
        const MflNetplayProp *prop = &frame->prop[slot];
        const MflNetplayFrame *previous = &g_mfl_netplay_frame;
        unsigned int mask = 1u << (slot & 31);
        RwFrame *model;
        RwMatrix pose = {0};
        if (!(frame->prop_visible[slot / 32] & mask))
            continue;
        if (slot < MFL_MINES) {
            RpClump *clump = g_weapon_6a7d38[slot].model;
            model = clump ? *(RwFrame **)((char *)clump + 4) : 0;
        } else {
            NetplayDrum *drum = &g_weapon_6a5a40[slot - MFL_MINES];
            if (!drum->root || !drum->atomic)
                continue;
            RwFrameSetIdentity(drum->root);
            model = drum->spin;
        }
        if (!model)
            continue;
        for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
            ((float *)&pose)[i + i / 3] = prop->pose[i];
        RwFrameTransform(model, &pose, rwCOMBINEREPLACE);
        if (prop->state == 2 && prop->time <= 0.25f &&
            (previous->round != frame->round || !(previous->prop_visible[slot / 32] & mask) ||
             previous->prop[slot].state == 1)) {
            sfx_play_at(slot < MFL_MINES ? 0x1b : 0x12, prop->pose + 9);
            ++g_mfl_prop_sounds;
        }
    }
}

void mfl_netplay_draw_props(void)
{
    const MflNetplayFrame *frame = &g_mfl_netplay_frame;
    int slot;
    if (!passive || !g_mfl_netplay_received)
        return;
    g_mfl_prop_drawn[0] = g_mfl_prop_drawn[1] = 0;
    if (timer_ticks() - prop_last_update < 750000u) {
        for (slot = 0; slot < MFL_PROPS; ++slot) {
            unsigned int mask = 1u << (slot & 31);
            if (!(frame->prop_visible[slot / 32] & mask))
                continue;
            if (slot < MFL_MINES) {
                NetplayMine *mine = &g_weapon_6a7d38[slot];
                if (!mine->model || !mine->light)
                    continue;
                RpClumpRender(mine->model);
                mfl_netplay_mine_light(mine, frame->prop[slot].state, frame->prop[slot].time);
            } else {
                RpAtomic *atomic = g_weapon_6a5a40[slot - MFL_MINES].atomic;
                if (!atomic)
                    continue;
                (*(RpAtomic *(**)(RpAtomic *))((char *)atomic + 0x48))(atomic);
            }
            g_mfl_prop_drawn[slot / 32] |= mask;
        }
    }
    if (g_mfl_prop_drawn[0])
        particles_flush(g_weapon_6a8ab8);
    g_mfl_prop_draw_tick = frame->tick;
}

static void capture_oil(MflNetplayFrame *frame)
{
    int i, col, axis;
    frame->oil_active[0] = frame->oil_active[1] = 0;
    for (i = 0; i < MFL_OIL_SLOTS; ++i) {
        if (g_weapon_6a7d28[i / 8] & (1u << (i & 7))) {
            const NativeSlick *native = &g_weapon_6a6238[i];
            MflNetplaySlick *slick = &frame->oil[i];
            const float *matrix = (const float *)&native->matrix;
            frame->oil_active[i / 32] |= 1u << (i & 31);
            slick->life = native->life;
            slick->scale = native->scale;
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    slick->pose[col * 3 + axis] = matrix[col * 4 + axis];
        }
    }
    frame->oil_visible[0] = frame->oil_active[0];
    frame->oil_visible[1] = frame->oil_active[1];
    for (i = 0; i < MFL_OIL_BANKS; ++i)
        frame->oil_bank_tick[i] = frame->tick;
}

void mfl_netplay_prepare_oil_draw(void)
{
    const MflNetplayFrame *frame = &g_mfl_netplay_frame;
    int i, col, axis;
    if (!passive || !g_mfl_netplay_received)
        return;
    for (i = 0; i < MFL_OIL_SLOTS; ++i) {
        if (frame->oil_visible[i / 32] & (1u << (i & 31))) {
            const MflNetplaySlick *slick = &frame->oil[i];
            RwMatrix matrix = {0};
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    ((float *)&matrix)[col * 4 + axis] = slick->pose[col * 3 + axis];
            mfl_submit_oil_visual(&matrix, slick->life, slick->scale);
        }
    }
    mfl_flush_oil_visuals();
    g_mfl_oil_draw_tick = frame->tick;
    ++g_mfl_oil_draw_passes;
}

static int mortar_slot(const void *shot)
{
    int i;
    for (i = 0; i < MFL_MORTAR_SLOTS; ++i)
        if (shot == &g_weapon_6a2a28[i])
            return i;
    return -1;
}

void mfl_mortar_launched(const void *shot, const float *origin)
{
    int i = role == MFL_NETPLAY_HOST ? mortar_slot(shot) : -1;
    if (i < 0)
        return;
    mortar_birth[i] = (unsigned int)g_tick_number;
    mortar_origins[i][0] = origin[0];
    mortar_origins[i][1] = origin[1];
    mortar_origins[i][2] = origin[2];
    mortar_marks[i].mark_scale = 0;
}

void mfl_mortar_impact_mark(const void *shot, const RwMatrix *matrix, float stamp_scale)
{
    int col, axis, i = role == MFL_NETPLAY_HOST ? mortar_slot(shot) : -1;
    if (i < 0 || !mortar_birth[i])
        return;
    mortar_marks[i].mark_scale = stamp_scale;
    for (col = 0; col < 4; ++col)
        for (axis = 0; axis < 3; ++axis)
            mortar_marks[i].surface_pose[col * 3 + axis] = ((const float *)matrix)[col * 4 + axis];
}

static void count_effect(const MflNetplayImpact *event)
{
    ++g_mfl_fx_counts[event->kind];
    if (event->kind == MFL_FX_ROCKET)
        g_mfl_last_sparks = *event;
    if (event->kind == MFL_FX_EXHAUST) {
        int i;
        g_mfl_exhaust_hash = g_mfl_exhaust_hash * 16777619u ^ (unsigned int)event->grey;
        for (i = 0; i < 3; ++i) {
            union { float value; unsigned int bits; } component;
            component.value = event->position[i];
            g_mfl_exhaust_hash = g_mfl_exhaust_hash * 16777619u ^ component.bits;
        }
    }
}

static void record_effect(MflNetplayImpact *event, const float *position)
{
    unsigned int round = g_mfl_netplay_frame.round;
    int axis;
    if (role != MFL_NETPLAY_HOST || !round ||
        (g_race_phase != RACE_PHASE_RACING
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
         && !((event->kind == MFL_FX_WRECK_FIRE || event->kind == MFL_FX_WRECK_PART_FIRE) &&
              (g_race_phase == RACE_PHASE_STANDINGS || g_race_phase == RACE_PHASE_ROUND_END))
#endif
        ))
        return;
    if (impact_round != round) {
        impact_round = round;
        impact_serial = 0;
    }
    event->serial = ++impact_serial;
    event->tick = (unsigned int)g_tick_number;
    for (axis = 0; axis < 3; ++axis)
        event->position[axis] = position[axis];
    impact_ring[(event->serial - 1) % MFL_IMPACTS] = *event;
    count_effect(event);
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static int allow_dense_effect(unsigned int kind)
{
    unsigned int i, count = 0;
    if (role != MFL_NETPLAY_HOST || g_race_phase != RACE_PHASE_RACING)
        return 0;
    if (impact_round != g_mfl_netplay_frame.round)
        return 1;
    for (i = 0; i < MFL_IMPACTS && i < impact_serial; ++i) {
        const MflNetplayImpact *effect = &impact_ring[(impact_serial - 1 - i) % MFL_IMPACTS];
        if (effect->tick != (unsigned int)g_tick_number)
            break;
        if (effect->kind == kind && ++count == 4)
            return 0;
    }
    return 1;
}

static void record_surface_effect(unsigned int kind, const RwMatrix *matrix, float scale)
{
    MflNetplayImpact event = {0};
    int col, axis;
    if (!allow_dense_effect(kind))
        return;
    event.kind = kind;
    event.mark_scale = scale;
    for (col = 0; col < 4; ++col)
        for (axis = 0; axis < 3; ++axis)
            event.surface_pose[col * 3 + axis] = ((const float *)matrix)[col * 4 + axis];
    record_effect(&event, &matrix->pos.x);
}

void mfl_netplay_ground_fire(const RwMatrix *matrix, float scale)
{
    record_surface_effect(MFL_FX_GROUND_FIRE, matrix, scale);
}

static void count_wreck_flame(const RwMatrix *surface)
{
    ++g_mfl_wreck_flames;
    memcpy(g_mfl_wreck_flame_position, &surface->pos, sizeof g_mfl_wreck_flame_position);
}

void mfl_netplay_wreck_fire(const float *origin, float smoke_scale, const RwMatrix *surface, float fire_scale)
{
    MflNetplayImpact event = {0};
    int col, axis;
    if (role != MFL_NETPLAY_HOST || !g_mfl_netplay_frame.round)
        return;
    event.kind = MFL_FX_WRECK_FIRE;
    event.smoke_scale = smoke_scale;
    event.mark_scale = fire_scale;
    if (fire_scale) {
        for (col = 0; col < 4; ++col)
            for (axis = 0; axis < 3; ++axis)
                event.surface_pose[col * 3 + axis] = ((const float *)surface)[col * 4 + axis];
        count_wreck_flame(surface);
    }
    record_effect(&event, origin);
}

static void play_wreck_fire(const MflNetplayImpact *event)
{
    RwV3d origin = {event->position[0], event->position[1], event->position[2]};
    RwV3d up = {0, 1, 0};
    fx_emitter_spawn_b_default(&origin, &up, 30.0f, event->smoke_scale);
    if (event->mark_scale) {
        RwMatrix pose = {0};
        int col, axis;
        for (col = 0; col < 4; ++col)
            for (axis = 0; axis < 3; ++axis)
                ((float *)&pose)[col * 4 + axis] = event->surface_pose[col * 3 + axis];
        RwMatrixUpdate(&pose);
        particle_pool_find_oldest_or_free(0, &pose, 0);
        fx_spawn_from_matrix_2(&pose, event->mark_scale);
        count_wreck_flame(&pose);
    }
}

void mfl_netplay_wreck_parts(int car, int first_part, const float *scales, const float *origin)
{
    MflNetplayImpact event = {0};
    unsigned int part, flames = 0;
    if (role != MFL_NETPLAY_HOST || !g_mfl_netplay_frame.round)
        return;
    for (part = 0; part < MFL_WRECK_PARTS; ++part)
        if (scales[part] > 0)
            ++flames;
    if (!flames)
        return;
    event.kind = MFL_FX_WRECK_PART_FIRE;
    event.wreck_parts.car = (float)car;
    event.wreck_parts.first_part = (float)first_part;
    memcpy(event.wreck_parts.scale, scales, sizeof event.wreck_parts.scale);
    g_mfl_wreck_part_flames += flames;
    record_effect(&event, origin);
}

static void play_wreck_parts(const MflNetplayImpact *event)
{
    int car = (int)event->wreck_parts.car;
    int first = (int)event->wreck_parts.first_part;
    int part, sprite;
    if (car >= (int)driver_count)
        return;
    for (part = 0; part < MFL_WRECK_PARTS; ++part) {
        float scale = event->wreck_parts.scale[part];
        if (scale > 0 && g_vehicle_table[car].part_frames[first + part]) {
            RwMatrix *part_matrix = (RwMatrix *)vehicle_part_ltm(car, first + part);
            /* The ring tracks the position inside the local car part matrix. */
            for (sprite = 0; sprite < 5; ++sprite)
                fx_ring_add_point(&part_matrix->pos.x, scale);
            ++g_mfl_wreck_part_flames;
        }
    }
}

void mfl_netplay_shotgun_hit(const RwMatrix *matrix)
{
    record_surface_effect(MFL_FX_SHOTGUN_HIT, matrix, 0);
}

void mfl_netplay_shotgun_flash(const float *position, float scale)
{
    MflNetplayImpact event = {0};
    event.kind = MFL_FX_SHOTGUN_FLASH;
    event.smoke_scale = scale;
    record_effect(&event, position);
}

void mfl_netplay_shell_ejection(const float *position, const float *velocity)
{
    MflNetplayImpact event = {0};
    int axis;
    event.kind = MFL_FX_SHELL_EJECTION;
    for (axis = 0; axis < 3; ++axis)
        event.surface_pose[axis] = velocity[axis];
    record_effect(&event, position);
}

void mfl_netplay_weapon_spark(const float *position, float size)
{
    MflNetplayImpact event = {0};
    if (!allow_dense_effect(MFL_FX_WEAPON_SPARK))
        return;
    event.kind = MFL_FX_WEAPON_SPARK;
    event.smoke_scale = size;
    record_effect(&event, position);
}

void mfl_netplay_car_fire(int car, int part, float size, float alpha, const float *position)
{
    MflNetplayImpact event = {0};
    if (car < 0 || car >= (int)driver_count || part < 0 || part > 7 || size <= 0 || alpha <= 0)
        return;
    event.kind = MFL_FX_CAR_FIRE;
    event.smoke_scale = size;
    event.mark_scale = alpha;
    event.surface_pose[0] = (float)car;
    event.surface_pose[1] = (float)part;
    record_effect(&event, position);
}

void mfl_netplay_scene_blast(const float *position)
{
    MflNetplayImpact event = {0};
    event.kind = MFL_FX_SCENE_BLAST;
    record_effect(&event, position);
}

void mfl_netplay_flashbang(const float *position)
{
    MflNetplayImpact event = {0};
    event.kind = MFL_FX_FLASHBANG;
    record_effect(&event, position);
}

void mfl_netplay_tyre_smoke(const void *particle)
{
    const float *source = particle;
    unsigned int colour = ((const unsigned int *)particle)[3];
    unsigned int flags = ((const unsigned int *)particle)[16];
    MflNetplayImpact event = {0};
    int i;
    if (!allow_dense_effect(MFL_FX_TYRE_SMOKE) || flags > 65535 ||
        !(source[12] > 0 && source[12] <= 60) ||
        !(source[14] >= -1000 && source[14] <= 1000))
        return;
    for (i = 4; i <= 11; ++i)
        if (!(source[i] >= -1000 && source[i] <= 1000))
            return;
    event.kind = MFL_FX_TYRE_SMOKE;
    event.tyre.colour_low = (float)(colour & 65535u);
    event.tyre.colour_high = (float)(colour >> 16);
    event.tyre.size[0] = source[4];
    event.tyre.size[1] = source[5];
    for (i = 0; i < 3; ++i) {
        event.tyre.velocity[i] = source[6 + i];
        event.tyre.acceleration[i] = source[9 + i];
    }
    event.tyre.life = source[12];
    event.tyre.extra = source[14];
    event.tyre.flags = (float)flags;
    event.tyre.particle_kind = ((const unsigned char *)particle)[0x45];
    record_effect(&event, source);
}

static void play_tyre_smoke(const MflNetplayImpact *event)
{
    union {
        float values[18];
        unsigned int words[18];
        unsigned char bytes[72];
    } particle = {0};
    int i;
    for (i = 0; i < 3; ++i) {
        particle.values[i] = event->position[i];
        particle.values[6 + i] = event->tyre.velocity[i];
        particle.values[9 + i] = event->tyre.acceleration[i];
    }
    particle.words[3] = (unsigned int)event->tyre.colour_high << 16 | (unsigned int)event->tyre.colour_low;
    particle.values[4] = event->tyre.size[0];
    particle.values[5] = event->tyre.size[1];
    particle.values[12] = event->tyre.life;
    particle.values[14] = event->tyre.extra;
    particle.words[16] = (unsigned int)event->tyre.flags;
    particle.bytes[0x45] = (unsigned char)event->tyre.particle_kind;
    fx_trail_particle_spawn_interpolated(particle.values, 0, 0, 0);
}

int mfl_netplay_marker_state(int slot, int shift, int current)
{
    unsigned int flag = 1u << (slot + shift);
    if (presenting_markers)
        return !!(presenting_markers->presentation & flag);
    if (role == MFL_NETPLAY_HOST)
        marker_bits = current ? marker_bits | flag : marker_bits & ~flag;
    return current;
}

int mfl_netplay_cup_label(void)
{
    if (role == MFL_NETPLAY_CLIENT && passive)
        return 0;
    if (role == MFL_NETPLAY_HOST && g_race_phase == RACE_PHASE_STANDINGS &&
        point_label_tick != (unsigned int)g_tick_number) {
        point_label_tick = (unsigned int)g_tick_number;
        point_label_serial = point_label_serial % 255 + 1;
        ++g_mfl_point_labels;
    }
    return 1;
}

static RpAtomic *scene_atomic(int i)
{
    if (i < MFL_RWP_OBJECTS)
        return g_rw_6fab78[i];
    i -= MFL_RWP_OBJECTS;
    /* course_falling_objects_update reads the atomic 0x50 bytes before
       g_effects_update_6af734. Each entry is 0x4c words. */
    return i < g_course_object_count ?
        *(RpAtomic **)(g_car_6af6e4 + i * 0x130) : NULL;
}

static unsigned int scene_label(int i)
{
    return i < MFL_RWP_OBJECTS ? g_rw_6fa4b0[i] : 0x80000000u | (unsigned int)(i + 1);
}

static RwMatrix *scene_body_matrix(int i, RpAtomic *atomic)
{
    return i < MFL_RWP_OBJECTS && rwp_owner_object_get(atomic) ? rwp_object_get_matrix(i) : NULL;
}

static RpMaterial *find_barrel_material(RpMaterial *material, void *result)
{
    const char *texture = *(const char *const *)material;
    if (texture && !_strnicmp(texture + 0x10, "Barrel", 6))
        *(int *)result = 1;
    return material;
}

static int scene_barrel(int index, RpAtomic *atomic)
{
    RpGeometry *geometry = *(RpGeometry **)((char *)atomic + 0x18);
    int has_barrel_texture = 0;
    if (index < MFL_RWP_OBJECTS) {
        int type = rwp_object_get_type(index);
        if ((unsigned int)type < 32 &&
            (strstr(g_rwp_objects[type].label, "arrel") || strstr(g_rwp_objects[type].dff, "arrel")))
            return 1;
    }
    if (geometry)
        RpGeometryForAllMaterials(geometry, find_barrel_material, &has_barrel_texture);
    return has_barrel_texture;
}

static void exercise_course_barrel(void)
{
    int i;
    for (i = 0; i < MFL_WORLD_OBJECTS; ++i) {
        RpAtomic *atomic = scene_atomic(i);
        if (!atomic || !scene_barrel(i, atomic))
            continue;
        if (i < MFL_RWP_OBJECTS) {
            const RwMatrix *matrix = scene_body_matrix(i, atomic);
            RwV3d force = {0.3f, 1.1f, 0.45f};
            if (!matrix)
                continue;
            rwp_object_activate(i, &force, &matrix->pos);
        } else {
            char *object = g_car_6af658 + (i - MFL_RWP_OBJECTS) * 0x130;
            union {
                float values[6];
                unsigned int words[6];
            } hit = {0};
            char collider[0x20] = {0};
            /* Run the normal barrel launch callback using its direct-impact branch. */
            memcpy(hit.values, object, 4 * sizeof(float));
            hit.words[4] = 29;
            hit.words[5] = (unsigned int)object;
            course_object_atomic_register_cb_473d50(hit.values, collider);
        }
        g_mfl_test_barrel_label = scene_label(i);
        return;
    }
}

static void capture_scene_presentation(MflNetplayFrame *frame)
{
    int i, col, axis;
    frame->presentation = marker_bits;
    if (frame->phase == RACE_PHASE_RACING)
        for (i = 0; i < (int)driver_count; ++i)
            if (g_particles_653168[i][0].fading_in)
                frame->presentation |= 1u << (MFL_WARNING_SHIFT + i);
    if (frame->phase == RACE_PHASE_STANDINGS)
        frame->presentation |= point_label_serial << MFL_POINT_LABEL_SHIFT;
    frame->weapon_visual_mask = 0;
    memset(frame->world_mask, 0, sizeof frame->world_mask);
    for (i = 0; i < (int)driver_count; ++i) {
        MflNetplayWeaponVisual *visual = &frame->weapon_visual[i];
        memset(visual, 0, sizeof *visual);
        if (frame->phase != RACE_PHASE_RACING)
            continue;
        mfl_capture_weapon_flames(i, visual);
        mfl_capture_weapon_laser(i, visual);
        if (visual->count || visual->laser)
            frame->weapon_visual_mask |= 1u << i;
    }
    for (i = 0; i < MFL_WORLD_OBJECTS; ++i) {
        RpAtomic *atomic = scene_atomic(i);
        RwFrame *root = atomic ? RpAtomic_object_object_parent(atomic) : 0;
        MflNetplayWorldObject object = {0};
        if (root && scene_label(i)) {
            const RwMatrix *body = scene_body_matrix(i, atomic);
            const float *matrix = (const float *)(body ? body : &RwFrame_modelling(root));
            object.label = scene_label(i);
            object.visible = !!(((const unsigned char *)atomic)[2] & 4);
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    object.pose[col * 3 + axis] = matrix[col * 4 + axis];
        } else if (world_baseline[i].label) {
            object = world_baseline[i];
            object.visible = 0;
        } else {
            continue;
        }
        if (!world_baseline[i].label || frame->phase == RACE_PHASE_COUNTDOWN)
            world_baseline[i] = object;
        if (memcmp(&object, &world_baseline[i], sizeof object))
            world_dirty[i] = 1;
        if (world_dirty[i]) {
            frame->world[i] = object;
            frame->world_mask[i / MFL_EFFECT_PAGE_SLOTS] |= 1u << (i % MFL_EFFECT_PAGE_SLOTS);
        }
    }
}

static void present_world_objects(const MflNetplayFrame *frame)
{
    int bank, slot, col, axis;
    for (bank = 0; bank < MFL_WORLD_BANKS; ++bank) {
        if (!frame->world_mask[bank])
            continue;
        for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot) {
            int index = bank * MFL_EFFECT_PAGE_SLOTS + slot;
            const MflNetplayWorldObject *object;
            RpAtomic *atomic;
            RwFrame *root;
            RwMatrix pose = {0};
            RwMatrix *body;
            if (!(frame->world_mask[bank] & (1u << slot)))
                continue;
            object = &frame->world[index];
            atomic = scene_atomic(index);
            root = atomic ? RpAtomic_object_object_parent(atomic) : 0;
            if (!root || object->label != scene_label(index))
                continue;
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    ((float *)&pose)[col * 4 + axis] = object->pose[col * 3 + axis];
            if (memcmp(&RwFrame_modelling(root).pos, &pose.pos, sizeof pose.pos)) {
                ++g_mfl_world_moved;
                if (test_scene && scene_barrel(index, atomic))
                    g_mfl_render_barrel_label = object->label;
            }
            body = scene_body_matrix(index, atomic);
            if (body && body != &RwFrame_modelling(root)) {
                *body = pose;
                RwMatrixUpdate(body);
            }
            RwFrameTransform(root, &pose, rwCOMBINEREPLACE);
            atomic_set_render_flag((char *)atomic, object->visible);
            ++g_mfl_world_applied;
        }
    }
}
#endif

void mfl_netplay_sparks(const float *position, const float *sparks, float first, float second)
{
    MflNetplayImpact event = {0};
    int axis;
    event.kind = MFL_FX_ROCKET;
    event.small_scale = first;
    event.large_scale = second;
    for (axis = 0; axis < 3; ++axis)
        event.spark_position[axis] = sparks[axis];
    record_effect(&event, position);
}

void mfl_netplay_exhaust(const float *position, unsigned char grey)
{
    MflNetplayImpact event = {0};
    event.kind = MFL_FX_EXHAUST;
    event.grey = grey;
    record_effect(&event, position);
}

void mfl_netplay_blast(const float *position)
{
    MflNetplayImpact event = {0};
    if (role != MFL_NETPLAY_HOST)
        return;
    /* The two richer effect hooks run immediately before their explosion_queue call. */
    if (impact_serial && impact_round == g_mfl_netplay_frame.round) {
        const MflNetplayImpact *last = &impact_ring[(impact_serial - 1) % MFL_IMPACTS];
        if ((last->kind == MFL_FX_ROCKET || last->kind == MFL_FX_MORTAR) &&
            last->tick == (unsigned int)g_tick_number && last->position[0] == position[0] &&
            last->position[1] == position[1] && last->position[2] == position[2])
            return;
    }
    event.kind = MFL_FX_BLAST;
    record_effect(&event, position);
}

void mfl_mortar_detonated(const void *shot, const RwV3d *position, float smoke_scale)
{
    MflNetplayImpact event = {0};
    int i = role == MFL_NETPLAY_HOST ? mortar_slot(shot) : -1;
    if (i < 0 || !mortar_birth[i] || !g_mfl_netplay_frame.round || g_race_phase != RACE_PHASE_RACING)
        return;
    mortar_birth[i] = 0;
    if (mortar_marks[i].mark_scale)
        event = mortar_marks[i];
    event.smoke_scale = smoke_scale;
    record_effect(&event, &position->x);
    g_mfl_last_impact = event;
    ++g_mfl_impact_captured;
}

static void capture_impacts(MflNetplayFrame *frame)
{
    unsigned int count = impact_serial < MFL_IMPACTS ? impact_serial : MFL_IMPACTS;
    unsigned int i;
    frame->impact_count = frame->omit_impact = 0;
    if (impact_round != frame->round)
        return;
    for (i = impact_serial - count; i < impact_serial; ++i) {
        const MflNetplayImpact *event = &impact_ring[i % MFL_IMPACTS];
        if (frame->tick - event->tick < MFL_IMPACT_WINDOW)
            frame->impacts[frame->impact_count++] = *event;
    }
    if (drop_rocket && frame->round == 1 && g_mfl_last_sparks.serial &&
        frame->tick - g_mfl_last_sparks.tick < MFL_IMPACT_WINDOW && g_mfl_spark_drops < 3) {
        ++g_mfl_spark_drops;
        frame->omit_impact = 1;
    }
    if (drop_mortar_impact && frame->round == 1 && g_mfl_impact_captured &&
        frame->impact_count && g_mfl_impact_drops < 3) {
        ++g_mfl_impact_drops;
        frame->omit_impact = 1;
    }
}

static void play_mortar_impact(const MflNetplayImpact *event)
{
    static const unsigned char flash[4] = {255, 128, 0, 100};
    static const unsigned char marker[4] = {255, 128, 0, 64};
    RwV3d position = {event->position[0], event->position[1], event->position[2]};
    RwMatrix matrix = {0}, flash_matrix = {0};
    int col, axis;
    if (event->mark_scale) {
        for (col = 0; col < 4; ++col)
            for (axis = 0; axis < 3; ++axis)
                ((float *)&matrix)[col * 4 + axis] = event->surface_pose[col * 3 + axis];
        particle_pool_find_oldest_or_free(0, &matrix, 0);
        effect_sprite_spawn(0, &matrix, marker, 3.0f, 4.0f);
        fx_spawn_from_matrix_2(&matrix, event->mark_scale);
    }
    fx_emitter_spawn_b_default(&position, &g_car_62ac74, 360.0f, event->smoke_scale);
    sfx_play_player_set_at(event->position);
    explosion_decal(&position, 1.2f);
    flash_matrix.flags = 0x20003;
    flash_matrix.right.x = flash_matrix.up.y = flash_matrix.at.z = 1.0f;
    RwMatrixTranslate(&flash_matrix, &position, rwCOMBINEREPLACE);
    RwMatrixRotate(&flash_matrix, &g_car_62ac68, 90.0f, rwCOMBINEPRECONCAT);
    effect_sprite_spawn(1, &flash_matrix, flash, 2.0f, 4.0f);
}

static void present_impacts(const MflNetplayFrame *frame)
{
    unsigned int i, steps;
    int local_tick;
    float elapsed;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    g_weapon_6a6230 = 0;
#endif
    if (impact_view_round != frame->round) {
        impact_view_round = frame->round;
        impact_view_serial = 0;
        impact_view_tick = 0;
    }
    for (i = 0; i < frame->impact_count; ++i) {
        const MflNetplayImpact *event = &frame->impacts[i];
        if (event->serial <= impact_view_serial)
            continue;
        impact_view_serial = event->serial;
        count_effect(event);
        if (event->kind == MFL_FX_MORTAR) {
            play_mortar_impact(event);
            g_mfl_last_impact = *event;
            g_mfl_impact_play_tick = frame->tick;
            ++g_mfl_impact_played;
        } else if (event->kind == MFL_FX_EXHAUST) {
            unsigned char grey = (unsigned char)event->grey;
            unsigned char tint[4] = {grey, grey, grey, 255};
            fx_smoke_particle_spawn_tinted(event->position, 0.2f, tint, 5.0f, 1.5f);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        } else if (event->kind == MFL_FX_GROUND_FIRE || event->kind == MFL_FX_SHOTGUN_HIT) {
            RwMatrix pose = {0};
            int col, axis;
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    ((float *)&pose)[col * 4 + axis] = event->surface_pose[col * 3 + axis];
            if (event->kind == MFL_FX_GROUND_FIRE)
                fx_spawn_from_matrix_2(&pose, event->mark_scale);
            else {
                unsigned int colour = 0xff000000u;
                particle_pool_find_oldest_or_free(1, &pose, (int)&colour);
            }
        } else if (event->kind == MFL_FX_SHELL_EJECTION) {
            unsigned int colour = 0xff2184ffu;
            const float zero[3] = {0};
            fx_spawn_burst_default_scale(event->position, 1, event->surface_pose, &colour, zero, 5.0f);
        } else if (event->kind == MFL_FX_SHOTGUN_FLASH) {
            RwV3d position = {event->position[0], event->position[1], event->position[2]};
            fx_emitter_spawn_b_default(&position, &g_car_62ac74, 90.0f, event->smoke_scale);
        } else if (event->kind == MFL_FX_FLASHBANG) {
            mfl_start_flashbang_visual(event->position);
            sfx_play_at(0x18, event->position);
        } else if (event->kind == MFL_FX_TYRE_SMOKE) {
            play_tyre_smoke(event);
        } else if (event->kind == MFL_FX_WRECK_FIRE) {
            play_wreck_fire(event);
        } else if (event->kind == MFL_FX_WRECK_PART_FIRE) {
            play_wreck_parts(event);
        } else if (event->kind == MFL_FX_WEAPON_SPARK) {
            weapon_particle_spark_emit(event->position, event->smoke_scale);
        } else if (event->kind == MFL_FX_CAR_FIRE) {
            int car = (int)event->surface_pose[0];
            if (car < (int)driver_count)
                fx_explosion_spawn(car, (int)event->surface_pose[1], event->smoke_scale, event->mark_scale);
#endif
        } else {
            RwV3d position = {event->position[0], event->position[1], event->position[2]};
            if (event->kind == MFL_FX_ROCKET) {
                RwV3d p = {event->spark_position[0], event->spark_position[1], event->spark_position[2]};
                fx_emitter_spawn_b_default(&p, &g_car_62ac74, 360.0f, event->small_scale);
                fx_emitter_spawn_b_default(&p, &g_car_62ac74, 360.0f, event->large_scale);
                g_mfl_spark_play_tick = frame->tick;
            }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            if (event->kind == MFL_FX_SCENE_BLAST || event->kind == MFL_FX_BLAST)
                fx_emitter_spawn_a_default(&position, &g_car_62ac74, 360.0f);
#endif
            sfx_play_player_set_at(event->position);
            explosion_decal(&position, 1.2f);
        }
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (impact_view_tick == frame->tick)
#else
    if (!impact_view_serial || impact_view_tick == frame->tick)
#endif
        return;
    steps = impact_view_tick ? frame->tick - impact_view_tick : 1;
    impact_view_tick = frame->tick;
    elapsed = g_tick_seconds;
    g_tick_seconds = (float)(steps > 4 ? 4 : steps) * (1.0f / 60.0f);
    local_tick = g_tick_number;
    g_tick_number = (int)frame->tick;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    {
        RwMatrix *camera = get_viewport_camera_matrix(0);
        if (camera) {
            presenting_markers = frame;
            hud_player_markers_update(camera);
            presenting_markers = NULL;
            for (i = 0; i < (unsigned int)driver_count; ++i)
                trail_set_param(i, 0, !!(frame->presentation & (1u << (MFL_WARNING_SHIFT + i))));
            hud_pickup_icons_update_render();
            g_mfl_warning_masks |= (frame->presentation >> MFL_WARNING_SHIFT) & 15;
        }
    }
    for (i = 0; i < (unsigned int)driver_count; ++i) {
        mfl_present_weapon_flames(i, &frame->weapon_visual[i]);
        g_mfl_flames_drawn += frame->weapon_visual[i].count;
    }
    mfl_present_weapon_laser_glows(frame->weapon_visual);
    if (menu_markers_enabled_for_event())
        mfl_present_airstrikes(frame);
    mfl_present_flashbang_visuals();
    hud_labels_age_and_fade(25 * (steps > 4 ? 4 : steps));
    particles_flush(g_weapon_6a61f0);
    fx_trail_batches_update();
    car_damage_smoke_update();
    trail_render();
    mfl_fx_ring_update_visual();
#endif
    particle_pools_update_and_draw();
    particle_emitters_update_all();
    effect_sprites_update_all();
    fx_ptank_particles_update(g_tick_seconds);
    g_tick_number = local_tick;
    g_tick_seconds = elapsed;
}

static void capture_mortar(MflNetplayFrame *frame)
{
    int i, col, axis;
    frame->mortar_active = 0;
    for (i = 0; i < MFL_MORTAR_SLOTS; ++i) {
        const NativeMortar *native = &g_weapon_6a2a28[i];
        MflNetplayProjectile *mortar = &frame->mortar[i];
        if (native->active && mortar_birth[i] && native->clump) {
            RwFrame *model = *(RwFrame **)((char *)native->clump + 4);
            const float *matrix;
            if (!model)
                continue;
            matrix = (const float *)RwFrameGetLTM(model);
            frame->mortar_active |= 1u << i;
            mortar->launch_tick = mortar_birth[i];
            mortar->age = native->age;
            for (axis = 0; axis < 3; ++axis)
                mortar->launch_position[axis] = mortar_origins[i][axis];
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    mortar->pose[col * 3 + axis] = matrix[col * 4 + axis];
        }
    }
    frame->mortar_visible = frame->mortar_active;
    for (i = 0; i < MFL_MORTAR_BANKS; ++i)
        frame->mortar_bank_tick[i] = frame->tick;
}

static void prepare_mortar_visuals(const MflNetplayFrame *frame)
{
    const MflNetplayFrame *previous = &g_mfl_netplay_frame;
    int i, col, axis;
    for (i = 0; i < MFL_MORTAR_SLOTS; ++i) {
        unsigned int mask = 1u << i;
        const NativeMortar *asset = &g_weapon_6a2a28[i];
        const MflNetplayProjectile *item = &frame->mortar[i];
        NativeMortar *visual = &mortar_visuals[i];
        unsigned int fresh_tick = frame->mortar_bank_tick[i / MFL_EFFECT_PAGE_SLOTS];
        int continued = previous->round == frame->round && (previous->mortar_visible & mask) &&
                        previous->mortar[i].launch_tick == item->launch_tick;
        RwMatrix pose = {0};
        RwFrame *model;
        if (!(frame->mortar_visible & mask)) {
            if ((previous->mortar_visible & mask) && asset->batch) {
                fx_system_flush(asset->batch);
                *(int *)(asset->batch + FX_ACTIVE) = 0;
            }
            continue;
        }
        if (continued && previous->mortar_bank_tick[i / MFL_EFFECT_PAGE_SLOTS] == fresh_tick)
            continue;
        model = asset->clump ? *(RwFrame **)((char *)asset->clump + 4) : 0;
        if (!model || !asset->batch)
            continue;
        for (col = 0; col < 4; ++col)
            for (axis = 0; axis < 3; ++axis)
                ((float *)&pose)[col * 4 + axis] = item->pose[col * 3 + axis];
        RwFrameTransform(model, &pose, rwCOMBINEREPLACE);
        visual->batch = asset->batch;
        visual->position = pose.pos;
        if (!continued)
            for (col = 0; col < 15; ++col)
                visual->trail[col] = pose.pos;
        /* Only the particle generator sees this shadow record. Native flight,
           contact callbacks and the stock shell active bit stay host-only. */
        weapon_mortar_trail_particles_add_n((int)visual);
        if (mortar_sound_round[i] != frame->round || mortar_sound_tick[i] != item->launch_tick) {
            mortar_sound_round[i] = frame->round;
            mortar_sound_tick[i] = item->launch_tick;
            if (frame->tick - item->launch_tick <= 12) {
                sfx_play_at(0x12, item->launch_position);
                sfx_play_at(0x1e, item->launch_position);
                ++g_mfl_mortar_launch_sounds;
            }
        }
    }
}

void mfl_netplay_draw_mortar(void)
{
    int i;
    unsigned int mask = 0;
    if (!passive || !g_mfl_netplay_received)
        return;
    for (i = 0; i < MFL_MORTAR_SLOTS; ++i) {
        const NativeMortar *asset = &g_weapon_6a2a28[i];
        if ((g_mfl_netplay_frame.mortar_visible & (1u << i)) && asset->clump && asset->batch) {
            clump_set_flag_on_atomics(asset->clump, 1);
            RpClumpRender(asset->clump);
            RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)0);
            /* The uploaded trail remains available for each viewport and held page. */
            particles_render(asset->batch + FX_PARTICLE_POOL);
            RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)1);
            mask |= 1u << i;
        }
    }
    g_mfl_mortar_draw_tick = g_mfl_netplay_frame.tick;
    g_mfl_mortar_draw_mask = mask;
    ++g_mfl_mortar_draw_passes;
}

void mfl_rocket_launched(int slot, const RwV3d *origin)
{
    if (role != MFL_NETPLAY_HOST || (unsigned int)slot >= MFL_ROCKET_SLOTS)
        return;
    rocket_birth[slot] = (unsigned int)g_tick_number;
    rocket_origin[slot][0] = origin->x;
    rocket_origin[slot][1] = origin->y;
    rocket_origin[slot][2] = origin->z;
    if (test_rocket && g_mfl_netplay_frame.round == 1 && !rocket_fixture_launch)
        rocket_fixture_launch = rocket_birth[slot];
}

static void capture_rockets(MflNetplayFrame *frame)
{
    int slot, col, axis;
    frame->rocket_active = 0;
    for (slot = 0; slot < MFL_ROCKET_SLOTS; ++slot) {
        const RocketRecord *native = &g_weapon_6a5dd0[slot].flight;
        MflNetplayRocket *rocket = &frame->rockets[slot];
        if (native->field_50 && rocket_birth[slot] && native->frame_holder &&
            (unsigned int)native->field_3c < MFL_NETPLAY_CARS) {
            RwFrame *model = *(RwFrame **)(native->frame_holder + 4);
            const float *matrix;
            if (!model)
                continue;
            matrix = (const float *)RwFrameGetLTM(model);
            frame->rocket_active |= 1u << slot;
            rocket->owner = native->field_3c;
            rocket->flight.launch_tick = rocket_birth[slot];
            rocket->flight.age = native->age;
            for (axis = 0; axis < 3; ++axis)
                rocket->flight.launch_position[axis] = rocket_origin[slot][axis];
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    rocket->flight.pose[col * 3 + axis] = matrix[col * 4 + axis];
        }
    }
    frame->rocket_visible = frame->rocket_active;
    frame->rocket_page_tick = frame->tick;
    frame->omit_rocket = 0;
    if (drop_rocket && frame->round == 1 && frame->rocket_active && rocket_fixture_launch) {
        int burst = g_mfl_rocket_drops[0] < 3 ? 0 : frame->tick - rocket_fixture_launch >= 16 ? 1 : -1;
        if (burst >= 0 && g_mfl_rocket_drops[burst] < 3) {
            ++g_mfl_rocket_drops[burst];
            frame->omit_rocket = 1;
        }
    }
}

static char *rocket_batch(const NativeRocket *asset)
{
    return asset->ribbon ? *(char **)(asset->ribbon + RIBBON_BATCH) : 0;
}

static void clear_rocket_views(unsigned int remove)
{
    int slot;
    for (slot = 0; slot < MFL_ROCKET_SLOTS; ++slot) {
        const NativeRocket *asset = &g_weapon_6a5dd0[slot];
        if (remove & (1u << slot)) {
            char *batch = rocket_batch(asset);
            if (asset->flight.frame_holder)
                clump_set_flag_on_atomics((RpClump *)asset->flight.frame_holder, 0);
            if (batch) {
                fx_system_flush(batch);
                *(int *)(batch + FX_ACTIVE) = 0;
            }
        }
    }
    rocket_displayed &= ~remove;
}

static void stop_rocket_voices(unsigned int keep)
{
    int owner;
    for (owner = 0; owner < driver_count; ++owner)
        if ((rocket_voices & ~keep) & (1u << owner)) {
            sfx_voice_stop(ROCKET_FLIGHT_SOUND, owner);
            ++g_mfl_rocket_loop_stop;
        }
    rocket_voices &= keep;
}

static void present_rockets(const MflNetplayFrame *frame)
{
    const MflNetplayFrame *previous = &g_mfl_netplay_frame;
    unsigned int visible = 0, voices = 0;
    int slot, col, axis;
    rocket_last_frame = timer_ticks();
    if (previous->round != frame->round) {
        clear_rocket_views(rocket_displayed);
        stop_rocket_voices(0);
        for (slot = 0; slot < MFL_ROCKET_SLOTS; ++slot)
            rocket_seen_birth[slot] = 0;
    }
    for (slot = 0; slot < MFL_ROCKET_SLOTS; ++slot) {
        unsigned int mask = 1u << slot;
        const NativeRocket *asset = &g_weapon_6a5dd0[slot];
        const MflNetplayRocket *rocket = &frame->rockets[slot];
        const MflNetplayProjectile *flight = &rocket->flight;
        int continued = (rocket_displayed & mask) && previous->rockets[slot].flight.launch_tick == flight->launch_tick;
        RwFrame *model;
        RwMatrix pose = {0};
        if (!(frame->rocket_visible & mask) || !asset->flight.frame_holder || !rocket_batch(asset))
            continue;
        model = *(RwFrame **)(asset->flight.frame_holder + 4);
        if (!model)
            continue;
        visible |= mask;
        voices |= 1u << rocket->owner;
        if (!continued || frame->rocket_page_tick != previous->rocket_page_tick) {
            for (col = 0; col < 4; ++col)
                for (axis = 0; axis < 3; ++axis)
                    ((float *)&pose)[col * 4 + axis] = flight->pose[col * 3 + axis];
            RwFrameTransform(model, &pose, rwCOMBINEREPLACE);
            if (!continued)
                fx_system_reset_positions(asset->ribbon, &pose.pos);
            fx_ribbon_add_point(asset->ribbon, &pose.pos, 0, 0);
        }
        if (rocket_seen_birth[slot] != flight->launch_tick) {
            rocket_seen_birth[slot] = flight->launch_tick;
            if (frame->tick - flight->launch_tick <= 12) {
                sfx_play_voice_at(ROCKET_LAUNCH_SOUND, flight->launch_position, rocket->owner);
                ++g_mfl_rocket_launch_audio;
            }
        }
        if (!(rocket_voices & (1u << rocket->owner))) {
            rocket_voices |= 1u << rocket->owner;
            sfx_play_voice_at(ROCKET_FLIGHT_SOUND, flight->pose + 9, rocket->owner);
            ++g_mfl_rocket_loop_start;
        }
        sfx_move_playing_voice(ROCKET_FLIGHT_SOUND, flight->pose + 9, rocket->owner);
    }
    clear_rocket_views(rocket_displayed & ~visible);
    stop_rocket_voices(voices);
    rocket_displayed = visible;
}

void mfl_netplay_draw_rockets(void)
{
    int slot;
    if (!passive || !g_mfl_netplay_received)
        return;
    for (slot = 0; slot < MFL_ROCKET_SLOTS; ++slot) {
        const NativeRocket *asset = &g_weapon_6a5dd0[slot];
        if (rocket_displayed & (1u << slot)) {
            clump_set_flag_on_atomics((RpClump *)asset->flight.frame_holder, 1);
            RpClumpRender((RpClump *)asset->flight.frame_holder);
            RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)0);
            /* Keep the uploaded ribbon usable on held snapshots and repeated draws. */
            particles_render(rocket_batch(asset) + FX_PARTICLE_POOL);
            RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)1);
        }
    }
    g_mfl_rocket_draw_mask = rocket_displayed;
    g_mfl_rocket_draw_tick = g_mfl_netplay_frame.tick;
}

void mfl_netplay_car_spawned(unsigned int slot)
{
    if (role == MFL_NETPLAY_HOST && slot < (int)driver_count && g_race_phase == RACE_PHASE_RACING)
        ++g_mfl_spawns[slot];
}

static RwFrame *race_camera_frame(void)
{
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    const char *camera = (const char *)get_viewport_camera(0);
#else
    char *camera = *(char **)(g_car_8c7460 + 0x84);
#endif
    return camera ? *(RwFrame **)(camera + 4) : 0;
}

static void capture_camera(MflNetplayFrame *frame)
{
    RwFrame *camera = race_camera_frame();
    int i;
    frame->camera_fov = camera ? *(float *)(g_car_8c7460 + 0x58) : 0;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        frame->camera_pose[i] = frame->camera_fov ?
            ((float *)&RwFrame_modelling(camera))[i + i / 3] : 0;
}

static void apply_camera(const float *components, float fov, int phase)
{
    RwFrame *camera = race_camera_frame();
    RwMatrix pose = {0};
    int i;
    if (!camera || !fov)
        return;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        ((float *)&pose)[i + i / 3] = components[i];
    RwFrameTransform(camera, &pose, rwCOMBINEREPLACE);
    if (phase == RACE_PHASE_STANDINGS) {
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        RwCamera *viewport = get_viewport_camera(0);
        /* The native cup scene uses a separate lens. Its viewport must
           keep that framing when we restore the host's camera pose. */
        if (viewport) {
#if MFL_FIX_WIDESCREEN
            mfl_widescreen_standings_window(viewport);
#else
            RwV2d window = {0.8f, 0.8f};
            RwCameraSetViewWindow(viewport, &window);
#endif
        }
#endif
    } else {
        *(float *)(g_car_8c7460 + 0x58) = fov;
        camera_update_view_window(g_car_8c7460);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        {
            RwCamera *viewport = get_viewport_camera(0);
            RwCamera *world = *(RwCamera **)(g_car_8c7460 + 0x84);
            if (viewport && world && viewport != world) {
                RwV2d window = RwCamera_viewWindow(world);
                RwCameraSetViewWindow(viewport, &window);
            }
        }
#endif
    }
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static void remember_render_snapshot(const MflNetplayFrame *frame)
{
    NetplayRenderSample *sample;
    int slot;
    if (!frame->camera_fov)
        return;
    if (render_samples_used) {
        const NetplayRenderSample *last = &render_samples[render_samples_used - 1];
        if (last->round != frame->round || last->phase != frame->phase) {
            render_samples_used = 0;
            render_clock = 0;
            standings_elapsed = 0;
        } else if (last->tick == frame->tick) {
            return;
        }
    }
    if (render_samples_used == RENDER_SNAPSHOTS) {
        memmove(render_samples, render_samples + 1, sizeof render_samples - sizeof *render_samples);
        --render_samples_used;
    }
    sample = &render_samples[render_samples_used++];
    sample->tick = frame->tick;
    sample->phase = frame->phase;
    sample->round = frame->round;
    sample->camera_fov = frame->camera_fov;
    sample->elapsed = frame->result.elapsed;
    memcpy(sample->camera, frame->camera_pose, sizeof sample->camera);
    for (slot = 0; slot < (int)driver_count; ++slot) {
        memcpy(sample->car[slot], frame->cars[slot].basis_and_position, sizeof sample->car[slot]);
        sample->spawn[slot] = frame->motion[slot].spawn;
    }
}

static RwMatrix blend_pose(const float *a, const float *b, float alpha)
{
    RwMatrix from = {0}, to = {0}, pose = {0};
    int i;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i) {
        ((float *)&from)[i + i / 3] = a[i];
        ((float *)&to)[i + i / 3] = b[i];
    }
    if (alpha <= 0 || a == b || !memcmp(a, b, 9 * sizeof *a)) {
        pose = from;
        for (i = 0; i < 3; ++i)
            (&pose.pos.x)[i] = a[9 + i] + (b[9 + i] - a[9 + i]) * alpha;
    } else if (alpha >= 1) {
        pose = to;
    } else {
        matrix_interpolate_rotation_translation(&pose, &from, &to, alpha, alpha);
    }
    return pose;
}

static void render_guest_snapshot(void)
{
    const NetplayRenderSample *a = render_samples, *b;
    const NetplayRenderSample *last = &render_samples[render_samples_used - 1];
    unsigned int now = (unsigned int)timer_ticks();
    unsigned int elapsed = render_clock ? now - render_clock : 0;
    double target = last->tick > RENDER_DELAY_TICKS ? last->tick - RENDER_DELAY_TICKS : 0;
    float alpha, components[MFL_MATRIX_COMPONENTS], fov;
    RwCamera *viewport;
    RwMatrix pose;
    int i, slot;
    render_step = elapsed < 150000u ? elapsed * (1.0f / 3000000.0f) : 0.0f;
    if (!render_clock || render_tick < a->tick || target - render_tick > 5.0)
        render_tick = target < a->tick ? a->tick : target;
    else
        render_tick += (double)render_step * (target > render_tick ? 63.0 : 57.0);
    render_clock = now;
    if (render_tick > last->tick)
        render_tick = last->tick;
    while (a < last && (a + 1)->tick <= render_tick)
        ++a;
    b = a < last ? a + 1 : a;
    alpha = a == b ? 0.0f : (float)((render_tick - a->tick) / (b->tick - a->tick));
    pose = blend_pose(a->camera, b->camera, alpha);
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        components[i] = ((const float *)&pose)[i + i / 3];
    fov = a->camera_fov + (b->camera_fov - a->camera_fov) * alpha;
    apply_camera(components, fov, last->phase);
    viewport = get_viewport_camera(0);
    if (viewport)
        g_mfl_render_view_y = RwCamera_viewWindow(viewport).y;
    ++g_mfl_render_samples;
    if (alpha > 0 && alpha < 1)
        ++g_mfl_render_blends;
    for (slot = 0; slot < (int)driver_count; ++slot) {
        const float *next = a->spawn[slot] == b->spawn[slot] ? b->car[slot] : a->car[slot];
        pose = blend_pose(a->car[slot], next, alpha);
        mfl_vehicle_present_pose(slot, &pose, a->tick);
    }
    if (last->phase == RACE_PHASE_STANDINGS) {
        float phase_time = a->elapsed + (b->elapsed - a->elapsed) * alpha;
        if (phase_time > standings_elapsed)
            standings_elapsed = phase_time;
        g_race_652de8 = g_camera_7ef7d8 * k_f_3_3333333en4 - standings_elapsed;
        g_mfl_render_elapsed = standings_elapsed;
    }
    if (point_label_pending) {
        mfl_draw_cup_point_winner((int)point_label_pending - 1);
        point_label_pending = 0;
        ++g_mfl_point_labels;
    }
}

float mfl_netplay_cup_step(float native_step)
{
    return passive && render_samples_used ? render_step : native_step;
}

int mfl_netplay_cup_winner_slot(int native_slot)
{
    if (passive && g_mfl_netplay_frame.phase == RACE_PHASE_STANDINGS)
        return (int)g_mfl_netplay_frame.result.winner - 1;
    return native_slot;
}
void mfl_netplay_restore_race_camera(void)
{
    if (passive && g_mfl_netplay_received && render_samples_used &&
        g_mfl_netplay_frame.phase != RACE_PHASE_WINNER_VIEW)
        render_guest_snapshot();
}

int mfl_netplay_countdown_ready(void)
{
    return role == MFL_NETPLAY_HOST && round_ready && g_mfl_netplay_setup_stage == SETUP_CONFIRMED;
}
#endif

static void present_frame(const MflNetplayFrame *frame)
{
    int slot, column, axis;
    const MflNetplayResult *result = &frame->result;
    int match_end = frame->phase == RACE_PHASE_ROUND_END;
    int entering_match_end = match_end && g_race_phase != RACE_PHASE_ROUND_END;
    g_race_clock_a = (int)frame->clock;
    present_pickups(frame);
    present_paths(frame);
    present_hazards(frame);
    g_phase_timer = (int)frame->phase_timer;
    if ((frame->phase == RACE_PHASE_RACING || frame->phase == RACE_PHASE_STANDINGS || match_end) &&
        (int)frame->phase != g_race_phase) {
        race_set_phase((int)frame->phase);
        if (frame->phase == RACE_PHASE_STANDINGS) {
            hudpanel_reset_all();
            g_intro_banner_text_id = 0;
            intro_banner_start_by_event();
        }
    }
    for (slot = 0; slot < (int)driver_count; ++slot) {
        const MflNetplayCar *remote = &frame->cars[slot];
        struct Car *car = &player_car[slot];
        float *matrix = car->matrices + 16 * (car->matrix_current & 1);
        for (column = 0; column < 4; ++column)
            for (axis = 0; axis < 3; ++axis)
                matrix[column * 4 + axis] = remote->basis_and_position[column * 3 + axis];
        ((RwMatrix *)matrix)->flags &= ~0x20000u;   /* clear RenderWare's identity bit */
        if (MFL_FIX_DEVELOPER_NETPLAY_GROUP || frame->motion[slot].spawn != g_mfl_spawns[slot]) {
            /* car_spawn resets both transform buffers. Do not integrate a second physics step. */
            *(RwMatrix *)(car->matrices + 16 * (1 - (car->matrix_current & 1))) = *(RwMatrix *)matrix;
            g_mfl_spawns[slot] = frame->motion[slot].spawn;
        }
        car->angular_speed = frame->motion[slot].angular_speed;
        for (axis = 0; axis < 3; ++axis) {
            car->angular_velocity[axis] = frame->motion[slot].angular_velocity[axis];
            car->velocity[axis] = remote->velocity[axis];
            car->up[axis] = matrix[4 + axis];
            car->forward[axis] = matrix[8 + axis];
        }
        car->active = result->id ? (result->active_mask >> slot) & 1 : remote->active;
        car->mode = remote->mode;
        car->mode2 = remote->mode2;
        car->speed = remote->speed;
        mfl_vehicle_present_pose(slot, (RwMatrix *)matrix, frame->tick);
    }
    if (result->id || MFL_FIX_DEVELOPER_NETPLAY_GROUP) {
        for (slot = 0; slot < (int)driver_count; ++slot) {
            player_points[slot] = (int)result->points[slot];
            g_round_8d8b60[slot] = result->changes[slot];
            g_round_8d8b80[slot] = result->changes[slot];
        }
    }
    if (result->id) {
        g_race_7ef7fc = (int)result->time_limit_reached;
        g_intro_banner_slide_step = result->banner_slide;
        g_race_652de8 = g_camera_7ef7d8 * k_f_3_3333333en4 - result->elapsed;
    } else {
        float elapsed = g_tick_seconds;
        g_hudpanel_659aa8 = frame->countdown_seconds;
        g_tick_seconds = 0.0f;
        hudpanel_countdown_update();
        g_tick_seconds = elapsed;
        if (!MFL_FIX_DEVELOPER_NETPLAY_GROUP || !frame->camera_fov)
            race_update_cameras(0);
    }
    if (match_end) {
        int winner = (int)result->winner - 1;
        g_car_652df8 = winner;
        g_car_7ef7b0 = winner == 0;
        g_intro_652df4 = result->winner_banner_x;
        g_player_slots[winner].team = result->winner_team;
        if (entering_match_end)
            camera_records_warmup(1, winner);
        race_update_cameras(0);
    }
    apply_camera(frame->camera_pose, frame->camera_fov, frame->phase);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    remember_render_snapshot(frame);
    if (frame->phase == RACE_PHASE_STANDINGS && result->winner &&
        (frame->presentation >> MFL_POINT_LABEL_SHIFT) != point_label_received) {
        point_label_received = frame->presentation >> MFL_POINT_LABEL_SHIFT;
        if (point_label_received)
            point_label_pending = result->winner;
    }
#endif
    /* The local camera also selects body variants. Apply the host's final
       selection after the camera pass, including the first tick of a restart. */
    for (slot = 0; slot < (int)driver_count; ++slot) {
        present_body(slot, &frame->bodies[slot]);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        {
            const struct MflNetplayVehicleAppearance *appearance = &frame->appearance[slot];
            VehicleRecord *vehicle = &g_vehicle_table[slot];
            vehicle->light_factor = appearance->light_factor;
            vehicle->size_factor = appearance->size_factor;
            mfl_vehicle_present_wheels(vehicle, appearance->spin, appearance->steering);
        }
#endif
    }
    if (g_race_phase == RACE_PHASE_COUNTDOWN || g_race_phase == RACE_PHASE_RACING)
        score_panel_update();
    kc_panel_update();
    /* The winner scene can skip the course effects pass. Remove the last
       uploaded slick immediately even when that pass is not drawing. */
    if ((g_mfl_netplay_frame.oil_visible[0] || g_mfl_netplay_frame.oil_visible[1]) &&
        !(frame->oil_visible[0] || frame->oil_visible[1]))
        mfl_flush_oil_visuals();
    prepare_mortar_visuals(frame);
    present_impacts(frame);
    if (frame->camera_fov) {
        RwMatrix *camera = get_viewport_camera_matrix(0);
        if (camera)
            fx_ptank_a_lock_and_fill(camera);
    }
    present_rockets(frame);
    present_props(frame);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    present_world_objects(frame);
#endif
    drawn_mask = 0;
    g_mfl_netplay_frame = *frame;
}

static void receive_host_controls(void)
{
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    MflNetplayInput input[MFL_NETPLAY_CARS];
    unsigned int updates = network_step(0, 0, input), slot;
    unsigned int results = 0, exits = 0;
    unsigned int now = timer_ticks();
    const MflNetplayFrame *frame = &g_mfl_netplay_frame;
    for (slot = 1; slot < driver_count; ++slot) {
        unsigned int bit = 1u << slot;
        if ((updates & bit) && input[slot].round == frame->round) {
            driver_inputs[slot] = input[slot];
            driver_times[slot] = now;
            round_acks |= bit;
            ++g_mfl_group_inputs[slot];
            ++g_mfl_netplay_received;
            g_mfl_netplay_status = 2;
        }
        if ((round_acks & bit) && frame->result.id && driver_inputs[slot].result_ack == frame->result.id) {
            results |= bit;
            if (driver_inputs[slot].match_exit_ack)
                exits |= bit;
        }
    }
    round_ready = round_acks == guest_mask();
    if (results == guest_mask())
        g_mfl_netplay_result_acked = frame->result.id;
    if (frame->phase == RACE_PHASE_WINNER_VIEW && exits == guest_mask())
        g_mfl_netplay_match_exit_acked = frame->result.id;
#else
    MflNetplayInput input;
    if (network_step(0, 0, &input) && input.round == g_mfl_netplay_frame.round) {
        remote_controls = input;
        round_ready = 1;
        received_at = timer_ticks();
        ++g_mfl_netplay_received;
        g_mfl_netplay_status = 2;
        if (remote_controls.result_ack == g_mfl_netplay_frame.result.id)
            g_mfl_netplay_result_acked = remote_controls.result_ack;
        if (g_mfl_netplay_frame.phase == RACE_PHASE_WINNER_VIEW && input.match_exit_ack &&
            input.result_ack == g_mfl_netplay_frame.result.id)
            g_mfl_netplay_match_exit_acked = input.result_ack;
    }
#endif
}

static void reset_round_tracking(void)
{
    round_ready = 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    round_acks = 0;
    marker_bits = 0;
    point_label_serial = point_label_tick = point_label_received = point_label_pending = 0;
    render_samples_used = render_clock = 0;
    render_tick = standings_elapsed = render_step = 0;
    memset(world_baseline, 0, sizeof world_baseline);
    memset(world_dirty, 0, sizeof world_dirty);
#endif
    received_at = 0;
    next_requested = 0;
    test_racing_ticks = 0;
    g_mfl_netplay_result_acked = 0;
    g_mfl_netplay_score_rows_drawn = 0;
    g_mfl_netplay_cup_winner = 0;
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
void mfl_native_room_reset(void)
{
    if (passive && rocket_voices)
        stop_rocket_voices(0);
    exchange = 0;
    role = passive = 0;
    g_mfl_netplay_setup_stage = g_mfl_netplay_status = 0;
    g_mfl_netplay_received = g_mfl_netplay_sent = g_mfl_netplay_native_steps = 0;
    g_mfl_netplay_drawn_tick = g_mfl_netplay_match_exit_acked = 0;
    g_mfl_netplay_remote_throttle = 0;
    setup_acks = drawn_mask = 0;
    impact_round = impact_serial = impact_view_round = impact_view_serial = impact_view_tick = 0;
    rocket_displayed = rocket_last_frame = prop_last_update = 0;
    memset(&g_mfl_netplay_setup, 0, sizeof g_mfl_netplay_setup);
    memset(&g_mfl_netplay_local_setup, 0, sizeof g_mfl_netplay_local_setup);
    memset(&g_mfl_netplay_frame, 0, sizeof g_mfl_netplay_frame);
    memset(driver_inputs, 0, sizeof driver_inputs);
    memset(driver_times, 0, sizeof driver_times);
    memset(mortar_birth, 0, sizeof mortar_birth);
    memset(mortar_sound_round, 0, sizeof mortar_sound_round);
    memset(rocket_birth, 0, sizeof rocket_birth);
    memset(rocket_seen_birth, 0, sizeof rocket_seen_birth);
    memset(g_mfl_spawns, 0, sizeof g_mfl_spawns);
    memset(g_mfl_group_inputs, 0, sizeof g_mfl_group_inputs);
    memset(g_mfl_group_throttles, 0, sizeof g_mfl_group_throttles);
    reset_round_tracking();
}

int mfl_native_room_configure(int slot, int drivers, unsigned short bridge, int model,
                              const char *settings, const char *colours)
{
    MflRaceLink link;
    if (drivers < 2 || drivers > MFL_NETPLAY_CARS || slot < 1 || slot > drivers ||
        (unsigned int)model >= 15)
        return 0;
    driver_count = (unsigned int)drivers;
    room_race_set = slot == 1 ? parse_room_race(settings, (unsigned long)strlen(settings)) : 0;
    if (slot == 1 && (room_race_set != 1 || strlen(colours) != driver_count ||
                      !parse_room_colours(colours, driver_count)))
        return 0;
    local_port = (unsigned short)mfl_native_room_socket(0, 0);
    if (!local_port || !mfl_native_room_socket(slot, bridge))
        return 0;
    link = (MflRaceLink)GetProcAddress(room_link, MFL_RACE_LINK_ENTRY);
    if (!link)
        return 0;
    configured = 1;
    exchange = link;
    role = slot == 1 ? MFL_NETPLAY_HOST : MFL_NETPLAY_CLIENT;
    driver_slot = (unsigned int)(slot - 1);
    peer_port = bridge;
    room_model_group = (unsigned int)model;
    g_mfl_netplay_status = 1;
    return 1;
}
#endif

static void begin_rematch(void)
{
    MflNetplayFrame next = {0};
    /* The native tick restarts at zero. Keep round numbers unique on the socket. */
    next.round = g_mfl_netplay_frame.round + 1;
    g_mfl_netplay_frame = next;
    reset_round_tracking();
    passive = 0;
    drawn_mask = 0;
    g_mfl_netplay_drawn_tick = 0;
    g_mfl_netplay_match_exit_acked = 0;
    g_mfl_netplay_match_banner_slot = 0;
    g_mfl_netplay_match_banner_text = 0;
    g_mfl_netplay_remote_throttle = 0;
    ++g_mfl_netplay_rematches;
    /* Let frontend_init_menus consume the native request for menu state 4. */
    g_ui_69d1f4 = 1;
}

static int results_menu_active(void)
{
    return g_frontend_state == 3 && g_menu_current > 0 && g_menu_current < 14 &&
           g_menu_records[g_menu_current].page_id == MENU_PAGE_RACE_RESULTS;
}

int mfl_netplay_skip_local_stats(void)
{
    return role == MFL_NETPLAY_CLIENT && g_mfl_netplay_received != 0;
}

/* A single offline event normally returns to course selection at this point. */
int mfl_netplay_offer_rematch(void)
{
    return role == MFL_NETPLAY_HOST && g_mfl_netplay_frame.phase == RACE_PHASE_WINNER_VIEW &&
           results_menu_active();
}

void mfl_netplay_results_input(void)
{
    unsigned int controller, now;
    static unsigned int last_press;
    if (g_mfl_netplay_frame.phase != RACE_PHASE_WINNER_VIEW || !results_menu_active())
        return;
    if (role == MFL_NETPLAY_CLIENT && g_menu_69cc48 == 4 && !g_message_state) {
        /* The client can inspect its results. Only the host confirms the next race. */
        for (controller = 0; controller < 12; ++controller)
            g_player_inputs[controller].menu_select = 0;
        return;
    }
    if (role != MFL_NETPLAY_HOST || !test_rematch || g_mfl_netplay_rematches ||
        !g_mfl_netplay_match_exit_acked)
        return;
    now = timer_ticks();
    if (now - match_exit_started < 21000000u || now - last_press < 1500000u)
        return;
    if (g_message_state ? (g_message_state != 2 || (unsigned int)g_message_code != 0xff240000u)
                        : (g_menu_69cc48 != 1 && g_menu_69cc48 != 4))
        return;
    controller = g_player_slots[0].controller;
    if (controller < 4) {
        g_player_inputs_previous[controller].menu_select = 0;
        g_player_inputs[controller].menu_select = 255;
        last_press = now;
    }
}

/* The native results frontend no longer runs race_start_setup. */
void mfl_netplay_frontend_tick(void)
{
    MflNetplayFrame *frame = &g_mfl_netplay_frame;
    MflNetplayInput controls = {0};
    MflNetplayFrame incoming;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    {
        static unsigned long last_setup_ms;
        if (role == MFL_NETPLAY_HOST && g_mfl_netplay_setup_stage == SETUP_SELECTED &&
            g_race_phase < RACE_PHASE_COUNTDOWN && GetTickCount() - last_setup_ms >= 80u) {
            last_setup_ms = GetTickCount();
            setup_step(1, &g_mfl_netplay_setup);
        }
    }
#endif
    if (frame->phase != RACE_PHASE_WINNER_VIEW)
        return;
    if (role == MFL_NETPLAY_HOST && g_race_phase == RACE_PHASE_SETUP &&
        g_menu_next_page == MENU_PAGE_RACE_RESULTS && g_menu_start_race_requested && g_menu_69d1f0 == 4) {
        begin_rematch();
        return;
    }
    if (role == MFL_NETPLAY_CLIENT && results_menu_active() && !g_message_state &&
        network_step(0, &incoming, 0) && incoming.course == frame->course &&
        incoming.round == frame->round + 1 && incoming.phase == RACE_PHASE_COUNTDOWN) {
        message_start_confirmed_event();
        begin_rematch();
        return;
    }
    if (g_mfl_netplay_match_exit_acked || timer_ticks() - match_exit_started >= 18000000u)
        return;
    if (role == MFL_NETPLAY_HOST) {
        receive_host_controls();
        if (g_mfl_netplay_match_exit_acked)
            return;
    }
    if (drop_match_exit && g_mfl_netplay_match_exit_dropped < 3) {
        ++g_mfl_netplay_match_exit_dropped;
        return;
    }
    if (role == MFL_NETPLAY_HOST) {
        network_step(1, frame, 0);
    } else {
        controls.round = frame->round;
        controls.result_ack = frame->result.id;
        controls.match_exit_ack = 1;
        network_step(1, 0, &controls);
    }
}

static void gate_host_continue(void)
{
    unsigned int host = g_player_slots[0].controller;
    unsigned int client = g_player_slots[1].controller;
    const MflNetplayFrame *frame = &g_mfl_netplay_frame;
    int match_end = g_race_phase == RACE_PHASE_ROUND_END;
    if (host >= 4 || client >= 4 || host == client)
        return;
    if ((g_player_inputs[host].menu_select && !g_player_inputs_previous[host].menu_select) ||
        (match_end && g_player_inputs[host].pause && !g_player_inputs_previous[host].pause))
        next_requested = 1;
    if (!match_end && (test_advance == 'M' || (test_advance == '1' && frame->round == 1)) &&
        frame->result.elapsed >= 2.5f)
        next_requested = 1;
    if (match_end && test_match_exit && g_game_652e00 >= 3.0f && g_intro_652df4 == 320.0f)
        next_requested = 1;
    g_player_inputs[host].menu_select = 0;
    g_player_inputs[client].menu_select = 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    {
        unsigned int slot;
        for (slot = 2; slot < driver_count; ++slot) {
            int remote = g_player_slots[slot].controller;
            g_player_inputs[remote].menu_select = 0;
            if (match_end)
                g_player_inputs[remote].pause = 0;
        }
    }
#endif
    if (match_end) {
        g_player_inputs[host].pause = 0;
        g_player_inputs[client].pause = 0;
    }
    if (next_requested && g_mfl_netplay_result_acked == frame->result.id &&
        (match_end ? g_game_652e00 >= 2.0f : g_phase_timer >= 198)) {
        g_player_inputs_previous[host].menu_select = 0;
        g_player_inputs[host].menu_select = 255;
        next_requested = 0;
    }
}

/* On the client, consume the tick once its local course and car loading ended. */
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
int mfl_airstrike_test_target(int controller)
{
    int shooter = test_airstrike - 1;
    unsigned int slot;
    if (!test_airstrike || role != MFL_NETPLAY_HOST || g_mfl_netplay_frame.round != 1 ||
        g_tick_number < 248 || g_tick_number >= 400 || shooter >= (int)driver_count ||
        g_player_slots[shooter].controller != controller)
        return -1;
    for (slot = 0; slot < driver_count; ++slot)
        if ((int)slot != shooter && car_is_active(slot) == 1)
            return (int)slot;
    return -1;
}

static void airstrike_host_fixture(void)
{
    unsigned int slot, shooter = (unsigned int)test_airstrike - 1;
    struct PlayerInput *input;
    if (shooter >= driver_count || g_mfl_netplay_frame.round != 1)
        return;
    if (g_tick_number >= 180 && g_tick_number < 610) {
        for (slot = 0; slot < driver_count; ++slot) {
            input = &g_player_inputs[g_player_slots[slot].controller];
            input->accelerate = 0;
            input->brake = 255;
        }
    }
    if (g_tick_number == 205)
        car_kill(shooter);
    if (shooter == 0) {
        input = &g_player_inputs[g_player_slots[0].controller];
        input->analog_x = g_tick_number >= 212 && g_tick_number < 246 ? 0.35f : 0;
        input->analog_y = g_tick_number >= 212 && g_tick_number < 246 ? 0.75f : 0;
        input->fire_copy = input->fire = g_tick_number >= 325 && g_tick_number < 342 ? 255 : 0;
    }
    if (g_tick_number == 610) {
        int winner = 0;
        while (winner < (int)driver_count && car_is_active(winner) != 1)
            ++winner;
        for (slot = 0; slot < driver_count; ++slot)
            if ((int)slot != winner && car_is_active(slot) == 1)
                car_kill(slot);
    }
}
#endif

int mfl_netplay_before_tick(void)
{
    int controller;
    unsigned int now;
    MflNetplayFrame incoming;
    MflNetplayInput controls = {0};

    if (!mfl_netplay_enabled())
        return 0;
    if (role == MFL_NETPLAY_HOST && g_mfl_netplay_frame.result.id) {
        if (!g_mfl_netplay_result_acked)
            receive_host_controls();
        if (g_race_phase == RACE_PHASE_STANDINGS || g_race_phase == RACE_PHASE_ROUND_END)
            gate_host_continue();
        return 0;
    }
    if (g_mfl_netplay_frame.phase == RACE_PHASE_WINNER_VIEW)
        return 1;
    if (g_race_phase < RACE_PHASE_COUNTDOWN)
        return passive;
    if (!race_slots_valid()) {
        g_mfl_netplay_status = -3;
        return role == MFL_NETPLAY_CLIENT;
    }
    if (g_mfl_netplay_setup_stage == SETUP_SELECTED) {
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        MflRaceSetup loaded, reply[MFL_NETPLAY_CARS];
#else
        MflRaceSetup loaded, reply;
#endif
        capture_setup(&loaded);
        if (!same_setup(&loaded, &g_mfl_netplay_setup) || (int)loaded.course != current_course_id()) {
            g_mfl_netplay_status = -4;
            return 1;
        }
        if (role == MFL_NETPLAY_HOST) {
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            unsigned int mask = setup_step(0, reply), slot;
            for (slot = 1; slot < driver_count; ++slot)
                if ((mask & (1u << slot)) && same_setup(&loaded, &reply[slot]))
                    setup_acks |= 1u << slot;
            if (setup_acks != guest_mask()) {
#else
            if (!setup_step(0, &reply) || !same_setup(&loaded, &reply)) {
#endif
                ++g_mfl_netplay_countdown_waits;
                setup_step(1, &loaded);
                return 1;
            }
            g_mfl_netplay_setup_stage = SETUP_CONFIRMED;
        } else {
            /* Repeat the loaded selection until the first host frame arrives. */
            setup_step(1, &loaded);
        }
    }
    controller = g_player_slots[1].controller;
    if ((unsigned int)controller >= 4 || (unsigned int)g_player_slots[0].controller >= 4 ||
        controller == g_player_slots[0].controller) {
        g_mfl_netplay_status = -3;
        return role == MFL_NETPLAY_CLIENT;
    }
    if (shared_keyboard)
        share_keyboard(g_player_slots[0].controller, controller);
    if (role == MFL_NETPLAY_HOST) {
        if (g_race_phase > RACE_PHASE_RACING)
            return 0;
        receive_host_controls();
        if (!round_ready && g_race_phase == RACE_PHASE_COUNTDOWN) {
            ++g_mfl_netplay_countdown_waits;
            mfl_netplay_after_tick(); /* repeat the paused countdown frame */
            return 1;
        }
        now = timer_ticks();
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        {
            unsigned int slot;
            for (slot = 1; slot < driver_count; ++slot) {
                MflNetplayInput remote = {0};
                struct PlayerInput *input = &g_player_inputs[g_player_slots[slot].controller];
                if ((round_acks & (1u << slot)) && now - driver_times[slot] < 750000)
                    remote = driver_inputs[slot];
                mfl_player2_apply(input, &remote.sample, g_game_state.mirror_mode);
                if (car_is_active(slot) != 1) {
                    input->analog_x = remote.aim_x / 127.0f;
                    input->analog_y = remote.aim_y / 127.0f;
                }
                g_mfl_group_throttles[slot] = remote.sample.throttle;
            }
            controls.sample.throttle = g_mfl_group_throttles[1];
        }
#else
        if (round_ready && now - received_at < 750000)
            controls = remote_controls;
#endif
        if (test_input && g_race_phase == RACE_PHASE_RACING) {
            struct PlayerInput *host_input = &g_player_inputs[g_player_slots[0].controller];
            if (!shared_keyboard)
                host_input->accelerate = 255;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            if (test_airstrike)
                airstrike_host_fixture();
            if (test_wreck_fire && g_mfl_netplay_frame.round == 1 && g_tick_number == 205) {
                extern void car_set_damage(int car, float damage, int side);
                car_set_damage(1, 50.0f, 0);
            }
            if (test_scene && g_mfl_netplay_frame.round == 1) {
                if (g_tick_number == 185)
                    exercise_course_barrel();
                if (g_tick_number >= 205 && g_tick_number < 235)
                    host_input->brake = 255;
            }
            if (test_weapon_fx && g_mfl_netplay_frame.round == 1) {
                int i;
                if (g_tick_number == 195) {
                    for (i = 0; i < (int)driver_count; ++i) {
                        int weapon = test_weapons[test_weapon_fx - 1][i];
                        if (weapon == WEAPON_NONE)
                            continue;
                        if (player_weapon_slots[i].descriptor)
                            player_unequip_weapon_n(&player_weapon_slots[i]);
                        player_equip_weapon_by_index(i, weapon);
                    }
                }
                if (g_tick_number >= 200 && g_tick_number < 226)
                    host_input->fire = 255;
            }
#endif
            if (test_prop && g_mfl_netplay_frame.round == 1 && g_tick_number == 240 &&
                !player_weapon_slots[1].descriptor)
                player_equip_weapon_by_index(1, test_prop);
            if (test_respawn && g_mfl_netplay_frame.round == 1 && g_tick_number == 215) {
                RwV3d position;
                float heading;
                grid_position(g_race_652f5c, 1, MFL_NETPLAY_CARS, &position, &heading);
                car_spawn(1, position.x, position.y, position.z, heading, (unsigned int)&g_car_801b0c);
            }
            if (test_rocket && g_mfl_netplay_frame.round == 1 && g_tick_number == (test_follow ? 205 : 265) &&
                !player_weapon_slots[1].descriptor)
                player_equip_weapon_by_index(1, WEAPON_MISSILE);
            if (test_hazard_steer && current_course_id() == MFL_COURSE_ROUABOUT)
                steer_toward_hazard(host_input);
            if (test_oil_expiry && g_tick_number >= 420) {
                host_input->accelerate = 0;
                host_input->brake = 255;
            }
            /* Let both cars start under power, then give the remote car room to pull away. */
            if (controls.sample.throttle)
                ++test_racing_ticks;
            if ((test_advance == 'M' && test_racing_ticks >= 24) ||
                ((test_prop || test_rocket) && test_racing_ticks >= 300)) {
                host_input->accelerate = 0;
                host_input->brake = 255;
            }
#if !MFL_FIX_DEVELOPER_NETPLAY_GROUP
            if (test_mortar && g_mfl_netplay_frame.round == 1) {
                /* Exercise the native equip and release-to-fire paths on fixed host ticks. */
                if (g_tick_number == 290) {
                    if (player_weapon_slots[1].descriptor)
                        player_unequip_weapon_n(&player_weapon_slots[1]);
                    player_equip_weapon_by_index(1, WEAPON_MORTAR);
                }
                controls.sample.buttons &= ~MFL_INPUT_FIRE;
                if (g_tick_number >= 300 && g_tick_number < 307)
                    controls.sample.buttons |= MFL_INPUT_FIRE;
            }
#endif
        }
#if !MFL_FIX_DEVELOPER_NETPLAY_GROUP
        mfl_player2_apply(&g_player_inputs[controller], &controls.sample, g_game_state.mirror_mode);
#endif
        g_mfl_netplay_remote_throttle = controls.sample.throttle;
        ++g_mfl_netplay_native_steps;
        return 0;
    }

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    controller = g_player_slots[0].controller;
#endif
    passive = 1;
    if (rocket_displayed && timer_ticks() - rocket_last_frame >= 750000u) {
        clear_rocket_views(rocket_displayed);
        stop_rocket_voices(0);
    }
    if (network_step(0, &incoming, 0)) {
        if ((int)incoming.course != current_course_id() || !pickups_match_course(&incoming) ||
            !paths_match_course(&incoming) || !hazards_loaded(incoming.course) || !inventory_assets_loaded(&incoming)) {
            g_mfl_netplay_status = -4;
            return 1;
        }
        if (g_mfl_netplay_setup_stage == SETUP_SELECTED) {
            if (incoming.round != 1 || incoming.phase != RACE_PHASE_COUNTDOWN)
                return 1;
            g_mfl_netplay_setup_stage = SETUP_CONFIRMED;
        }
        if (incoming.phase == RACE_PHASE_WINNER_VIEW) {
            const MflNetplayFrame *current = &g_mfl_netplay_frame;
            if (current->phase == RACE_PHASE_ROUND_END && incoming.round == current->round &&
                incoming.result.id == current->result.id) {
                /* Mirror the native phase 11 Continue. The frontend awards placings and opens the results menu. */
                race_set_phase(RACE_PHASE_WINNER_VIEW);
                race_set_view_player(1);
                g_intro_652df0 = 0;
                g_mfl_netplay_frame = incoming;
                match_exit_started = timer_ticks();
                ++g_mfl_netplay_received;
            }
            return 1;
        }
        if (incoming.round != g_mfl_netplay_frame.round && g_mfl_netplay_frame.round) {
            if (incoming.round != g_mfl_netplay_frame.round + 1 || !g_mfl_netplay_frame.result.id ||
                incoming.phase != RACE_PHASE_COUNTDOWN)
                return 1;
            g_race_652f5c = incoming.restart_grid;
            if (!mfl_netplay_prepare_client_round()) {
                g_mfl_netplay_status = -5;
                return 1;
            }
            reset_round_tracking();
            if (!paths_match_course(&incoming) || !hazards_loaded(incoming.course)) {
                g_mfl_netplay_status = -4;
                return 1;
            }
            g_intro_banner_text_id = 0;
            client_prepared_at = timer_ticks();
        } else if (g_mfl_netplay_frame.result.id && g_mfl_netplay_frame.result.id != incoming.result.id) {
            return 1;
        }
        present_frame(&incoming);
        ++g_mfl_netplay_received;
        g_mfl_netplay_status = 2;
    }
    controls.round = g_mfl_netplay_frame.round;
    if (g_mfl_netplay_frame.result.id) {
        controls.result_ack = g_mfl_netplay_frame.result.id;
        network_step(1, 0, &controls);
    } else if (g_mfl_netplay_received &&
               (!test_delay_ready || controls.round != 2 || timer_ticks() - client_prepared_at >= 900000u)) {
        const struct PlayerInput *input = &g_player_inputs[controller];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        controls.aim_x = (int)(127.0f * fmaxf(-1.0f, fminf(1.0f, input->analog_x)));
        controls.aim_y = (int)(127.0f * fmaxf(-1.0f, fminf(1.0f, input->analog_y)));
#endif
        controls.sample.steering = input->right - input->left;
        controls.sample.throttle = input->accelerate;
        controls.sample.brake = input->brake;
        controls.sample.buttons = (input->fire ? MFL_INPUT_FIRE : 0) | (input->drop ? MFL_INPUT_DROP : 0) |
                                  (input->insult ? MFL_INPUT_TAUNT : 0);
        if (test_input && !shared_keyboard && g_mfl_netplay_frame.phase == RACE_PHASE_RACING)
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            controls.sample.throttle = 177 - 36 * (int)(driver_slot - 1);
#else
            controls.sample.throttle = 177;
#endif
        if (test_follow && controls.round == 1 && g_mfl_netplay_frame.tick >= 150 &&
            g_mfl_netplay_frame.tick < 188)
            controls.sample.throttle = 0;
        if (test_inventory && g_mfl_netplay_frame.phase == RACE_PHASE_RACING && controls.round == 1 &&
            g_mfl_netplay_frame.inventory[1].id == WEAPON_OIL) {
            if (g_mfl_netplay_frame.tick >= 360 && g_mfl_netplay_frame.inventory[1].charge >= 1.0f)
                controls.sample.buttons |= MFL_INPUT_FIRE;
            else if (g_mfl_netplay_frame.tick >= 405)
                controls.sample.buttons |= MFL_INPUT_DROP;
        }
        if (test_oil_expiry && g_mfl_netplay_frame.phase == RACE_PHASE_RACING && g_mfl_netplay_frame.tick >= 420) {
            controls.sample.throttle = 0;
            controls.sample.brake = 255;
        }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (test_airstrike == (int)driver_slot + 1 && controls.round == 1 &&
            g_mfl_netplay_frame.phase == RACE_PHASE_RACING) {
            unsigned int tick = g_mfl_netplay_frame.tick;
            controls.aim_x = tick >= 212 && tick < 246 ? 44 : 0;
            controls.aim_y = tick >= 212 && tick < 246 ? 95 : 0;
            if (tick >= 325 && tick < 342)
                controls.sample.buttons |= MFL_INPUT_FIRE;
        }
        if (test_scene && controls.round == 1 && g_mfl_netplay_frame.phase == RACE_PHASE_RACING &&
            g_mfl_netplay_frame.tick >= 270 && g_mfl_netplay_frame.tick < 560) {
            controls.sample.throttle = 0;
            controls.sample.brake = 255;
        }
        if (test_weapon_fx && controls.round == 1 && g_mfl_netplay_frame.phase == RACE_PHASE_RACING &&
            g_mfl_netplay_frame.tick >= (driver_slot == 4 ? 240u : 200u) &&
            g_mfl_netplay_frame.tick < (driver_slot == 4 ? 255u : 226u))
            controls.sample.buttons |= MFL_INPUT_FIRE;
        if (test_mortar && g_mfl_netplay_frame.phase == RACE_PHASE_RACING && controls.round == 1 &&
            g_mfl_netplay_frame.inventory[1].id == WEAPON_MORTAR &&
            g_mfl_netplay_frame.tick >= 300 && g_mfl_netplay_frame.tick < 307)
            controls.sample.buttons |= MFL_INPUT_FIRE;
#endif
        if (test_prop && g_mfl_netplay_frame.phase == RACE_PHASE_RACING && controls.round == 1 &&
            g_mfl_netplay_frame.inventory[1].id == (unsigned int)test_prop &&
            g_mfl_netplay_frame.tick >= 280 && g_mfl_netplay_frame.tick < 287)
            controls.sample.buttons |= MFL_INPUT_FIRE;
        if (test_rocket && g_mfl_netplay_frame.phase == RACE_PHASE_RACING && controls.round == 1 &&
            g_mfl_netplay_frame.inventory[1].id == WEAPON_MISSILE &&
            g_mfl_netplay_frame.tick >= 280 && g_mfl_netplay_frame.tick < 287)
            controls.sample.buttons |= MFL_INPUT_FIRE;
        network_step(1, 0, &controls);
    }
    return 1;
}

static void capture_points(MflNetplayResult *result, int slot)
{
    int change = g_round_8d8b60[slot];
    result->points[slot] = player_points[slot];
    result->changes[slot] = change >= -2 && change <= 2 ? change : 0;
}

static void capture_result(MflNetplayResult *result)
{
    int slot;
    double elapsed = race_get_time_seconds();
    if (!result->id) {
        result_started = timer_ticks();
        result->id = (unsigned int)g_tick_number;
        if (g_race_phase == RACE_PHASE_ROUND_END) {
            result->winner = g_car_652df8 + 1;
            result->winner_team = g_player_slots[g_car_652df8].team;
        } else {
            result->winner = race_get_last_active_player() + 1;
        }
        for (slot = 0; slot < (int)driver_count; ++slot) {
            capture_points(result, slot);
            if (player_car[slot].active)
                result->active_mask |= 1u << slot;
        }
    }
    result->time_limit_reached = g_race_7ef7fc != 0;
    result->elapsed = elapsed > 0 ? (float)elapsed : 0.0f;
    result->banner_slide = g_intro_banner_slide_step;
    if (g_race_phase == RACE_PHASE_ROUND_END)
        result->winner_banner_x = g_intro_652df4;
}

void mfl_netplay_after_tick(void)
{
    int slot, column, axis;
    MflNetplayFrame *frame = &g_mfl_netplay_frame;
    if (role != MFL_NETPLAY_HOST || !exchange || g_mfl_netplay_setup_stage != SETUP_CONFIRMED)
        return;
    if (frame->phase == RACE_PHASE_WINNER_VIEW)
        return;
    if (frame->phase == RACE_PHASE_ROUND_END && g_race_phase == RACE_PHASE_WINNER_VIEW) {
        frame->phase = RACE_PHASE_WINNER_VIEW;
        frame->tick = g_tick_number;
        match_exit_started = timer_ticks();
        return;
    }
    if (frame->result.id && g_race_phase == RACE_PHASE_FINISHED) {
        MflNetplayFrame next = {0};
        next.round = frame->round + 1;
        next.restart_grid = g_race_652f5c;
        *frame = next;
        reset_round_tracking();
        return;
    }
    if (frame->result.id && g_race_phase != (int)frame->phase) {
        if (!g_mfl_netplay_result_acked && timer_ticks() - result_started < 18000000u)
            network_step(1, frame, 0);
        return;
    }
    if (!race_slots_valid() || (g_race_phase != RACE_PHASE_ROUND_END &&
        (g_race_phase < RACE_PHASE_COUNTDOWN || g_race_phase > RACE_PHASE_STANDINGS)))
        return;
    frame->tick = g_tick_number;
    frame->clock = g_race_clock_a;
    frame->phase = g_race_phase;
    frame->course = current_course_id();
    frame->phase_timer = g_phase_timer;
    frame->countdown_seconds = g_hudpanel_659aa8;
    if (!hazards_loaded(frame->course)) {
        g_mfl_netplay_status = -4;
        return;
    }
    capture_paths(frame);
    capture_hazards(frame);
    capture_inventory(frame);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    capture_scene_presentation(frame);
    mfl_capture_airstrikes(frame);
#endif
    capture_oil(frame);
    capture_mortar(frame);
    capture_rockets(frame);
    capture_props(frame);
    frame->omit_mortar = 0;
    if (drop_mortar && frame->round == 1 && frame->phase == RACE_PHASE_RACING && frame->mortar_active) {
        int streak = g_mfl_mortar_drops[0] < 3 ? 0 : frame->tick >= 340 ? 1 : -1;
        if (streak >= 0 && g_mfl_mortar_drops[streak] < 3) {
            ++g_mfl_mortar_drops[streak];
            frame->omit_mortar = 1;
        }
    }
    frame->omit_oil = 0;
    if (drop_oil && frame->round == 1 && frame->phase == RACE_PHASE_RACING &&
        (frame->oil_active[0] || frame->oil_active[1])) {
        int streak = g_mfl_oil_drops[0] < 3 ? 0 : frame->tick >= 400 ? 1 : -1;
        if (streak >= 0 && g_mfl_oil_drops[streak] < 3) {
            ++g_mfl_oil_drops[streak];
            frame->omit_oil = 1;
        }
    }
    if (!capture_pickups(frame)) {
        g_mfl_netplay_status = -4;
        return;
    }
    if (!frame->round)
        frame->round = 1;
    capture_impacts(frame);
    capture_camera(frame);
    for (slot = 0; slot < (int)driver_count; ++slot) {
        const struct Car *car = &player_car[slot];
        const float *matrix = car->matrices + 16 * (car->matrix_current & 1);
        MflNetplayCar *captured = &frame->cars[slot];
        capture_body(slot, &frame->bodies[slot]);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (!frame->result.id)
            capture_points(&frame->result, slot);
        {
            struct MflNetplayVehicleAppearance *appearance = &frame->appearance[slot];
            const VehicleRecord *vehicle = &g_vehicle_table[slot];
            int wheel;
            memcpy(appearance->spin, &vehicle->part_frames[0x88], sizeof(appearance->spin));
            for (wheel = 0; wheel < 4; ++wheel)
                car_get_wheel_average(&appearance->steering[wheel], slot, wheel);
            appearance->light_factor = vehicle->light_factor;
            appearance->size_factor = vehicle->size_factor;
        }
#endif
        captured->active = car->active != 0;
        captured->mode = car->mode;
        captured->mode2 = car->mode2;
        captured->speed = car->speed;
        frame->motion[slot].spawn = g_mfl_spawns[slot];
        frame->motion[slot].angular_speed = car->angular_speed;
        for (axis = 0; axis < 3; ++axis)
            frame->motion[slot].angular_velocity[axis] = car->angular_velocity[axis];
        for (column = 0; column < 4; ++column)
            for (axis = 0; axis < 3; ++axis)
                captured->basis_and_position[column * 3 + axis] = matrix[column * 4 + axis];
        for (axis = 0; axis < 3; ++axis)
            captured->velocity[axis] = car->velocity[axis];
    }
    if (g_race_phase == RACE_PHASE_STANDINGS || g_race_phase == RACE_PHASE_ROUND_END) {
        capture_result(&frame->result);
        if (drop_results && (test_advance != 'M' || g_race_phase == RACE_PHASE_ROUND_END) &&
            g_mfl_netplay_result_dropped < 3) {
            ++g_mfl_netplay_result_dropped;
            return;
        }
    }
    if (test_respawn && frame->round == 1 && frame->phase == RACE_PHASE_RACING &&
        g_mfl_spawns[1] && g_mfl_spawn_drops < 3) {
        ++g_mfl_spawn_drops;
        return;
    }
    if (drop_pickups && frame->round == 1 && frame->phase == RACE_PHASE_RACING && frame->pickup_count) {
        unsigned int state = frame->pickups[0].state;
        if (state == 2 && g_mfl_pickup_drops[0] < 3) {
            ++g_mfl_pickup_drops[0];
            return;
        }
        if (state == 1 && g_mfl_pickup_drops[0] && g_mfl_pickup_drops[1] < 3) {
            ++g_mfl_pickup_drops[1];
            return;
        }
    }
    if (drop_hazards && frame->round == 1 && frame->phase == RACE_PHASE_RACING &&
        mfl_course_has_hazards(frame->course) && frame->tick >= 200 && g_mfl_hazard_drops < 3) {
        ++g_mfl_hazard_drops;
        return;
    }
    if (drop_inventory && frame->round == 1 && frame->phase == RACE_PHASE_RACING) {
        unsigned int id = frame->inventory[1].id;
        if (id == WEAPON_OIL && g_mfl_inventory_drops[0] < 3) {
            ++g_mfl_inventory_drops[0];
            return;
        }
        if (!id && g_mfl_inventory_drops[0] && g_mfl_inventory_drops[1] < 3) {
            ++g_mfl_inventory_drops[1];
            return;
        }
    }
    network_step(1, frame, 0);
}

void mfl_netplay_vehicle_drawn(int slot)
{
    if (!passive || !g_mfl_netplay_received || (unsigned int)slot >= driver_count)
        return;
    drawn_mask |= 1u << slot;
    if (drawn_mask == (1u << driver_count) - 1)
        g_mfl_netplay_drawn_tick = g_mfl_netplay_frame.tick;
}

void mfl_netplay_score_row_drawn(int slot)
{
    if (g_mfl_netplay_frame.result.id &&
        (g_race_phase == RACE_PHASE_STANDINGS || g_race_phase == RACE_PHASE_ROUND_END) &&
        (unsigned int)slot < (int)driver_count) {
        g_mfl_netplay_displayed_points[slot] = player_points[slot];
        g_mfl_netplay_score_rows_drawn |= 1u << slot;
    }
}

void mfl_netplay_cup_drawn(int slot)
{
    if (g_mfl_netplay_frame.result.id && g_race_phase == RACE_PHASE_STANDINGS) {
        g_mfl_netplay_cup_winner = slot + 1;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (test_scene) {
            RwCamera *viewport = get_viewport_camera(0);
            if (viewport)
                g_mfl_cup_view_window = RwCamera_viewWindow(viewport);
        }
#endif
    }
}

int mfl_netplay_match_score_visible(void)
{
    return g_mfl_netplay_frame.phase == RACE_PHASE_ROUND_END && g_mfl_netplay_frame.result.id;
}

void mfl_netplay_match_banner_drawn(int slot, int text_id)
{
    if (g_race_phase == RACE_PHASE_ROUND_END && mfl_netplay_match_score_visible()) {
        g_mfl_netplay_match_banner_slot = slot + 1;
        g_mfl_netplay_match_banner_text = text_id;
    }
}
