#include "race_link.h"
#include <stdint.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>

enum {
    HEADER_SIZE = 16, INPUT_SIZE = HEADER_SIZE + 16, SETUP_SIZE = HEADER_SIZE + 8 + 2 * MFL_NETPLAY_CARS,
    CAR_WORDS = 19, RESULT_WORDS = 8 + 2 * MFL_NETPLAY_CARS,
    BODY_WORDS = 6 + MFL_PART_WORDS,
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    APPEARANCE_SIZE = 26 * MFL_NETPLAY_CARS + 8,
#else
    APPEARANCE_SIZE = 0,
#endif
    FRAME_BASE = HEADER_SIZE + APPEARANCE_SIZE + 4 * (13 + MFL_NETPLAY_CARS * (CAR_WORDS + BODY_WORDS + 2) + RESULT_WORDS
                                    + 2 * MFL_PATH_SLOTS + MFL_SPLINE_HAZARDS
                                    + 5 * MFL_NETPLAY_CARS + MFL_MATRIX_COMPONENTS + 3),
    PICKUP_SIZE = 24, ROTATING_SIZE = 4 * (MFL_ROTATING_MATRICES * MFL_MATRIX_COMPONENTS + 1),
    EQUIPPED_MODEL_SIZE = 4 * (1 + MFL_MATRIX_COMPONENTS),
    EFFECT_HEADER = HEADER_SIZE + 16, EFFECT_RECORD = 4 * (2 + MFL_MATRIX_COMPONENTS),
    PROJECTILE_RECORD = EFFECT_RECORD + 12, ROCKET_RECORD = PROJECTILE_RECORD + 4,
    IMPACT_RECORD = 4 * (8 + MFL_MATRIX_COMPONENTS),
    FRAME_SIZE = FRAME_BASE + MFL_MAX_PICKUPS * PICKUP_SIZE + ROTATING_SIZE + MFL_NETPLAY_CARS * EQUIPPED_MODEL_SIZE,
    MAX_PENDING = 48, INPUT_BUTTONS = MFL_INPUT_FIRE | MFL_INPUT_DROP | MFL_INPUT_TAUNT,
    MAX_AGE_MS = 250
};

static void put_word(unsigned char *at, uint32_t value)
{
    at[0] = (unsigned char)(value >> 24);
    at[1] = (unsigned char)(value >> 16);
    at[2] = (unsigned char)(value >> 8);
    at[3] = (unsigned char)value;
}

static uint32_t get_word(const unsigned char *at)
{
    return ((uint32_t)at[0] << 24) | ((uint32_t)at[1] << 16) |
           ((uint32_t)at[2] << 8) | at[3];
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static void write_short(unsigned char **cursor, unsigned int value)
{
    unsigned char *at = *cursor;
    at[0] = (unsigned char)(value >> 8);
    at[1] = (unsigned char)value;
    *cursor += 2;
}

static unsigned int read_short(const unsigned char **cursor)
{
    const unsigned char *at = *cursor;
    *cursor += 2;
    return ((unsigned int)at[0] << 8) | at[1];
}

static unsigned int encode_angle(float angle)
{
    /* 1/64 degree, biased to an unsigned value. */
    if (!(angle >= -360.0f))
        angle = -360.0f;
    if (angle > 360.0f)
        angle = 360.0f;
    return (unsigned int)(angle * 64.0f + 32768.5f);
}

static float decode_angle(const unsigned char **cursor)
{
    return ((int)read_short(cursor) - 32768) * (1.0f / 64.0f);
}

static unsigned int encode_light(float light)
{
    if (!(light > 0.0f))
        return 0;
    if (light >= 1.0f)
        return 65535;
    return (unsigned int)(light * 65535.0f + 0.5f);
}
#endif

static void write_float(unsigned char **cursor, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    put_word(*cursor, bits);
    *cursor += 4;
}

static int read_float(const unsigned char **cursor, float *value)
{
    uint32_t bits = get_word(*cursor);
    *cursor += 4;
    if ((bits & UINT32_C(0x7f800000)) == UINT32_C(0x7f800000))
        return 0;
    memcpy(value, &bits, sizeof bits);
    return 1;
}

static void write_result(unsigned char *at, const MflNetplayResult *result)
{
    int slot;
    put_word(at, result->id);
    put_word(at + 4, result->winner);
    put_word(at + 8, result->active_mask);
    at += 12;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        put_word(at, result->points[slot]);
        put_word(at + 4, (uint32_t)(result->changes[slot] + 2));
        at += 8;
    }
    put_word(at, result->time_limit_reached);
    put_word(at + 4, result->winner_team);
    at += 8;
    write_float(&at, result->elapsed);
    write_float(&at, result->banner_slide);
    write_float(&at, result->winner_banner_x);
}

static int read_result(const unsigned char *at, MflNetplayResult *result, int match_end)
{
    int slot;
    result->id = get_word(at);
    result->winner = get_word(at + 4);
    result->active_mask = get_word(at + 8);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (result->active_mask >= (1u << MFL_NETPLAY_CARS) || result->winner > MFL_NETPLAY_CARS ||
        (!match_end && result->winner && result->active_mask != (1u << (result->winner - 1))))
        return 0;
#else
    if (result->active_mask > 3 || result->winner > MFL_NETPLAY_CARS ||
        (!match_end && result->winner != (result->active_mask == 3 ? 0 : result->active_mask)))
        return 0;
#endif
    at += 12;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        uint32_t change = get_word(at + 4);
        result->points[slot] = get_word(at);
        if (result->points[slot] > 99 || change > 4)
            return 0;
        result->changes[slot] = (int)change - 2;
        at += 8;
    }
    result->time_limit_reached = get_word(at);
    result->winner_team = get_word(at + 4);
    at += 8;
    if (match_end && (!result->winner || result->points[result->winner - 1] != 8 || result->winner_team > 5))
        return 0;
    return result->time_limit_reached <= 1 && read_float(&at, &result->elapsed) &&
           result->elapsed >= 0 && read_float(&at, &result->banner_slide) && read_float(&at, &result->winner_banner_x);
}

static int valid_pickup(const MflNetplayPickup *p)
{
    int axis;
    /* The engine subtracts the last step before checking for expiry. */
    if (p->state > 3 || p->icon > 22 || p->special > 1 || p->reserved ||
        !(p->remaining >= -1 && p->remaining <= 86400) ||
        !(p->angle >= -1.0e7f && p->angle <= 1.0e7f))
        return 0;
    for (axis = 0; axis < 3; ++axis)
        if (!(p->position[axis] >= -100000 && p->position[axis] <= 100000))
            return 0;
    return 1;
}

static int valid_path(const MflNetplayPath *path)
{
    return path->turn <= MFL_TURN_UNITS && path->time >= 0 && path->time <= 86400 &&
           (path->turn || !path->time);
}

static int valid_hazard_cursor(unsigned int course, float cursor)
{
    return mfl_course_has_hazards(course) ? cursor >= 0 && cursor <= 1 : cursor == 0;
}

static int valid_pose_component(int index, float value)
{
    float limit = index < 9 ? 2.0f : 100000.0f;
    return value >= -limit && value <= limit;
}

static int valid_shadow_length(float value)
{
    return value >= 0 && value <= 16;
}

static int valid_inventory(const MflNetplayInventory *item)
{
    return mfl_inventory_id_valid(item->id) && item->has_model <= 1 &&
           item->charge >= 0 && item->charge <= 1 &&
           (item->id || (!item->has_model && item->charge == 0));
}

static int valid_motion(const MflNetplayFrame *frame)
{
    int i, j;
    const float *p = frame->camera_pose;
    for (i = 0; i < MFL_NETPLAY_CARS; ++i) {
        const MflNetplayMotion *m = &frame->motion[i];
        if (!(m->angular_speed >= 0 && m->angular_speed <= 100000))
            return 0;
        for (j = 0; j < 3; ++j)
            if (!(m->angular_velocity[j] >= -100000 && m->angular_velocity[j] <= 100000))
                return 0;
    }
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        if (!valid_pose_component(i, p[i]))
            return 0;
    /* A zero view factor means no camera was available during load. */
    if (!frame->camera_fov) {
        for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
            if (p[i] != 0)
                return 0;
        return 1;
    }
    for (i = 0; i < 9; i += 3)
        for (j = i; j < 9; j += 3) {
            float dot = p[i] * p[j] + p[i+1] * p[j+1] + p[i+2] * p[j+2];
            float expected = i == j ? 1.0f : 0.0f;
            if (!(dot >= expected - 0.02f && dot <= expected + 0.02f))
                return 0;
        }
    return frame->camera_fov >= 0.01f && frame->camera_fov <= 8.0f;
}

static int write_frame(unsigned char *at, const MflNetplayFrame *frame)
{
    int slot, axis, models = 0;
    if (frame->pickup_count > MFL_MAX_PICKUPS)
        return 0;
    put_word(at, frame->tick);
    put_word(at + 4, frame->clock);
    put_word(at + 8, frame->phase);
    put_word(at + 12, frame->course);
    put_word(at + 16, frame->round);
    put_word(at + 20, frame->phase_timer);
    put_word(at + 24, (uint32_t)frame->restart_grid);
    at += 28;
    write_float(&at, frame->countdown_seconds);
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayCar *car = &frame->cars[slot];
        put_word(at, car->active);
        put_word(at + 4, car->mode);
        put_word(at + 8, car->mode2);
        at += 12;
        for (axis = 0; axis < 12; ++axis)
            write_float(&at, car->basis_and_position[axis]);
        for (axis = 0; axis < 3; ++axis)
            write_float(&at, car->velocity[axis]);
        write_float(&at, car->speed);
    }
    write_result(at, &frame->result);
    at += RESULT_WORDS * 4;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayBody *body = &frame->bodies[slot];
        put_word(at, body->flags);
        put_word(at + 4, body->variant);
        put_word(at + 8, body->status);
        put_word(at + 12, body->controls_disabled);
        at += 16;
        write_float(&at, body->damage[0]);
        write_float(&at, body->damage[1]);
        for (axis = 0; axis < MFL_PART_WORDS; ++axis, at += 4)
            put_word(at, body->visible_parts[axis]);
    }
    for (slot = 0; slot < MFL_PATH_SLOTS; ++slot) {
        const MflNetplayPath *path = &frame->paths[slot];
        if (!valid_path(path))
            return 0;
        put_word(at, path->turn);
        at += 4;
        write_float(&at, path->time);
    }
    for (slot = 0; slot < MFL_SPLINE_HAZARDS; ++slot) {
        if (!valid_hazard_cursor(frame->course, frame->hazard_cursor[slot]))
            return 0;
        write_float(&at, frame->hazard_cursor[slot]);
    }
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayInventory *item = &frame->inventory[slot];
        if (!valid_inventory(item))
            return 0;
        put_word(at, item->id | (item->has_model << 8));
        at += 4;
        write_float(&at, item->charge);
        models += item->has_model;
    }
    put_word(at, frame->oil_active[0]);
    put_word(at + 4, frame->oil_active[1]);
    put_word(at + 8, frame->mortar_active);
    if (frame->rocket_active & ~MFL_ROCKET_MASK)
        return 0;
    put_word(at + 12, frame->rocket_active);
    at += 16;
    if (!valid_motion(frame))
        return 0;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayMotion *motion = &frame->motion[slot];
        for (axis = 0; axis < 3; ++axis)
            write_float(&at, motion->angular_velocity[axis]);
        write_float(&at, motion->angular_speed);
        put_word(at, motion->spawn);
        at += 4;
    }
    for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
        write_float(&at, frame->camera_pose[axis]);
    write_float(&at, frame->camera_fov);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const struct MflNetplayVehicleAppearance *appearance = &frame->appearance[slot];
        for (axis = 0; axis < 4; ++axis) {
            write_short(&at, encode_angle(appearance->spin[axis]));
            write_short(&at, encode_angle(appearance->steering[axis]));
        }
        write_short(&at, encode_light(appearance->light_factor));
        write_short(&at, encode_light(appearance->size_factor));
    }
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot)
        for (axis = 0; axis < 3; ++axis)
            write_short(&at, encode_angle(frame->gun_angles[slot][axis]));
    put_word(at, frame->presentation);
    put_word(at + 4, frame->weapon_visual_mask);
    at += 8;
#endif
    if (frame->props[1] >> MFL_DRUMS)
        return 0;
    put_word(at, frame->props[0]);
    put_word(at + 4, frame->props[1]);
    at += 8;
    put_word(at, frame->pickup_count);
    at += 4;
    for (slot = 0; slot < (int)frame->pickup_count; ++slot) {
        const MflNetplayPickup *p = &frame->pickups[slot];
        if (!valid_pickup(p))
            return 0;
        *at++ = p->state;
        *at++ = p->icon;
        *at++ = p->special;
        *at++ = 0;
        write_float(&at, p->remaining);
        write_float(&at, p->angle);
        for (axis = 0; axis < 3; ++axis)
            write_float(&at, p->position[axis]);
    }
    if (mfl_course_has_hazards(frame->course)) {
        for (slot = 0; slot < MFL_ROTATING_MATRICES; ++slot) {
            for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis) {
                float value = frame->rotating[slot][axis];
                if (!valid_pose_component(axis, value))
                    return 0;
                write_float(&at, value);
            }
        }
        if (!valid_shadow_length(frame->shadow_length))
            return 0;
        write_float(&at, frame->shadow_length);
    }
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayInventory *item = &frame->inventory[slot];
        if (!item->has_model)
            continue;
        put_word(at, item->visible_atomics);
        at += 4;
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis) {
            if (!valid_pose_component(axis, item->pose[axis]))
                return 0;
            write_float(&at, item->pose[axis]);
        }
    }
    return FRAME_BASE + PICKUP_SIZE * (int)frame->pickup_count + models * EQUIPPED_MODEL_SIZE +
           (mfl_course_has_hazards(frame->course) ? ROTATING_SIZE : 0);
}

static int read_frame(const unsigned char *at, int length, MflNetplayFrame *frame)
{
    MflNetplayFrame decoded = {0};
    int slot, axis, match_result, base_length, models = 0;
    if (length < FRAME_BASE - HEADER_SIZE)
        return 0;
    decoded.course = get_word(at + 12);
    decoded.pickup_count = get_word(at + FRAME_BASE - HEADER_SIZE - 4);
    if (decoded.pickup_count > MFL_MAX_PICKUPS)
        return 0;
    base_length = FRAME_BASE - HEADER_SIZE + (int)decoded.pickup_count * PICKUP_SIZE +
                  (mfl_course_has_hazards(decoded.course) ? ROTATING_SIZE : 0);
    if (length < base_length || length > base_length + MFL_NETPLAY_CARS * EQUIPPED_MODEL_SIZE)
        return 0;
    decoded.tick = get_word(at);
    decoded.clock = get_word(at + 4);
    decoded.phase = get_word(at + 8);
    decoded.round = get_word(at + 16);
    decoded.phase_timer = get_word(at + 20);
    decoded.restart_grid = (int)get_word(at + 24);
    /* Phase 9 is the native Continue from the phase 11 winner scene. */
    match_result = decoded.phase == 9 || decoded.phase == 11;
    if (!decoded.round || ((decoded.phase < 5 || decoded.phase > 7) && !match_result))
        return 0;
    at += 28;
    if (!read_float(&at, &decoded.countdown_seconds) || decoded.countdown_seconds < 0)
        return 0;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        MflNetplayCar *car = &decoded.cars[slot];
        car->active = get_word(at);
        car->mode = get_word(at + 4);
        car->mode2 = get_word(at + 8);
        if (car->active > 1)
            return 0;
        at += 12;
        for (axis = 0; axis < 12; ++axis)
            if (!read_float(&at, &car->basis_and_position[axis]))
                return 0;
        for (axis = 0; axis < 3; ++axis)
            if (!read_float(&at, &car->velocity[axis]))
                return 0;
        if (!read_float(&at, &car->speed))
            return 0;
    }
    if (!read_result(at, &decoded.result, match_result) ||
        (decoded.phase == 7 || match_result) != (decoded.result.id != 0))
        return 0;
    at += RESULT_WORDS * 4;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        MflNetplayBody *body = &decoded.bodies[slot];
        body->flags = get_word(at);
        body->variant = get_word(at + 4);
        body->status = get_word(at + 8);
        body->controls_disabled = get_word(at + 12);
        if ((body->flags & ~MFL_BODY_FLAGS) || body->variant > 2 ||
            body->status > 4 || body->controls_disabled > 1)
            return 0;
        at += 16;
        /* A live elimination produced 0x42480001, the float immediately
           above 50. Preserve that native value and reject the next one. */
        for (axis = 0; axis < 2; ++axis)
            if (!read_float(&at, &body->damage[axis]) || body->damage[axis] < 0 ||
                body->damage[axis] > 50.000003814697265625f)
                return 0;
        for (axis = 0; axis < MFL_PART_WORDS; ++axis, at += 4)
            body->visible_parts[axis] = get_word(at);
    }
    for (slot = 0; slot < MFL_PATH_SLOTS; ++slot) {
        MflNetplayPath *path = &decoded.paths[slot];
        path->turn = get_word(at);
        at += 4;
        if (!read_float(&at, &path->time) || !valid_path(path))
            return 0;
    }
    for (slot = 0; slot < MFL_SPLINE_HAZARDS; ++slot)
        if (!read_float(&at, &decoded.hazard_cursor[slot]) ||
            !valid_hazard_cursor(decoded.course, decoded.hazard_cursor[slot]))
            return 0;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        MflNetplayInventory *item = &decoded.inventory[slot];
        unsigned int flags = get_word(at);
        item->id = flags & 255;
        item->has_model = flags >> 8;
        at += 4;
        if (!read_float(&at, &item->charge) || !valid_inventory(item))
            return 0;
        models += item->has_model;
    }
    if (length != base_length + models * EQUIPPED_MODEL_SIZE)
        return 0;
    decoded.oil_active[0] = get_word(at);
    decoded.oil_active[1] = get_word(at + 4);
    decoded.mortar_active = get_word(at + 8);
    decoded.rocket_active = get_word(at + 12);
    if (decoded.rocket_active & ~MFL_ROCKET_MASK)
        return 0;
    at += 16;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        MflNetplayMotion *motion = &decoded.motion[slot];
        for (axis = 0; axis < 3; ++axis)
            if (!read_float(&at, &motion->angular_velocity[axis]))
                return 0;
        if (!read_float(&at, &motion->angular_speed))
            return 0;
        motion->spawn = get_word(at);
        at += 4;
    }
    for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
        if (!read_float(&at, &decoded.camera_pose[axis]))
            return 0;
    if (!read_float(&at, &decoded.camera_fov) || !valid_motion(&decoded))
        return 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        struct MflNetplayVehicleAppearance *appearance = &decoded.appearance[slot];
        for (axis = 0; axis < 4; ++axis) {
            appearance->spin[axis] = decode_angle(&at);
            appearance->steering[axis] = decode_angle(&at);
        }
        appearance->light_factor = read_short(&at) * (1.0f / 65535.0f);
        appearance->size_factor = read_short(&at) * (1.0f / 65535.0f);
    }
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot)
        for (axis = 0; axis < 3; ++axis)
            decoded.gun_angles[slot][axis] = decode_angle(&at);
    decoded.presentation = get_word(at);
    decoded.weapon_visual_mask = get_word(at + 4);
    if ((decoded.presentation & ~0xffffu) || decoded.weapon_visual_mask >= (1u << MFL_NETPLAY_CARS))
        return 0;
    at += 8;
#endif
    decoded.props[0] = get_word(at);
    decoded.props[1] = get_word(at + 4);
    if (decoded.props[1] >> MFL_DRUMS)
        return 0;
    at += 12; /* pickup count checked before decoding the variable tail */
    for (slot = 0; slot < (int)decoded.pickup_count; ++slot) {
        MflNetplayPickup *p = &decoded.pickups[slot];
        p->state = *at++;
        p->icon = *at++;
        p->special = *at++;
        p->reserved = *at++;
        if (!read_float(&at, &p->remaining) || !read_float(&at, &p->angle))
            return 0;
        for (axis = 0; axis < 3; ++axis)
            if (!read_float(&at, &p->position[axis]))
                return 0;
        if (!valid_pickup(p))
            return 0;
    }
    if (mfl_course_has_hazards(decoded.course)) {
        for (slot = 0; slot < MFL_ROTATING_MATRICES; ++slot)
            for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
                if (!read_float(&at, &decoded.rotating[slot][axis]) ||
                    !valid_pose_component(axis, decoded.rotating[slot][axis]))
                    return 0;
        if (!read_float(&at, &decoded.shadow_length) || !valid_shadow_length(decoded.shadow_length))
            return 0;
    }
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        MflNetplayInventory *item = &decoded.inventory[slot];
        if (!item->has_model)
            continue;
        item->visible_atomics = get_word(at);
        at += 4;
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            if (!read_float(&at, &item->pose[axis]) || !valid_pose_component(axis, item->pose[axis]))
                return 0;
    }
    *frame = decoded;
    return 1;
}

enum EffectKind { EFFECT_OIL, EFFECT_MORTAR, EFFECT_ROCKET, EFFECT_PROP, EFFECT_KINDS };
static const char *const effect_magic[EFFECT_KINDS] = {"MFOI", "MFMI", "MFRI", "MFDI"};
static const char impact_magic[] = "MFXI";
static const int effect_bank_count[EFFECT_KINDS] = {MFL_OIL_BANKS, MFL_MORTAR_BANKS, 1, MFL_PROP_BANKS};
static const int effect_record_size[EFFECT_KINDS] = {EFFECT_RECORD, PROJECTILE_RECORD, ROCKET_RECORD, EFFECT_RECORD};

typedef struct {
    uint32_t sequence, time, round, tick, course, mask;
    union {
        MflNetplaySlick oil[MFL_EFFECT_PAGE_SLOTS];
        MflNetplayProjectile mortar[MFL_EFFECT_PAGE_SLOTS];
        MflNetplayRocket rocket[MFL_ROCKET_SLOTS];
        MflNetplayProp prop[MFL_EFFECT_PAGE_SLOTS];
    } records;
} EffectBank;

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { WORLD_STRIDE = 56, FLAME_STRIDE = 20, WEAPON_VISUAL_BASE = 100 };
typedef struct {
    uint32_t sequence, round, tick, course, time, mask;
    MflNetplayWorldObject records[MFL_EFFECT_PAGE_SLOTS];
} WorldPage;

typedef struct {
    uint32_t sequence, round, tick, course, time;
    MflNetplayWeaponVisual visual;
} WeaponPage;

static WorldPage world_pages[MFL_WORLD_BANKS];
static WeaponPage weapon_pages[MFL_NETPLAY_CARS];

static void send_world_pages(SOCKET sock, unsigned char *packet, const MflNetplayFrame *frame)
{
    int bank, slot, axis, sent = 0, i;
    memcpy(packet, "MFWJ", 4);
    for (i = 0; i < MFL_WORLD_BANKS && sent < 3; ++i) {
        unsigned char *at = packet + EFFECT_HEADER;
        unsigned int mask;
        bank = (frame->tick + i) % MFL_WORLD_BANKS;
        mask = frame->world_mask[bank];
        if (!mask)
            continue;
        put_word(packet + HEADER_SIZE + 12, (unsigned int)bank << 16 | mask);
        for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot) {
            const MflNetplayWorldObject *object;
            if (!(mask & (1u << slot)))
                continue;
            object = &frame->world[bank * MFL_EFFECT_PAGE_SLOTS + slot];
            put_word(at, object->label);
            put_word(at + 4, object->visible);
            at += 8;
            for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
                write_float(&at, object->pose[axis]);
        }
        send(sock, (const char *)packet, (int)(at - packet), 0);
        ++sent;
    }
}

static void receive_world_page(const unsigned char *packet, int size, uint32_t epoch)
{
    const unsigned char *at = packet + EFFECT_HEADER;
    WorldPage page = {0};
    unsigned int key = get_word(packet + 28), bank = key >> 16;
    int count = 0, slot, axis;
    page.mask = key & 65535u;
    page.sequence = get_word(packet + 8);
    page.time = get_word(packet + 12);
    page.round = get_word(packet + 16);
    page.tick = get_word(packet + 20);
    page.course = get_word(packet + 24);
    if (!epoch || get_word(packet + 4) != epoch || bank >= MFL_WORLD_BANKS || !page.round ||
        !page.mask || page.course >= 40 || (bank == MFL_WORLD_BANKS - 1 && page.mask > 255u) ||
        GetTickCount() - page.time >= MAX_AGE_MS ||
        (world_pages[bank].round &&
         page.sequence - world_pages[bank].sequence >= UINT32_C(0x80000000)))
        return;
    for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot)
        count += !!(page.mask & (1u << slot));
    if (size != EFFECT_HEADER + count * WORLD_STRIDE)
        return;
    for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot) {
        MflNetplayWorldObject *object = &page.records[slot];
        if (!(page.mask & (1u << slot)))
            continue;
        object->label = get_word(at);
        object->visible = get_word(at + 4);
        at += 8;
        if (!object->label || object->visible > 1)
            return;
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis) {
            float limit = axis < 9 ? 32.0f : 100000.0f;
            if (!read_float(&at, &object->pose[axis]) ||
                object->pose[axis] < -limit || object->pose[axis] > limit)
                return;
        }
    }
    world_pages[bank] = page;
}

static void send_weapon_pages(SOCKET sock, unsigned char *packet, const MflNetplayFrame *frame)
{
    unsigned int slot, i;
    int axis;
    memcpy(packet, "MFWV", 4);
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayWeaponVisual *visual = &frame->weapon_visual[slot];
        unsigned char *at = packet + EFFECT_HEADER;
        if (!(frame->weapon_visual_mask & (1u << slot)))
            continue;
        put_word(packet + HEADER_SIZE + 12, slot << 16 | visual->count);
        put_word(at, visual->laser);
        memcpy(at + 4, visual->colour, 4);
        at += 8;
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            write_float(&at, visual->laser_pose[axis]);
        for (axis = 0; axis < 3; ++axis)
            write_float(&at, visual->glow_position[axis]);
        for (i = 0; i < visual->count; ++i) {
            const MflNetplayFlame *flame = &visual->flames[i];
            for (axis = 0; axis < 3; ++axis)
                write_float(&at, flame->position[axis]);
            write_float(&at, flame->age);
            write_float(&at, flame->angle);
        }
        send(sock, (const char *)packet, (int)(at - packet), 0);
    }
}

static void receive_weapon_page(const unsigned char *packet, int size, uint32_t epoch)
{
    const unsigned char *at = packet + EFFECT_HEADER;
    WeaponPage page = {0};
    unsigned int key = get_word(packet + 28), seat = key >> 16, i;
    int axis;
    page.sequence = get_word(packet + 8);
    page.time = get_word(packet + 12);
    page.round = get_word(packet + 16);
    page.tick = get_word(packet + 20);
    page.course = get_word(packet + 24);
    page.visual.count = key & 65535u;
    if (!epoch || get_word(packet + 4) != epoch || seat >= MFL_NETPLAY_CARS || !page.round ||
        page.course >= 40 || page.visual.count > MFL_FLAME_PARTICLES ||
        size != WEAPON_VISUAL_BASE + (int)page.visual.count * FLAME_STRIDE ||
        GetTickCount() - page.time >= MAX_AGE_MS ||
        (weapon_pages[seat].round &&
         page.sequence - weapon_pages[seat].sequence >= UINT32_C(0x80000000)))
        return;
    page.visual.laser = get_word(at);
    memcpy(page.visual.colour, at + 4, 4);
    at += 8;
    if (page.visual.laser > 2 || (!page.visual.laser && !page.visual.count))
        return;
    for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
        if (!read_float(&at, &page.visual.laser_pose[axis]) ||
            page.visual.laser_pose[axis] < -100000.0f || page.visual.laser_pose[axis] > 100000.0f)
            return;
    for (axis = 0; axis < 3; ++axis)
        if (!read_float(&at, &page.visual.glow_position[axis]) ||
            !valid_pose_component(axis + 9, page.visual.glow_position[axis]))
            return;
    for (i = 0; i < page.visual.count; ++i) {
        MflNetplayFlame *flame = &page.visual.flames[i];
        for (axis = 0; axis < 3; ++axis)
            if (!read_float(&at, &flame->position[axis]) || !valid_pose_component(axis + 9, flame->position[axis]))
                return;
        if (!read_float(&at, &flame->age) || flame->age < 0 || flame->age > 1 ||
            !read_float(&at, &flame->angle) || flame->angle < -3600 || flame->angle > 3600)
            return;
    }
    weapon_pages[seat] = page;
}

typedef struct {
    uint32_t sequence, time, round, tick, course;
    MflNetplayAirstrike slots[MFL_NETPLAY_CARS];
} AirstrikePage;

static AirstrikePage airstrike_page;
enum { AIRSTRIKE_SIZE = EFFECT_HEADER + MFL_NETPLAY_CARS * (16 + 4 * MFL_MATRIX_COMPONENTS) };

static void send_airstrike_page(SOCKET socket_handle, unsigned char *packet, const MflNetplayFrame *frame)
{
    unsigned char *at = packet + EFFECT_HEADER;
    int slot, axis;
    memcpy(packet, "MFAS", 4);
    put_word(packet + 28, 15);
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const MflNetplayAirstrike *v = &frame->airstrike[slot];
        put_word(at, v->flags);
        at += 4;
        write_float(&at, v->x);
        write_float(&at, v->y);
        write_float(&at, v->hover);
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            write_float(&at, v->missile_pose[axis]);
    }
    send(socket_handle, (const char *)packet, AIRSTRIKE_SIZE, 0);
}

static void receive_airstrike_page(const unsigned char *packet, int size, uint32_t epoch)
{
    AirstrikePage page;
    const unsigned char *at = packet + EFFECT_HEADER;
    int slot, axis;
    if (size != AIRSTRIKE_SIZE || !epoch || get_word(packet + 4) != epoch || get_word(packet + 28) != 15)
        return;
    page.sequence = get_word(packet + 8);
    page.time = get_word(packet + 12);
    page.round = get_word(packet + 16);
    page.tick = get_word(packet + 20);
    page.course = get_word(packet + 24);
    if (!page.round || page.course >= 40 || GetTickCount() - page.time >= MAX_AGE_MS ||
        (airstrike_page.round && page.round == airstrike_page.round &&
         page.sequence - airstrike_page.sequence >= UINT32_C(0x80000000)))
        return;
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        MflNetplayAirstrike *v = &page.slots[slot];
        v->flags = get_word(at);
        at += 4;
        if (v->flags > 15 || !read_float(&at, &v->x) || !read_float(&at, &v->y) ||
            !read_float(&at, &v->hover) || v->x < 0 || v->x > 1 || v->y < 0 || v->y > 1 ||
            v->hover < 0 || v->hover > 0.9f)
            return;
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            if (!read_float(&at, &v->missile_pose[axis]) || !valid_pose_component(axis, v->missile_pose[axis]))
                return;
    }
    airstrike_page = page;
}

static void merge_scene_pages(MflNetplayFrame *frame, uint32_t sequence)
{
    unsigned int now = GetTickCount();
    int bank, slot;
    if (frame->phase == 6 && airstrike_page.round == frame->round && airstrike_page.course == frame->course &&
        frame->tick - airstrike_page.tick <= 12 && sequence - airstrike_page.sequence < UINT32_C(0x80000000) &&
        now - airstrike_page.time < MAX_AGE_MS)
        memcpy(frame->airstrike, airstrike_page.slots, sizeof frame->airstrike);
    for (bank = 0; bank < MFL_WORLD_BANKS; ++bank) {
        const WorldPage *page = &world_pages[bank];
        if (page->round != frame->round || page->course != frame->course || page->tick > frame->tick ||
            sequence - page->sequence >= UINT32_C(0x80000000) || now - page->time >= MAX_AGE_MS)
            continue;
        frame->world_mask[bank] = page->mask;
        for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot)
            if (page->mask & (1u << slot))
                frame->world[bank * MFL_EFFECT_PAGE_SLOTS + slot] = page->records[slot];
    }
    for (slot = 0; slot < MFL_NETPLAY_CARS; ++slot) {
        const WeaponPage *page = &weapon_pages[slot];
        if (!(frame->weapon_visual_mask & (1u << slot)) || page->round != frame->round ||
            page->course != frame->course || page->tick > frame->tick || frame->tick - page->tick > 8 ||
            sequence - page->sequence >= UINT32_C(0x80000000) || now - page->time >= MAX_AGE_MS)
            continue;
        frame->weapon_visual[slot] = page->visual;
    }
}
#endif

static int valid_slick(const MflNetplaySlick *slick)
{
    int i;
    if (!(slick->life >= 0 && slick->life <= 1 && slick->scale >= 0 && slick->scale <= 2))
        return 0;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        if (!valid_pose_component(i, slick->pose[i]))
            return 0;
    return 1;
}

static int valid_projectile(const MflNetplayProjectile *flight, uint32_t tick)
{
    int i;
    if (!flight->launch_tick || flight->launch_tick > tick || !(flight->age >= 0 && flight->age <= 4))
        return 0;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i) {
        /* The native shell frame has 2x scale. Its basis can slightly exceed 2
           because the look-at vector is normalized in single precision. */
        float limit = i < 9 ? 2.01f : 100000.0f;
        if (!(flight->pose[i] >= -limit && flight->pose[i] <= limit))
            return 0;
    }
    for (i = 0; i < 3; ++i)
        if (!valid_pose_component(9 + i, flight->launch_position[i]))
            return 0;
    return 1;
}

static int valid_prop(const MflNetplayProp *prop, unsigned int index)
{
    int i;
    if (index >= MFL_PROPS || !(prop->time >= 0 && prop->time <= 86400))
        return 0;
    if (index < MFL_MINES ? (prop->state != 2 && prop->state != 3) :
                            (prop->state != 1 && prop->state != 2))
        return 0;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        if (!valid_pose_component(i, prop->pose[i]))
            return 0;
    return 1;
}

static unsigned int effect_mask(const MflNetplayFrame *frame, enum EffectKind kind, int bank)
{
    unsigned int bits;
    if (kind == EFFECT_ROCKET)
        return frame->rocket_active;
    bits = kind == EFFECT_OIL ? frame->oil_active[bank / 2] :
           kind == EFFECT_PROP ? frame->props[bank / 2] : frame->mortar_active;
    return (bits >> ((bank & 1) * MFL_EFFECT_PAGE_SLOTS)) & 0xffffu;
}

static void send_effect_banks(SOCKET socket_handle, unsigned char *packet, const MflNetplayFrame *frame,
                              enum EffectKind kind)
{
    int bank, slot, axis;
    memcpy(packet, effect_magic[kind], 4); /* Keep the epoch, sequence and time from the frame header. */
    put_word(packet + HEADER_SIZE, frame->round);
    put_word(packet + HEADER_SIZE + 4, frame->tick);
    put_word(packet + HEADER_SIZE + 8, frame->course);
    for (bank = 0; bank < effect_bank_count[kind]; ++bank) {
        unsigned int mask = effect_mask(frame, kind, bank);
        unsigned char *at = packet + EFFECT_HEADER;
        if (!mask)
            continue;
        put_word(packet + HEADER_SIZE + 12, (unsigned int)bank << 16 | mask);
        for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot) {
            int index = bank * MFL_EFFECT_PAGE_SLOTS + slot;
            const float *pose;
            const MflNetplayProjectile *flight = NULL;
            if (!(mask & (1u << slot)))
                continue;
            if (kind == EFFECT_PROP) {
                const MflNetplayProp *prop = &frame->prop[index];
                if (!valid_prop(prop, index))
                    break;
                put_word(at, prop->state);
                at += 4;
                write_float(&at, prop->time);
                pose = prop->pose;
            } else if (kind == EFFECT_OIL) {
                const MflNetplaySlick *slick = &frame->oil[index];
                if (!valid_slick(slick))
                    break;
                write_float(&at, slick->life);
                write_float(&at, slick->scale);
                pose = slick->pose;
            } else {
                flight = kind == EFFECT_ROCKET ? &frame->rockets[index].flight : &frame->mortar[index];
                if (!valid_projectile(flight, frame->tick))
                    break;
                put_word(at, flight->launch_tick);
                at += 4;
                write_float(&at, flight->age);
                pose = flight->pose;
            }
            for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
                write_float(&at, pose[axis]);
            if (flight)
                for (axis = 0; axis < 3; ++axis)
                    write_float(&at, flight->launch_position[axis]);
            if (kind == EFFECT_ROCKET) {
                if (frame->rockets[index].owner >= MFL_NETPLAY_CARS)
                    break;
                put_word(at, frame->rockets[index].owner);
                at += 4;
            }
        }
        if (slot == MFL_EFFECT_PAGE_SLOTS)
            send(socket_handle, (const char *)packet, (int)(at - packet), 0);
    }
}

static void receive_effect_bank(EffectBank banks[], const unsigned char *packet, int size,
                                uint32_t peer_epoch, enum EffectKind kind)
{
    EffectBank entry = {0};
    const unsigned char *at = packet + EFFECT_HEADER;
    unsigned int key, bank;
    int expected = EFFECT_HEADER, slot, axis;
    if (size < EFFECT_HEADER || !peer_epoch || get_word(packet + 4) != peer_epoch)
        return;
    entry.sequence = get_word(packet + 8);
    entry.time = get_word(packet + 12);
    entry.round = get_word(packet + HEADER_SIZE);
    entry.tick = get_word(packet + HEADER_SIZE + 4);
    entry.course = get_word(packet + HEADER_SIZE + 8);
    key = get_word(packet + HEADER_SIZE + 12);
    bank = key >> 16;
    entry.mask = key & 0xffffu;
    if (bank >= (unsigned int)effect_bank_count[kind] || !entry.mask || !entry.round || entry.course >= 40 ||
        (kind == EFFECT_ROCKET && (entry.mask & ~MFL_ROCKET_MASK)) ||
        (kind == EFFECT_PROP && bank == 2 && (entry.mask >> MFL_DRUMS)) ||
        GetTickCount() - entry.time >= MAX_AGE_MS)
        return;
    if (banks[bank].round && (entry.sequence == banks[bank].sequence ||
                             entry.sequence - banks[bank].sequence >= UINT32_C(0x80000000)))
        return;
    for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot)
        if (entry.mask & (1u << slot))
            expected += effect_record_size[kind];
    if (size != expected)
        return;
    for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot) {
        float *pose;
        MflNetplayProjectile *flight = NULL;
        if (!(entry.mask & (1u << slot)))
            continue;
        if (kind == EFFECT_PROP) {
            MflNetplayProp *prop = &entry.records.prop[slot];
            prop->state = get_word(at);
            at += 4;
            if (!read_float(&at, &prop->time))
                return;
            pose = prop->pose;
        } else if (kind == EFFECT_OIL) {
            MflNetplaySlick *slick = &entry.records.oil[slot];
            if (!read_float(&at, &slick->life) || !read_float(&at, &slick->scale))
                return;
            pose = slick->pose;
        } else {
            flight = kind == EFFECT_ROCKET ? &entry.records.rocket[slot].flight : &entry.records.mortar[slot];
            flight->launch_tick = get_word(at);
            at += 4;
            if (!read_float(&at, &flight->age))
                return;
            pose = flight->pose;
        }
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            if (!read_float(&at, &pose[axis]))
                return;
        if (flight)
            for (axis = 0; axis < 3; ++axis)
                if (!read_float(&at, &flight->launch_position[axis]))
                    return;
        if (kind == EFFECT_PROP ? !valid_prop(&entry.records.prop[slot], bank * MFL_EFFECT_PAGE_SLOTS + slot) :
            kind == EFFECT_OIL ? !valid_slick(&entry.records.oil[slot]) : !valid_projectile(flight, entry.tick))
            return;
        if (kind == EFFECT_ROCKET) {
            entry.records.rocket[slot].owner = get_word(at);
            at += 4;
            if (entry.records.rocket[slot].owner >= MFL_NETPLAY_CARS)
                return;
        }
    }
    banks[bank] = entry;
}

static void merge_effect_banks(MflNetplayFrame *frame, EffectBank banks[], uint32_t sequence,
                               enum EffectKind kind)
{
    uint32_t now = GetTickCount();
    int bank, slot;
    for (bank = 0; bank < effect_bank_count[kind]; ++bank) {
        EffectBank *entry = &banks[bank];
        int shift = (bank & 1) * MFL_EFFECT_PAGE_SLOTS;
        unsigned int active = effect_mask(frame, kind, bank);
        if (!entry->mask || entry->course != frame->course || entry->round != frame->round ||
            entry->tick > frame->tick || sequence - entry->sequence >= UINT32_C(0x80000000) ||
            now - entry->time >= MAX_AGE_MS)
            continue;
        /* A cleared slot cannot reappear from an old page when reused. */
        entry->mask &= active;
        active = entry->mask;
        if (!active)
            continue;
        if (kind == EFFECT_PROP) {
            frame->prop_visible[bank / 2] |= active << shift;
            frame->prop_tick[bank] = entry->tick;
        } else if (kind == EFFECT_OIL) {
            frame->oil_visible[bank / 2] |= active << shift;
            frame->oil_bank_tick[bank] = entry->tick;
        } else if (kind == EFFECT_MORTAR) {
            frame->mortar_visible |= active << shift;
            frame->mortar_bank_tick[bank] = entry->tick;
        } else {
            frame->rocket_visible = active;
            frame->rocket_page_tick = entry->tick;
        }
        for (slot = 0; slot < MFL_EFFECT_PAGE_SLOTS; ++slot) {
            int index = bank * MFL_EFFECT_PAGE_SLOTS + slot;
            if (!(active & (1u << slot)))
                continue;
            if (kind == EFFECT_PROP)
                frame->prop[index] = entry->records.prop[slot];
            else if (kind == EFFECT_OIL)
                frame->oil[index] = entry->records.oil[slot];
            else if (kind == EFFECT_MORTAR)
                frame->mortar[index] = entry->records.mortar[slot];
            else
                frame->rockets[index] = entry->records.rocket[slot];
        }
    }
}

typedef struct {
    uint32_t sequence, time, round, tick, course, count;
    MflNetplayImpact records[MFL_IMPACTS];
} ImpactPage;

static int valid_impact(const MflNetplayImpact *impact, uint32_t tick)
{
    int i;
    if (!impact->serial || !impact->tick || impact->tick > tick ||
        tick - impact->tick >= MFL_IMPACT_WINDOW || impact->kind >= MFL_FX_KINDS)
        return 0;
    for (i = 0; i < 3; ++i)
        if (!valid_pose_component(9 + i, impact->position[i]))
            return 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (impact->kind == MFL_FX_WRECK_FIRE) {
        if (!(impact->smoke_scale >= 0.8f && impact->smoke_scale <= 1.0f) ||
            (impact->mark_scale != 0 && !(impact->mark_scale >= 0.4f && impact->mark_scale <= 0.6f)))
            return 0;
        for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
            if (impact->mark_scale ? !valid_pose_component(i, impact->surface_pose[i]) : impact->surface_pose[i] != 0)
                return 0;
        return 1;
    }
    if (impact->kind == MFL_FX_WRECK_PART_FIRE) {
        float car = impact->wreck_parts.car;
        float first = impact->wreck_parts.first_part;
        if (!(car >= 0 && car < MFL_NETPLAY_CARS) || (int)car != car ||
            (first != MFL_WRECK_FRONT_PART && first != MFL_WRECK_REAR_PART))
            return 0;
        for (i = 0; i < MFL_WRECK_PARTS; ++i) {
            float scale = impact->wreck_parts.scale[i];
            if (scale != 0 && !(scale >= 0.4f && scale <= 0.8f))
                return 0;
        }
        return 1;
    }
    if (impact->kind == MFL_FX_TYRE_SMOKE) {
        const float *data = &impact->tyre.colour_low;
        if (!(data[0] >= 0 && data[0] <= 65535 && data[1] >= 0 && data[1] <= 65535) ||
            !(impact->tyre.flags >= 0 && impact->tyre.flags <= 65535) ||
            !(impact->tyre.particle_kind >= 0 && impact->tyre.particle_kind <= 255) ||
            !(impact->tyre.life > 0 && impact->tyre.life <= 60))
            return 0;
        for (i = 2; i <= 9; ++i)
            if (!(data[i] >= -1000 && data[i] <= 1000))
                return 0;
        return impact->tyre.extra >= -1000 && impact->tyre.extra <= 1000;
    }
    if (impact->kind == MFL_FX_GROUND_FIRE || impact->kind == MFL_FX_SHOTGUN_HIT) {
        if ((impact->kind == MFL_FX_GROUND_FIRE &&
             !(impact->mark_scale > 0 && impact->mark_scale <= 8)) || impact->smoke_scale != 0)
            return 0;
        for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
            if (!valid_pose_component(i, impact->surface_pose[i]))
                return 0;
        return 1;
    }
    if (impact->kind == MFL_FX_WEAPON_SPARK)
        return impact->smoke_scale > 0 && impact->smoke_scale <= 32;
    if (impact->kind == MFL_FX_SHOTGUN_FLASH)
        return impact->smoke_scale > 0 && impact->smoke_scale <= 4;
    if (impact->kind == MFL_FX_SHELL_EJECTION) {
        for (i = 0; i < 3; ++i)
            if (impact->surface_pose[i] < -2 || impact->surface_pose[i] > 2)
                return 0;
        return 1;
    }
    if (impact->kind == MFL_FX_CAR_FIRE)
        return impact->smoke_scale > 0 && impact->smoke_scale <= 32 &&
               impact->mark_scale > 0 && impact->mark_scale <= 4 &&
               impact->surface_pose[0] >= 0 && impact->surface_pose[0] < MFL_NETPLAY_CARS &&
               (int)impact->surface_pose[0] == impact->surface_pose[0] &&
               impact->surface_pose[1] >= 0 && impact->surface_pose[1] <= 7 &&
               (int)impact->surface_pose[1] == impact->surface_pose[1];
#endif
    if (impact->kind != MFL_FX_MORTAR) {
        int sparks = impact->kind == MFL_FX_ROCKET;
        for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
            if (sparks && i < 3 ? !valid_pose_component(9 + i, impact->spark_position[i]) :
                                  impact->surface_pose[i] != 0)
                return 0;
        if (sparks)
            return impact->small_scale >= 1 && impact->small_scale <= 1.25f &&
                   impact->large_scale >= 1.5f && impact->large_scale <= 2;
        if (impact->mark_scale != 0)
            return 0;
        if (impact->kind == MFL_FX_EXHAUST)
            return impact->grey >= 98 && impact->grey <= 158 && (int)impact->grey == impact->grey;
        return impact->smoke_scale == 0;
    }
    if (!(impact->smoke_scale >= 1.75f && impact->smoke_scale <= 2.25f) ||
        (impact->mark_scale != 0 && !(impact->mark_scale >= 0.4f && impact->mark_scale <= 0.6f)))
        return 0;
    for (i = 0; i < MFL_MATRIX_COMPONENTS; ++i)
        if (impact->mark_scale ? !valid_pose_component(i, impact->surface_pose[i]) : impact->surface_pose[i] != 0)
            return 0;
    return 1;
}

static void send_impacts(SOCKET socket_handle, unsigned char *packet, const MflNetplayFrame *frame)
{
    unsigned char *at = packet + EFFECT_HEADER;
    unsigned int i;
    int axis;
    if (frame->impact_count > MFL_IMPACTS)
        return;
    memcpy(packet, impact_magic, 4);
    put_word(packet + HEADER_SIZE, frame->round);
    put_word(packet + HEADER_SIZE + 4, frame->tick);
    put_word(packet + HEADER_SIZE + 8, frame->course);
    put_word(packet + HEADER_SIZE + 12, frame->impact_count);
    for (i = 0; i < frame->impact_count; ++i) {
        const MflNetplayImpact *impact = &frame->impacts[i];
        if (!valid_impact(impact, frame->tick))
            return;
        put_word(at, impact->serial);
        put_word(at + 4, impact->tick);
        at += 8;
        for (axis = 0; axis < 3; ++axis)
            write_float(&at, impact->position[axis]);
        write_float(&at, impact->smoke_scale);
        write_float(&at, impact->mark_scale);
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            write_float(&at, impact->surface_pose[axis]);
        put_word(at, impact->kind);
        at += 4;
    }
    send(socket_handle, (const char *)packet, (int)(at - packet), 0);
}

static void receive_impacts(ImpactPage *latest, const unsigned char *packet, int size, uint32_t peer_epoch)
{
    ImpactPage page = {0};
    const unsigned char *at = packet + EFFECT_HEADER;
    unsigned int i;
    int axis;
    if (!peer_epoch || get_word(packet + 4) != peer_epoch)
        return;
    page.sequence = get_word(packet + 8);
    page.time = get_word(packet + 12);
    page.round = get_word(packet + HEADER_SIZE);
    page.tick = get_word(packet + HEADER_SIZE + 4);
    page.course = get_word(packet + HEADER_SIZE + 8);
    page.count = get_word(packet + HEADER_SIZE + 12);
    if (!page.round || page.course >= 40 || !page.count || page.count > MFL_IMPACTS ||
        size != EFFECT_HEADER + (int)page.count * IMPACT_RECORD || GetTickCount() - page.time >= MAX_AGE_MS)
        return;
    if (latest->round && (page.sequence == latest->sequence ||
                          page.sequence - latest->sequence >= UINT32_C(0x80000000)))
        return;
    for (i = 0; i < page.count; ++i) {
        MflNetplayImpact *impact = &page.records[i];
        impact->serial = get_word(at);
        impact->tick = get_word(at + 4);
        at += 8;
        for (axis = 0; axis < 3; ++axis)
            if (!read_float(&at, &impact->position[axis]))
                return;
        if (!read_float(&at, &impact->smoke_scale) || !read_float(&at, &impact->mark_scale))
            return;
        for (axis = 0; axis < MFL_MATRIX_COMPONENTS; ++axis)
            if (!read_float(&at, &impact->surface_pose[axis]))
                return;
        impact->kind = get_word(at);
        at += 4;
        if (!valid_impact(impact, page.tick) ||
            (i && (impact->serial <= page.records[i - 1].serial || impact->tick < page.records[i - 1].tick)))
            return;
    }
    *latest = page;
}

static void merge_impacts(MflNetplayFrame *frame, const ImpactPage *page, uint32_t sequence)
{
    unsigned int i;
    if (page->round != frame->round || page->course != frame->course || page->tick > frame->tick ||
        sequence - page->sequence >= UINT32_C(0x80000000) || GetTickCount() - page->time >= MAX_AGE_MS)
        return;
    for (i = 0; i < page->count; ++i)
        if (frame->tick - page->records[i].tick < MFL_IMPACT_WINDOW)
            frame->impacts[frame->impact_count++] = page->records[i];
}

static void write_setup(unsigned char *at, const MflRaceSetup *s)
{
    unsigned int i;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    at[0] = (unsigned char)s->drivers;
#else
    at[0] = MFL_NETPLAY_CARS;
#endif
    at[1] = 0; /* solo Standard Play */
    at[2] = (unsigned char)s->index;
    at[3] = (unsigned char)s->course;
    at[4] = (unsigned char)s->model_group;
    at[5] = (unsigned char)s->powerups;
    at[6] = (unsigned char)s->length;
    at[7] = (unsigned char)s->markers;
    for (i = 0; i < MFL_NETPLAY_CARS; ++i) {
        at[8 + i] = (unsigned char)s->vehicles[i];
        at[8 + MFL_NETPLAY_CARS + i] = (unsigned char)s->colours[i];
    }
}

static int read_setup(const unsigned char *at, MflRaceSetup *setup)
{
    MflRaceSetup decoded = {0};
    unsigned int i;
    decoded.index = at[2];
    decoded.course = at[3];
    decoded.model_group = at[4];
    decoded.powerups = at[5];
    decoded.length = at[6];
    decoded.markers = at[7];
    for (i = 0; i < MFL_NETPLAY_CARS; ++i) {
        decoded.vehicles[i] = at[8 + i];
        decoded.colours[i] = at[8 + MFL_NETPLAY_CARS + i];
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    decoded.drivers = at[0];
    if (at[1] || !mfl_setup_valid(&decoded))
        return 0;
#else
    if (at[0] != MFL_NETPLAY_CARS || at[1] || !mfl_setup_valid(&decoded))
        return 0;
#endif
    *setup = decoded;
    return 1;
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static SOCKET room_socket = INVALID_SOCKET;
static unsigned int room_generation;
static unsigned short room_port;
static unsigned char room_slot;

/* A lobby owns its bound loopback port until it closes. A new race on that
   socket starts with fresh sequence numbers, effects and peer state. */
__declspec(dllexport) int __cdecl mfl_race_link_room_v25(int slot, unsigned short bridge)
{
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (slot < 0) {
        if (room_socket != INVALID_SOCKET) {
            closesocket(room_socket);
            WSACleanup();
        }
        room_socket = INVALID_SOCKET;
        room_port = room_slot = 0;
        ++room_generation;
        return 0;
    }
    if (!slot) {
        WSADATA winsock;
        u_long nonblocking = 1;
        int exclusive = 1, size = sizeof address;
        if (room_socket != INVALID_SOCKET)
            return room_port;
        if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
            return 0;
        room_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (room_socket == INVALID_SOCKET) {
            WSACleanup();
            return 0;
        }
        if (setsockopt(room_socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       (const char *)&exclusive, sizeof exclusive) != 0 ||
            ioctlsocket(room_socket, FIONBIO, &nonblocking) != 0 ||
            bind(room_socket, (const struct sockaddr *)&address, sizeof address) != 0 ||
            getsockname(room_socket, (struct sockaddr *)&address, &size) != 0)
            return mfl_race_link_room_v25(-1, 0);
        room_port = ntohs(address.sin_port);
        return room_port;
    }
    if (slot > MFL_NETPLAY_CARS || !bridge || bridge == room_port || room_socket == INVALID_SOCKET)
        return 0;
    address.sin_port = htons(bridge);
    if (connect(room_socket, (const struct sockaddr *)&address, sizeof address) != 0)
        return 0;
    /* Keep a setup sent by the host after the guest joined the new roster.
       Epoch and setup validation reject previous-race traffic. */
    room_slot = (unsigned char)slot;
    ++room_generation;
    return 1;
}
#endif

static SOCKET open_peer(unsigned short local, unsigned short peer)
{
    WSADATA winsock;
    struct sockaddr_in address = {0};
    SOCKET socket_handle;
    int exclusive = 1;
    u_long nonblocking = 1;
    /* Optional loopback hop for the room manager. The game's logical port
       pair stays intact for the existing local keyboard routing. */
    char text[6];
    DWORD n = GetEnvironmentVariableA("MFL_NETPLAY_BRIDGE_PORT", text, sizeof text);
    if (n) {
        unsigned int value = 0;
        if (n >= sizeof text)
            return INVALID_SOCKET;
        for (DWORD i = 0; i < n; ++i) {
            if (text[i] < '0' || text[i] > '9')
                return INVALID_SOCKET;
            value = 10 * value + (unsigned int)(text[i] - '0');
        }
        if (!value || value > 65535 || value == local)
            return INVALID_SOCKET;
        peer = (unsigned short)value;
    }

    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
        return INVALID_SOCKET;
    socket_handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_handle != INVALID_SOCKET) {
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(local);
        if (setsockopt(socket_handle, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       (const char *)&exclusive, sizeof exclusive) == 0 &&
            ioctlsocket(socket_handle, FIONBIO, &nonblocking) == 0 &&
            bind(socket_handle, (const struct sockaddr *)&address, sizeof address) == 0) {
            address.sin_port = htons(peer);
            if (connect(socket_handle, (const struct sockaddr *)&address, sizeof address) == 0)
                return socket_handle;
        }
        closesocket(socket_handle);
    }
    WSACleanup();
    return INVALID_SOCKET;
}

__declspec(dllexport) int __cdecl MFL_RACE_LINK_FUNCTION(int role, unsigned short local, unsigned short peer,
    int sending, MflNetplayFrame *frame, MflNetplayInput *controls, MflRaceSetup *setup)
{
    static SOCKET socket_handle = INVALID_SOCKET;
    static uint32_t send_sequence, recv_sequence[MFL_NETPLAY_CARS], epoch, peer_epoch[MFL_NETPLAY_CARS];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    static unsigned char local_slot;
    static unsigned int used_generation;
#endif
    static EffectBank effect_banks[EFFECT_KINDS][MFL_OIL_BANKS];
    static ImpactPage impact_page;
    static int opened;
    uint32_t now = GetTickCount();
    unsigned char packet[FRAME_SIZE + 1];
    int type = (role == MFL_NETPLAY_HOST) == !!sending;
    int length = setup ? SETUP_SIZE : type ? FRAME_SIZE : INPUT_SIZE;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    const char *magic = setup ? (type ? "MFPJ" : "MFAJ") : (type ? "MFSJ" : "MFCJ");
    if (!type)
        ++length; /* The guest packet carries its room seat at the end. */
#else
    const char *magic = setup ? (type ? "MFPI" : "MFAI") : (type ? "MFSI" : "MFCI");
#endif
    int i, accepted = 0;

    if (setup ? (frame || controls || (sending && !mfl_setup_valid(setup)))
              : (type ? (!frame || controls) : (!controls || frame)))
        return -1;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (local == room_port && room_slot != 0) {
        if (used_generation != room_generation) {
            used_generation = room_generation;
            socket_handle = room_socket;
            local_slot = room_slot;
            send_sequence = 0;
            memset(recv_sequence, 0, sizeof recv_sequence);
            memset(peer_epoch, 0, sizeof peer_epoch);
            memset(effect_banks, 0, sizeof effect_banks);
            memset(&impact_page, 0, sizeof impact_page);
            memset(world_pages, 0, sizeof world_pages);
            memset(weapon_pages, 0, sizeof weapon_pages);
            memset(&airstrike_page, 0, sizeof airstrike_page);
            epoch = (now ^ GetCurrentProcessId() ^ room_generation) | 1u;
            opened = 1;
        }
    }
#endif
    if (!opened) {
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        char slot[2];
        if (GetEnvironmentVariableA("MFL_NETPLAY_SLOT", slot, sizeof slot) != 1 ||
            (role == MFL_NETPLAY_HOST ? slot[0] != '1' : slot[0] < '2' || slot[0] > '4'))
            return -1;
        local_slot = (unsigned char)(slot[0] - '0');
#endif
        socket_handle = open_peer(local, peer);
        epoch = now ^ GetCurrentProcessId();
        if (epoch == 0)
            epoch = 1;
        opened = 1;
    }
    if (socket_handle == INVALID_SOCKET)
        return -1;
    if (sending) {
        memcpy(packet, magic, 4);
        put_word(packet + 4, epoch);
        put_word(packet + 8, ++send_sequence);
        put_word(packet + 12, now);
        if (setup) {
            write_setup(packet + HEADER_SIZE, setup);
        } else if (type) {
            length = write_frame(packet + HEADER_SIZE, frame);
            if (!length)
                return -1;
        } else {
            put_word(packet + HEADER_SIZE, (uint32_t)(controls->sample.steering + 255));
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            packet[16] = (unsigned char)(controls->aim_x + 127);
            packet[17] = (unsigned char)(controls->aim_y + 127);
#endif
            packet[20] = (unsigned char)controls->sample.throttle;
            packet[21] = (unsigned char)controls->sample.brake;
            packet[22] = (unsigned char)controls->sample.buttons;
            packet[23] = (unsigned char)controls->match_exit_ack;
            put_word(packet + 24, controls->result_ack);
            put_word(packet + 28, controls->round);
        }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (!type)
            packet[length - 1] = local_slot;
#endif
        if (send(socket_handle, (const char *)packet, length, 0) != length)
            return 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (type && !setup) {
            put_word(packet + 16, frame->round);
            put_word(packet + 20, frame->tick);
            put_word(packet + 24, frame->course);
            send_weapon_pages(socket_handle, packet, frame);
            send_world_pages(socket_handle, packet, frame);
            if (frame->airstrike_enabled)
                send_airstrike_page(socket_handle, packet, frame);
        }
#endif
        if (type && !setup && !frame->omit_oil && (frame->oil_active[0] || frame->oil_active[1]))
            send_effect_banks(socket_handle, packet, frame, EFFECT_OIL);
        if (type && !setup && !frame->omit_mortar && frame->mortar_active)
            send_effect_banks(socket_handle, packet, frame, EFFECT_MORTAR);
        if (type && !setup && !frame->omit_rocket && frame->rocket_active)
            send_effect_banks(socket_handle, packet, frame, EFFECT_ROCKET);
        if (type && !setup && !frame->omit_impact && frame->impact_count)
            send_impacts(socket_handle, packet, frame);
        if (type && !setup && !frame->omit_props && (frame->props[0] || frame->props[1]))
            send_effect_banks(socket_handle, packet, frame, EFFECT_PROP);
        return 1;
    }

    for (i = 0; i < MAX_PENDING; ++i) {
        uint32_t source, sequence, steering;
        unsigned int peer_index = 0;
        MflNetplayInput *input = controls;
        int size = recv(socket_handle, (char *)packet, sizeof packet, 0);
        if (size == SOCKET_ERROR) {
            int error = WSAGetLastError();
            if (error == WSAEMSGSIZE || error == WSAECONNRESET)
                continue;
            break;
        }
        if (type && !setup && size >= EFFECT_HEADER) {
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            if (!memcmp(packet, "MFAS", 4)) {
                receive_airstrike_page(packet, size, peer_epoch[0]);
                continue;
            }
            if (!memcmp(packet, "MFWJ", 4)) {
                receive_world_page(packet, size, peer_epoch[0]);
                continue;
            }
            if (!memcmp(packet, "MFWV", 4)) {
                receive_weapon_page(packet, size, peer_epoch[0]);
                continue;
            }
#endif
            if (!memcmp(packet, effect_magic[EFFECT_OIL], 4)) {
                receive_effect_bank(effect_banks[EFFECT_OIL], packet, size, peer_epoch[0], EFFECT_OIL);
                continue;
            }
            if (!memcmp(packet, effect_magic[EFFECT_MORTAR], 4)) {
                receive_effect_bank(effect_banks[EFFECT_MORTAR], packet, size, peer_epoch[0], EFFECT_MORTAR);
                continue;
            }
            if (!memcmp(packet, effect_magic[EFFECT_ROCKET], 4)) {
                receive_effect_bank(effect_banks[EFFECT_ROCKET], packet, size, peer_epoch[0], EFFECT_ROCKET);
                continue;
            }
            if (!memcmp(packet, effect_magic[EFFECT_PROP], 4)) {
                receive_effect_bank(effect_banks[EFFECT_PROP], packet, size, peer_epoch[0], EFFECT_PROP);
                continue;
            }
            if (!memcmp(packet, impact_magic, 4)) {
                receive_impacts(&impact_page, packet, size, peer_epoch[0]);
                continue;
            }
        }
        if ((type && !setup ? size < FRAME_BASE : size != length) || memcmp(packet, magic, 4) != 0)
            continue;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (!type) {
            unsigned int seat = packet[size - 1];
            if (seat < 2 || seat > MFL_NETPLAY_CARS)
                continue;
            peer_index = seat - 1;
            if (input)
                input += peer_index;
        }
#endif
        source = get_word(packet + 4);
        sequence = get_word(packet + 8);
        if (!source || GetTickCount() - get_word(packet + 12) >= MAX_AGE_MS ||
            (peer_epoch[peer_index] && (source != peer_epoch[peer_index] || sequence == recv_sequence[peer_index] ||
                            sequence - recv_sequence[peer_index] >= UINT32_C(0x80000000))))
            continue;
        if (setup) {
            if (!read_setup(packet + HEADER_SIZE, setup + peer_index))
                continue;
        } else if (type) {
            if (!read_frame(packet + HEADER_SIZE, size - HEADER_SIZE, frame))
                continue;
        } else {
            steering = get_word(packet + HEADER_SIZE);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            steering &= 65535u;
            if (packet[16] > 254 || packet[17] > 254)
                continue;
#endif
            if (steering > 510 || (packet[22] & ~INPUT_BUTTONS) || packet[23] > 1 ||
                (packet[23] && (!get_word(packet + 24) || !get_word(packet + 28))))
                continue;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            input->aim_x = (int)packet[16] - 127;
            input->aim_y = (int)packet[17] - 127;
#endif
            input->sample.steering = (int)steering - 255;
            input->sample.throttle = packet[20];
            input->sample.brake = packet[21];
            input->sample.buttons = packet[22];
            input->match_exit_ack = packet[23];
            input->result_ack = get_word(packet + 24);
            input->round = get_word(packet + 28);
        }
        peer_epoch[peer_index] = source;
        recv_sequence[peer_index] = sequence;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        accepted |= 1u << peer_index;
#else
        accepted = 1;
#endif
    }
    if (accepted && type && !setup) {
        merge_effect_banks(frame, effect_banks[EFFECT_OIL], recv_sequence[0], EFFECT_OIL);
        merge_effect_banks(frame, effect_banks[EFFECT_MORTAR], recv_sequence[0], EFFECT_MORTAR);
        merge_effect_banks(frame, effect_banks[EFFECT_ROCKET], recv_sequence[0], EFFECT_ROCKET);
        merge_effect_banks(frame, effect_banks[EFFECT_PROP], recv_sequence[0], EFFECT_PROP);
        merge_impacts(frame, &impact_page, recv_sequence[0]);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        merge_scene_pages(frame, recv_sequence[0]);
#endif
    }
    return accepted;
}
