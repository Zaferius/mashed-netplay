/* Developer smoke test. The native input poll still runs before this hook. */
#include "mfl_tier2.h"
#include "mfl_fix.h"
#include "mfl_online_menu.h"

extern int g_menu_current;
extern int g_menu_fade_alpha;
extern int g_message_state;
extern int g_race_phase;
extern struct MenuRecord g_menu_records[14];
extern struct PlayerSlot g_player_slots[4];
extern struct PlayerInput g_player_inputs[12];
extern struct PlayerInput g_player_inputs_previous[12];
extern unsigned int timer_ticks(void);

/* Same per-controller colour records as menu_controller_input_update. */
struct SmokeColorSlot { int color_id; float x; float y; };
extern struct SmokeColorSlot player_color_id[12];

extern __declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
extern __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);
#if MFL_FIX_DEVELOPER_NETPLAY
extern void *g_app_770f68;
extern __declspec(dllimport) void *__stdcall GetPropW(void *, const wchar_t *);
extern __declspec(dllimport) void *__stdcall RemovePropW(void *, const wchar_t *);
static const wchar_t room_action_property[] = L"MFL.Netplay.TestRoomAction";
#endif

int g_mfl_smoke_stage;
int g_mfl_smoke_actions;

enum {
    SMOKE_MENU = 1,
    SMOKE_RACING,
    SMOKE_STANDINGS,
    SMOKE_PRESS_START_PAGE = 0x16,
    INPUT_INTERVAL_TICKS = 1800
};

void mfl_quick_battle_smoke(void)
{
    typedef unsigned long (__stdcall *get_env_fn)(const char *, char *, unsigned long);
    static int enabled;
#if MFL_FIX_DEVELOPER_NETPLAY
    static int online, online_stage, online_paused;
#endif
    static int multiplayer;
    static unsigned int last_action;
    struct PlayerInput *input;
    struct PlayerInput *previous;
    unsigned int controller;
    unsigned int now;
    struct MenuRecord *menu;

    if (enabled == 0) {
        void *kernel32 = GetModuleHandleA("kernel32.dll");
        get_env_fn get_env = (get_env_fn)GetProcAddress(kernel32, "GetEnvironmentVariableA");
        char flag[2] = {0};
        enabled = get_env && get_env("MFL_QUICK_BATTLE_SMOKE", flag, sizeof flag) == 1 &&
            flag[0] == '1' ? 1 : -1;
#if MFL_FIX_DEVELOPER_NETPLAY
        if (get_env && get_env("MFL_NETPLAY_MENU_SMOKE", flag, sizeof flag) == 1 &&
            (flag[0] == 'J' || flag[0] == 'L' || flag[0] == 'H' || flag[0] == 'P')) {
            enabled = 1;
            online = flag[0];
        }
#endif
        if (enabled > 0)
            multiplayer = get_env("MFL_MULTIPLAYER_SMOKE", flag, sizeof flag) == 1 &&
                          flag[0] == '1';
    }
    if (enabled < 0 || g_mfl_smoke_stage == SMOKE_STANDINGS)
        return;

    controller = (unsigned int)g_player_slots[0].controller;
    if (controller >= 4)
        controller = 0;
    input = &g_player_inputs[controller];
    previous = &g_player_inputs_previous[controller];

    if (g_race_phase == RACE_PHASE_RACING) {
        g_mfl_smoke_stage = SMOKE_RACING;
        input->accelerate = 255;
        return;
    }
    if (g_mfl_smoke_stage == SMOKE_RACING) {
        if (g_race_phase == RACE_PHASE_STANDINGS ||
            g_race_phase == RACE_PHASE_ROUND_END ||
            g_race_phase == RACE_PHASE_WINNER_VIEW)
            g_mfl_smoke_stage = SMOKE_STANDINGS;
        return;
    }

    g_mfl_smoke_stage = SMOKE_MENU;
    now = timer_ticks();
    if (now - last_action < INPUT_INTERVAL_TICKS)
        return;
    if (g_message_state == 2 ||
        (g_message_state == 0 && g_menu_fade_alpha == 0 &&
         ((g_race_phase == 0 && g_menu_current >= 1 && g_menu_current < (multiplayer ? 12 : 8)) ||
          g_race_phase == RACE_PHASE_SETUP))) {
        menu = &g_menu_records[g_menu_current];
#if MFL_FIX_DEVELOPER_NETPLAY
        if (online && g_message_state == 0 && g_menu_fade_alpha == 0) {
            int target = -1;
            int action = (int)GetPropW(g_app_770f68, room_action_property);
            switch (menu->page_id) {
            case SMOKE_PRESS_START_PAGE: target = 0; break;
            case MENU_PAGE_MAIN: target = 2; break;
            case MFL_PAGE_ONLINE:
                if (!online_paused || action == MFL_ONLINE_LEAVE_ROW + 2)
                    target = online == 'H' ? 2 : online == 'J' ? 0 : 1;
                break;
            case MFL_PAGE_ONLINE_SETUP:
                if (!g_mfl_online_editing) {
                    if (online != 'H' && !mfl_online_has_invitation())
                        target = 1;
                    else if (online == 'P' && !mfl_online_has_password())
                        target = 2;
                    else
                        target = 5;
                }
                break;
            case MFL_PAGE_ONLINE_ROOM:
                if (action > 0 && action <= MFL_ONLINE_LEAVE_ROW + 1) {
                    target = action - 1;
                } else if (g_mfl_online_seat >= 2) {
                    if (online_stage < 2)
                        target = online_stage == 0 ? MFL_ONLINE_VEHICLE_ROW : MFL_ONLINE_READY_ROW;
                    else if (online_stage == 2 && online == 'P' && mfl_online_match_ready())
                        target = MFL_ONLINE_PLAY_ROW;
                }
                break;
            }
            if (target >= 0 && menu->selected < target) {
                previous->direction_flags[3] = 0;
                input->direction_flags[3] = 255;
                input->down = 255;
            } else if (target >= 0 && menu->selected > target) {
                previous->direction_flags[2] = 0;
                input->direction_flags[2] = 255;
                input->up = 255;
            } else if (target >= 0) {
                previous->menu_select = 0;
                input->menu_select = 255;
                if (menu->page_id == MFL_PAGE_ONLINE_ROOM) {
                    if (action > 0 && action <= MFL_ONLINE_LEAVE_ROW + 1) {
                        RemovePropW(g_app_770f68, room_action_property);
                        online_paused = target == MFL_ONLINE_LEAVE_ROW;
                    } else {
                        ++online_stage;
                    }
                } else if (menu->page_id == MFL_PAGE_ONLINE && action == MFL_ONLINE_LEAVE_ROW + 2) {
                    online_paused = 0;
                    RemovePropW(g_app_770f68, room_action_property);
                }
            }
        } else
#endif
        if (g_message_state == 0 && g_race_phase == 0 && multiplayer &&
            menu->page_id == MENU_PAGE_TEAM_COLOUR_SELECT &&
            (player_color_id[0].color_id < 1 || player_color_id[1].color_id < 2)) {
            unsigned int pick = player_color_id[0].color_id < 1 ? 0 : 1;
            g_player_inputs_previous[pick].direction_flags[1] = 0;
            g_player_inputs[pick].direction_flags[1] = 255;
            g_player_inputs[pick].right = 255;
        } else if (g_message_state == 0 && g_race_phase == 0 &&
                   (multiplayer ? (menu->page_id == MENU_PAGE_MAIN && menu->selected < 1) :
                    (g_menu_current == 3 && menu->selected < 2))) {
            previous->direction_flags[3] = 0;
            input->direction_flags[3] = 255;
            input->down = 255;
        } else {
            previous->menu_select = 0;
            input->menu_select = 255;
        }
        last_action = now;
        ++g_mfl_smoke_actions;
    }
}
