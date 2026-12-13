#ifndef MFL_RACE_LINK_H
#define MFL_RACE_LINK_H

#include "input_sample.h"
#include "mfl_fix.h"

enum { MFL_NETPLAY_HOST = 1, MFL_NETPLAY_CLIENT = 2 };
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { MFL_NETPLAY_CARS = 4 };
#else
enum { MFL_NETPLAY_CARS = 2 };
#endif

/* Two individual human slots in a single Standard Play event. No local pointers. */
typedef struct {
    unsigned int index, course, model_group, powerups, length, markers;
    unsigned int vehicles[MFL_NETPLAY_CARS], colours[MFL_NETPLAY_CARS];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    unsigned int drivers;
#endif
} MflRaceSetup;

static int mfl_setup_valid(const MflRaceSetup *s)
{
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    unsigned int i, colours = 0;
    if (s->drivers < 2 || s->drivers > 4)
        return 0;
    for (i = 0; i < MFL_NETPLAY_CARS; ++i) {
        if (i >= s->drivers) {
            if (s->vehicles[i] || s->colours[i])
                return 0;
        } else {
            if (s->vehicles[i] >= 4 || s->colours[i] >= 6 || (colours & (1u << s->colours[i])))
                return 0;
            colours |= 1u << s->colours[i];
        }
    }
#endif
    return s->index < 45 && s->course < 40 && s->model_group < 15 &&
           s->powerups < 3 && s->length < 3 && s->markers <= 1 &&
           s->vehicles[0] < 4 && s->vehicles[1] < 4 &&
           s->colours[0] < 6 && s->colours[1] < 6 && s->colours[0] != s->colours[1];
}

typedef struct {
    unsigned int active, mode, mode2;
    float basis_and_position[12];
    float velocity[3], speed;
} MflNetplayCar;

/* Physics can stop before the wreck disappears. Only mirror these render bits,
   never the frame pointers, lighting state or local resource flags. */
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { MFL_BODY_FLAGS = 0x3cf8, MFL_PART_WORDS = 4 };
#else
enum { MFL_BODY_FLAGS = 0x3438, MFL_PART_WORDS = 4 };
#endif
typedef struct {
    unsigned int flags, variant, status, controls_disabled;
    float damage[2];
    unsigned int visible_parts[MFL_PART_WORDS];
} MflNetplayBody;

enum { MFL_MAX_PICKUPS = 25 };
typedef struct {
    unsigned char state, icon, special, reserved;
    float remaining, angle, position[3];
} MflNetplayPickup;

/* Native child rotation is 0.05 degrees per time unit. Zero means no path,
   1..7200 encode an absolute rotation modulo one revolution. */
enum { MFL_PATH_SLOTS = 8, MFL_TURN_UNITS = 7200 };
typedef struct {
    unsigned int turn;
    float time;
} MflNetplayPath;

enum { MFL_SPLINE_HAZARDS = 3, MFL_COURSE_ROUABOUT = 2, MFL_COURSE_TIERRA_N = 6 };
enum { MFL_ROTATING_MATRICES = 4, MFL_MATRIX_COMPONENTS = 12 };

static int mfl_course_has_hazards(unsigned int course)
{
    return course == MFL_COURSE_ROUABOUT || course == MFL_COURSE_TIERRA_N;
}

typedef struct {
    unsigned int id, winner, active_mask; /* winner is the one-based slot, or zero */
    unsigned int points[MFL_NETPLAY_CARS];
    int changes[MFL_NETPLAY_CARS];
    unsigned int time_limit_reached;
    unsigned int winner_team; /* native colour index for the match winner banner */
    float elapsed, banner_slide, winner_banner_x;
} MflNetplayResult;

/* IDs from the native descriptor table. Zero encodes an empty inventory. */
static int mfl_inventory_id_valid(unsigned int id)
{
    return id == 0 || id == 7 || (id >= 9 && id <= 12) || (id >= 16 && id <= 19);
}

typedef struct {
    unsigned int id, has_model, visible_atomics;
    float charge;
    float pose[MFL_MATRIX_COMPONENTS];
} MflNetplayInventory;

enum {
    MFL_EFFECT_PAGE_SLOTS = 16,
    MFL_OIL_BANKS = 4, MFL_OIL_SLOTS = MFL_OIL_BANKS * MFL_EFFECT_PAGE_SLOTS,
    MFL_MORTAR_BANKS = 2, MFL_MORTAR_SLOTS = MFL_MORTAR_BANKS * MFL_EFFECT_PAGE_SLOTS,
    MFL_ROCKET_SLOTS = 5, MFL_ROCKET_MASK = (1u << MFL_ROCKET_SLOTS) - 1
};

typedef struct {
    float life, scale;
    float pose[MFL_MATRIX_COMPONENTS];
} MflNetplaySlick;

typedef struct {
    unsigned int launch_tick;
    float age;
    float pose[MFL_MATRIX_COMPONENTS];
    float launch_position[3];
} MflNetplayProjectile;

typedef struct {
    MflNetplayProjectile flight;
    unsigned int owner;
} MflNetplayRocket;

typedef struct {
    float angular_velocity[3], angular_speed;
    unsigned int spawn;
} MflNetplayMotion;

enum { MFL_MINES = 32, MFL_DRUMS = 8, MFL_PROP_BANKS = 3, MFL_PROPS = MFL_MINES + MFL_DRUMS };
typedef struct {
    unsigned int state;
    float time, pose[MFL_MATRIX_COMPONENTS];
} MflNetplayProp;

enum { MFL_IMPACTS = 16, MFL_IMPACT_WINDOW = 18 };
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { MFL_WRECK_FRONT_PART = 0x50, MFL_WRECK_REAR_PART = 0x5a, MFL_WRECK_PARTS = 10 };
#endif
enum { MFL_FX_MORTAR, MFL_FX_ROCKET, MFL_FX_EXHAUST, MFL_FX_BLAST,
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
       MFL_FX_GROUND_FIRE, MFL_FX_WEAPON_SPARK, MFL_FX_CAR_FIRE, MFL_FX_SCENE_BLAST,
       MFL_FX_SHELL_EJECTION, MFL_FX_SHOTGUN_FLASH, MFL_FX_SHOTGUN_HIT, MFL_FX_FLASHBANG,
       MFL_FX_TYRE_SMOKE, MFL_FX_WRECK_FIRE, MFL_FX_WRECK_PART_FIRE,
#endif
       MFL_FX_KINDS };

typedef struct {
    unsigned int serial, tick;
    float position[3];
    union {
        struct { float smoke_scale, mark_scale, surface_pose[MFL_MATRIX_COMPONENTS]; };
        struct { float small_scale, large_scale, spark_position[3]; };
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        struct {
            float colour_low, colour_high, size[2], velocity[3], acceleration[3];
            float life, extra, flags, particle_kind;
        } tyre;
        struct {
            float car, first_part, scale[MFL_WRECK_PARTS];
        } wreck_parts;
#endif
        float grey;
    };
    unsigned int kind;
} MflNetplayImpact;

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum {
    MFL_RWP_OBJECTS = 200, MFL_COURSE_OBJECTS = 256, MFL_WORLD_OBJECTS = MFL_RWP_OBJECTS + MFL_COURSE_OBJECTS,
    MFL_WORLD_BANKS = (MFL_WORLD_OBJECTS + MFL_EFFECT_PAGE_SLOTS - 1) / MFL_EFFECT_PAGE_SLOTS,
    MFL_FLAME_PARTICLES = 25
};
enum { MFL_BRAKE_SHIFT = 0, MFL_WARNING_SHIFT = 4, MFL_POINT_LABEL_SHIFT = 8 };

typedef struct {
    unsigned int label, visible;
    float pose[MFL_MATRIX_COMPONENTS];
} MflNetplayWorldObject;

typedef struct {
    float position[3], age, angle;
} MflNetplayFlame;

typedef struct {
    unsigned int count, laser;
    unsigned char colour[4];
    float laser_pose[MFL_MATRIX_COMPONENTS], glow_position[3];
    MflNetplayFlame flames[MFL_FLAME_PARTICLES];
} MflNetplayWeaponVisual;

enum { MFL_STRIKE_CURSOR = 1, MFL_STRIKE_HIT = 2, MFL_STRIKE_LOCK = 4, MFL_STRIKE_MISSILE = 8 };
typedef struct {
    unsigned int flags;
    float x, y, hover;
    float missile_pose[MFL_MATRIX_COMPONENTS];
} MflNetplayAirstrike;
#endif

typedef struct {
    unsigned int tick, clock, phase, course, round, phase_timer;
    int restart_grid;
    float countdown_seconds;
    MflNetplayCar cars[MFL_NETPLAY_CARS];
    MflNetplayResult result;
    MflNetplayBody bodies[MFL_NETPLAY_CARS];
    unsigned int pickup_count;
    MflNetplayPickup pickups[MFL_MAX_PICKUPS];
    MflNetplayPath paths[MFL_PATH_SLOTS];
    float hazard_cursor[MFL_SPLINE_HAZARDS];
    float rotating[MFL_ROTATING_MATRICES][MFL_MATRIX_COMPONENTS];
    float shadow_length;
    MflNetplayInventory inventory[MFL_NETPLAY_CARS];
    unsigned int oil_active[2], oil_visible[2];
    unsigned int oil_bank_tick[MFL_OIL_BANKS];
    unsigned int omit_oil; /* developer loss injection, never serialized */
    MflNetplaySlick oil[MFL_OIL_SLOTS];
    unsigned int mortar_active, mortar_visible, mortar_bank_tick[MFL_MORTAR_BANKS];
    unsigned int omit_mortar;
    MflNetplayProjectile mortar[MFL_MORTAR_SLOTS];
    unsigned int impact_count, omit_impact;
    MflNetplayImpact impacts[MFL_IMPACTS];
    unsigned int rocket_active, rocket_visible, rocket_page_tick, omit_rocket;
    MflNetplayRocket rockets[MFL_ROCKET_SLOTS];
    MflNetplayMotion motion[MFL_NETPLAY_CARS];
    float camera_pose[MFL_MATRIX_COMPONENTS], camera_fov;
    unsigned int props[2], prop_visible[2], prop_tick[MFL_PROP_BANKS], omit_props;
    MflNetplayProp prop[MFL_PROPS];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    struct MflNetplayVehicleAppearance {
        float spin[4], steering[4];
        float light_factor, size_factor;
    } appearance[MFL_NETPLAY_CARS];
    unsigned int presentation;
    float gun_angles[MFL_NETPLAY_CARS][3];
    unsigned int weapon_visual_mask, world_mask[MFL_WORLD_BANKS];
    MflNetplayWeaponVisual weapon_visual[MFL_NETPLAY_CARS];
    MflNetplayWorldObject world[MFL_WORLD_OBJECTS];
    MflNetplayAirstrike airstrike[MFL_NETPLAY_CARS];
    unsigned int airstrike_enabled;
#endif
} MflNetplayFrame;

typedef struct {
    MflInputSample sample;
    unsigned int result_ack, round;
    unsigned int match_exit_ack;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    int aim_x, aim_y;
#endif
} MflNetplayInput;

/* Supply one message to send or one message to receive per call. Return 1 for a
   message, 0 for no progress, or -1 when the configured socket cannot open. */
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
#define MFL_RACE_LINK_ENTRY "mfl_race_link_v25"
#define MFL_RACE_LINK_FUNCTION mfl_race_link_v25
#else
#define MFL_RACE_LINK_ENTRY "mfl_race_link_v18"
#define MFL_RACE_LINK_FUNCTION mfl_race_link_v18
#endif
typedef int (__cdecl *MflRaceLink)(int role, unsigned short local, unsigned short peer,
    int sending, MflNetplayFrame *frame, MflNetplayInput *controls, MflRaceSetup *setup);

#endif
