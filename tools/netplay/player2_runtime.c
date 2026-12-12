#include "mfl_tier2.h"
#include "player2_backend.h"

extern int g_app_state, g_race_phase;
extern struct GameState g_game_state;
extern struct PlayerSlot g_player_slots[4];
extern struct PlayerInput g_player_inputs[12];
extern int race_setup_get_slot_type(int slot);
extern void *mfl_load_backend_dll(const char *name);
extern __declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
extern __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);

int g_mfl_player2_status;

void mfl_player2_runtime(void)
{
    typedef unsigned long (__stdcall *get_env_fn)(const char *, char *, unsigned long);
    static MflPlayer2Tick tick;
    static unsigned short port;
    static int initialized;
    unsigned int humans = 0;
    int slot;

    if (!initialized) {
        get_env_fn get_env = (get_env_fn)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                       "GetEnvironmentVariableA");
        unsigned long length, n, value = 0;
        char text[6];
        void *dll;
        initialized = 1;
        length = get_env ? get_env("MFL_PLAYER2_UDP_PORT", text, sizeof text) : 0;
        if (length == 0 || length >= sizeof text)
            return;
        for (n = 0; n < length; ++n) {
            if (text[n] < '0' || text[n] > '9')
                return;
            value = value * 10 + (unsigned long)(text[n] - '0');
        }
        if (value == 0 || value > 65535)
            return;
        port = (unsigned short)value;
        dll = mfl_load_backend_dll("mfl_player2.dll");
        if (dll)
            tick = (MflPlayer2Tick)GetProcAddress(dll, MFL_PLAYER2_ENTRY);
        if (!tick)
            g_mfl_player2_status = -2;
    }
    if (!tick)
        return;

    if ((g_app_state == APP_STATE_RACE || g_app_state == APP_STATE_RACE_START) &&
        (g_race_phase == RACE_PHASE_COUNTDOWN || g_race_phase == RACE_PHASE_RACING)) {
        for (slot = 0; slot < 4; ++slot)
            if (race_setup_get_slot_type(slot) == 1)
                humans |= 1u << slot;
    }
    g_mfl_player2_status = tick(port, g_player_slots, humans, g_app_state, g_race_phase,
                               g_player_inputs, g_game_state.mirror_mode);
}
