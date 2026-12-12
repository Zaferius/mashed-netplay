/* Developer-only simulation probe. Captures words in memory without disk I/O mid-tick. */
#include "mfl_tier2.h"

extern int g_race_phase, g_tick_number, g_race_clock_a, g_phase_timer, g_collision_triangle_count;
extern unsigned int g_frame_ticks;
extern struct PlayerSlot g_player_slots[4];
extern struct PlayerInput g_player_inputs[12], g_player_inputs_previous[12];
extern struct Car player_car[16];
extern struct WeaponSlot player_weapon_slots[4];
extern void __cdecl RpRandomSeed(unsigned int seed);
extern __declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
extern __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);

enum { TRACE_CAPACITY = 900, TRACE_CARS = 2, RNG_WORDS = 31 };

struct RaceTraceCar {
    unsigned int active, vehicle, mode, contacts, turbo, armed;
    unsigned int position[3], forward[3], up[3], velocity[3], speed;
};

struct RaceTraceRow {
    unsigned int step, tick, dt, frame_ticks, phase_before, phase_after;
    unsigned int clock_before, clock_after, phase_timer_before, fpu;
    unsigned int rng_before, rng_after, triangles_before, triangles_after;
    unsigned int controllers[TRACE_CARS];
    unsigned int current_input[TRACE_CARS], previous_input[TRACE_CARS];
    unsigned int current_buttons[TRACE_CARS], previous_buttons[TRACE_CARS];
    struct RaceTraceCar before[TRACE_CARS], after[TRACE_CARS];
};

struct RaceTraceRow g_mfl_race_trace[TRACE_CAPACITY];
volatile unsigned int g_mfl_race_trace_count;
int g_mfl_race_trace_finished;
unsigned int g_mfl_race_trace_words = sizeof(struct RaceTraceRow) / 4;

struct TraceControls {
    int steering;
    unsigned char throttle, brake, fire;
};

static unsigned int bits(float value)
{
    union { float f; unsigned int word; } repr;
    repr.f = value;
    return repr.word;
}

static unsigned int rng_hash(void)
{
    /* The release imports RpRandom from mflrw.dll. Its table and cursors live
       in the DLL, independently of the shipped game's random plugin globals.
       The runner verifies the DLL hash before enabling this probe. */
    enum { RANDOM_RVA = 0x47330, REAR_RVA = 0x166b80, FRONT_RVA = 0x166b84,
           TABLE_RVA = 0x166ba0 };
    static const unsigned char *module;
    static int resolved;
    const unsigned int *words, *rear, *front;
    unsigned int hash = 2166136261u;
    int i;

    if (!resolved) {
        const unsigned char *candidate = GetModuleHandleA("mflrw.dll");
        if (candidate && GetProcAddress((void *)candidate, "RpRandom") == candidate + RANDOM_RVA)
            module = candidate;
        resolved = 1;
    }
    if (!module)
        return 0;
    words = (const unsigned int *)(module + TABLE_RVA);
    rear = *(const unsigned int *const *)(module + REAR_RVA);
    front = *(const unsigned int *const *)(module + FRONT_RVA);
    if ((UINT_PTR)rear - (UINT_PTR)words >= RNG_WORDS * sizeof *words ||
        (UINT_PTR)front - (UINT_PTR)words >= RNG_WORDS * sizeof *words)
        return 0;
    for (i = 0; i < RNG_WORDS; ++i)
        hash = (hash ^ words[i]) * 16777619u;
    hash = (hash ^ (unsigned int)(rear - words)) * 16777619u;
    return (hash ^ (unsigned int)(front - words)) * 16777619u;
}

static void record_cars(struct RaceTraceCar *out)
{
    int slot, i;
    for (slot = 0; slot < TRACE_CARS; ++slot) {
        const struct Car *car = &player_car[slot];
        const float *matrix = car->matrices + 16 * (car->matrix_current & 1);
        struct RaceTraceCar *state = &out[slot];

        state->active = car->active;
        state->vehicle = car->vehicle_id;
        state->mode = car->mode;
        state->contacts = 0;
        state->turbo = car->turbo_charge;
        state->armed = player_weapon_slots[slot].descriptor != 0;
        for (i = 0; i < 32; ++i)
            if (car->contact_valid[i])
                state->contacts |= 1u << i;
        for (i = 0; i < 3; ++i) {
            state->position[i] = bits(matrix[12 + i]);
            state->forward[i] = bits(car->forward[i]);
            state->up[i] = bits(car->up[i]);
            state->velocity[i] = bits(car->velocity[i]);
        }
        state->speed = bits(car->speed);
    }
}

static struct TraceControls trace_controls(int slot, int phase, unsigned int step)
{
    struct TraceControls input = {0, 0, 0, 0};
    if (phase == RACE_PHASE_COUNTDOWN) {
        input.throttle = slot == 0 ? 200 : 180;
    } else if (phase == RACE_PHASE_RACING) {
        input.throttle = slot == 0 ? 255 : 180;
        if (slot == 1) {
            if (step >= 8 && step < 28)
                input.steering = 96;
            else if (step >= 36 && step < 50)
                input.steering = -60;
            input.fire = step == 44 ? 255 : 0;
            input.brake = step >= 68 && step < 72 ? 96 : 0;
        }
    }
    return input;
}

static void set_controls(struct PlayerInput *record, struct TraceControls input)
{
    record->left = input.steering < 0 ? (unsigned char)-input.steering : 0;
    record->right = input.steering > 0 ? (unsigned char)input.steering : 0;
    record->up = record->down = 0;
    record->direction_flags[0] = record->left ? 255 : 0;
    record->direction_flags[1] = record->right ? 255 : 0;
    record->direction_flags[2] = record->direction_flags[3] = 0;
    record->accelerate = input.throttle;
    record->brake = input.brake;
    record->fire = record->fire_copy = input.fire;
    record->drop = record->insult = 0;
    record->analog_x = (float)input.steering / 255.0f;
    record->analog_y = 0.0f;
}

static unsigned int control_word(const struct PlayerInput *input)
{
    return input->left | ((unsigned int)input->right << 8) |
           ((unsigned int)input->accelerate << 16) | ((unsigned int)input->brake << 24);
}

static int trace_mode(void)
{
    typedef unsigned long (__stdcall *GetEnv)(const char *, char *, unsigned long);
    static int mode;

    if (mode == 0) {
        GetEnv get_env = (GetEnv)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                "GetEnvironmentVariableA");
        char flag[2] = {0};
        mode = -1;
        if (get_env && get_env("MFL_RACE_TRACE", flag, sizeof flag) == 1 &&
            (flag[0] == '1' || flag[0] == '2'))
            mode = flag[0] - '0';
    }
    return mode;
}

int mfl_race_trace_enabled(void)
{
    return trace_mode() > 0;
}

int mfl_race_trace_before(int dt)
{
    static int last_phase;
    static unsigned int racing_step;
    static struct TraceControls last_input[TRACE_CARS];
    struct RaceTraceRow *row;
    unsigned short fpu;
    int slot;
    int mode = trace_mode();

    if (mode < 0 || g_mfl_race_trace_finished ||
        (g_race_phase != RACE_PHASE_COUNTDOWN && g_race_phase != RACE_PHASE_RACING))
        return 0;
    if (g_mfl_race_trace_count == TRACE_CAPACITY) {
        g_mfl_race_trace_finished = -1;
        return 0;
    }
    if ((unsigned int)g_player_slots[0].controller >= 4 ||
        (unsigned int)g_player_slots[1].controller >= 4 ||
        g_player_slots[0].controller == g_player_slots[1].controller) {
        g_mfl_race_trace_finished = -2;
        return 0;
    }
    if (mode == 2 && g_mfl_race_trace_count == 0)
        RpRandomSeed(1);
    if (g_race_phase == RACE_PHASE_RACING)
        racing_step = last_phase == RACE_PHASE_RACING ? racing_step + 1 : 0;
    last_phase = g_race_phase;

    row = &g_mfl_race_trace[g_mfl_race_trace_count];
    row->step = g_mfl_race_trace_count;
    row->tick = g_tick_number;
    row->dt = dt;
    row->frame_ticks = g_frame_ticks;
    row->phase_before = g_race_phase;
    row->clock_before = g_race_clock_a;
    row->phase_timer_before = g_phase_timer;
    __asm fnstcw word ptr [fpu]
    row->fpu = fpu;
    row->rng_before = rng_hash();
    row->triangles_before = g_collision_triangle_count;
    for (slot = 0; slot < TRACE_CARS; ++slot) {
        int controller = g_player_slots[slot].controller;
        struct PlayerInput *now = &g_player_inputs[controller];
        struct PlayerInput *previous = &g_player_inputs_previous[controller];
        struct TraceControls next = trace_controls(slot, g_race_phase, racing_step);

        set_controls(previous, last_input[slot]);
        set_controls(now, next);
        last_input[slot] = next;
        row->controllers[slot] = controller;
        row->current_input[slot] = control_word(now);
        row->previous_input[slot] = control_word(previous);
        row->current_buttons[slot] = now->fire;
        row->previous_buttons[slot] = previous->fire;
    }
    record_cars(row->before);
    return 1;
}

void mfl_race_trace_after(void)
{
    struct RaceTraceRow *row = &g_mfl_race_trace[g_mfl_race_trace_count];
    row->phase_after = g_race_phase;
    row->clock_after = g_race_clock_a;
    row->rng_after = rng_hash();
    row->triangles_after = g_collision_triangle_count;
    record_cars(row->after);
    ++g_mfl_race_trace_count;
    if (row->phase_before == RACE_PHASE_RACING && row->phase_after != RACE_PHASE_RACING)
        g_mfl_race_trace_finished = 1;
}
