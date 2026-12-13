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
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
extern int g_mfl_netplay_setup_stage;
extern int g_app_state;
extern int __cdecl message_show_now(int text, int kind, int buttons, int yes, int no, int reserved);
extern int controller_present_004a70c0(int controller);
extern void race_setup_set_slot_type(int slot, int type);
static int room_start, room_navigating;
static int room_controller = -1;
static int room_remote = -1;

static int room_find_controller(void)
{
    int i;
    for (i = 0; i < 4; ++i) {
        if (controller_present_004a70c0(i)) {
            room_controller = i;
            room_remote = (i + 1) % 4;
            return 1;
        }
    }
    return 0;
}

int mfl_room_start_existing(void)
{
    if (!room_find_controller())
        return 0;
    room_start = 1;
    return 1;
}

void mfl_room_stop_existing(void)
{
    room_start = room_navigating = 0;
    room_controller = room_remote = -1;
}

int mfl_room_setup_active(void)
{
    return room_start && !g_mfl_netplay_setup_stage;
}

int mfl_room_menu_controller(int index)
{
    return mfl_room_setup_active() && index == room_remote;
}

int mfl_room_primary_controller(void)
{
    return room_start ? room_controller : -1;
}
#endif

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
    unsigned int controller, colour_controller = 0, second_controller = 1;
    unsigned int now;
    struct MenuRecord *menu;
    int use_multiplayer, setup_menu;

    if (enabled == 0) {
        void *kernel32 = GetModuleHandleA("kernel32.dll");
        get_env_fn get_env = (get_env_fn)GetProcAddress(kernel32, "GetEnvironmentVariableA");
        char flag[2] = {0};
        enabled = get_env && get_env("MFL_QUICK_BATTLE_SMOKE", flag, sizeof flag) == 1 &&
            flag[0] == '1' ? 1 : -1;
#if MFL_FIX_DEVELOPER_NETPLAY
        if (get_env && get_env("MFL_NETPLAY_MENU_SMOKE", flag, sizeof flag) == 1 &&
            (flag[0] == 'J' || flag[0] == 'L' || flag[0] == 'H' || flag[0] == 'P' || flag[0] == 'I')) {
            enabled = 1;
            online = flag[0];
        }
#endif
        if (enabled > 0)
            multiplayer = get_env("MFL_MULTIPLAYER_SMOKE", flag, sizeof flag) == 1 &&
                          flag[0] == '1';
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (get_env && get_env("MFL_NETPLAY_ROOM_START", flag, sizeof flag) == 1 && flag[0] == '1' &&
            get_env("MFL_NETPLAY_ROLE", flag, sizeof flag) == 1 && (flag[0] == 'H' || flag[0] == 'C')) {
            room_start = room_navigating = 1;
            enabled = multiplayer = 1;
        }
#endif
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (room_start && g_race_phase >= RACE_PHASE_COUNTDOWN)
        room_navigating = 0;
    if ((room_start ? !room_navigating : enabled < 0 || g_mfl_smoke_stage == SMOKE_STANDINGS) &&
        !(online == 'I' && room_start && g_race_phase == RACE_PHASE_RACING))
        return;
#else
    if (enabled < 0 || g_mfl_smoke_stage == SMOKE_STANDINGS)
        return;
#endif

    controller = (unsigned int)g_player_slots[0].controller;
    if (controller >= 4)
        controller = 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (room_start) {
        if (room_controller < 0 && !room_find_controller())
            return;
        controller = colour_controller = (unsigned int)room_controller;
        second_controller = (unsigned int)room_remote;
    }
#endif
    use_multiplayer = multiplayer;
    setup_menu = g_race_phase == 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    use_multiplayer |= room_start;
    setup_menu |= room_start;
#endif
    input = &g_player_inputs[controller];
    previous = &g_player_inputs_previous[controller];

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (online == 'I' && room_start && g_race_phase == RACE_PHASE_RACING) {
        int action = (int)GetPropW(g_app_770f68, room_action_property);
        if (action == 8) {
            RemovePropW(g_app_770f68, room_action_property);
            previous->pause = 0;
            input->pause = 255;
        } else if (action == 9 && g_app_state == APP_STATE_FRONTEND && !g_message_state) {
            RemovePropW(g_app_770f68, room_action_property);
            message_show_now(0x34, 0xff1f0000, 2, 0x2f, 0x30, 0);
        } else if (action == 10 && g_message_state == 2) {
            RemovePropW(g_app_770f68, room_action_property);
            previous->menu_select = 0;
            input->menu_select = 255;
        }
        return;
    }
#endif

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (!room_start)
#endif
    if (g_race_phase == RACE_PHASE_RACING) {
        g_mfl_smoke_stage = SMOKE_RACING;
        input->accelerate = 255;
        return;
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (!room_start)
#endif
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
         ((g_race_phase == 0 && g_menu_current >= 1 && g_menu_current < (use_multiplayer ? 12 : 8)) ||
          g_race_phase == RACE_PHASE_SETUP))) {
        menu = &g_menu_records[g_menu_current];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (room_start && menu->page_id == MENU_PAGE_CHALLENGE_SELECT_A) {
            /* Standard Play checks its two preliminary slots before the room roster
               replaces them. The second record represents a network driver. */
            g_player_slots[0].controller = room_controller;
            g_player_slots[1].controller = room_remote;
            race_setup_set_slot_type(0, 1);
            race_setup_set_slot_type(1, 1);
        }
#endif
#if MFL_FIX_DEVELOPER_NETPLAY
        if (online && g_message_state == 0 && g_menu_fade_alpha == 0
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
            && !room_start
#endif
        ) {
            int target = -1;
            int action = (int)GetPropW(g_app_770f68, room_action_property);
            switch (menu->page_id) {
            case SMOKE_PRESS_START_PAGE: target = 0; break;
            case MENU_PAGE_MAIN: if (online != 'I') target = 1; break;
            case MFL_PAGE_MULTIPLAYER_HUB: if (online != 'I') target = 0; break;
            case MENU_PAGE_MULTIPLAYER:
                if (online == 'I' && action == MFL_ONLINE_LEAVE_ROW + 3) {
                    RemovePropW(g_app_770f68, room_action_property);
                    previous->menu_back = 0;
                    input->menu_back = 255;
                }
                break;
            case MFL_PAGE_ONLINE:
                if (online != 'I' && (!online_paused || action == MFL_ONLINE_LEAVE_ROW + 2))
                    target = online == 'H' ? 2 : online == 'J' ? 0 : 1;
                break;
            case MFL_PAGE_ONLINE_SETUP:
                if (online != 'I' && !g_mfl_online_editing) {
                    if (online != 'H' && !mfl_online_has_join_target())
                        target = 1;
                    else if (online == 'P' && !mfl_online_has_password())
                        target = 2;
                    else
                        target = menu->entry_count - 1;
                }
                break;
            case MFL_PAGE_ONLINE_ROOM:
                if (action > 0 && action <= MFL_ONLINE_LEAVE_ROW + 1) {
                    target = action - 1;
                } else if (online != 'I' && g_mfl_online_seat >= 2) {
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
#if MFL_FIX_DEVELOPER_NETPLAY
        if (g_message_state == 0 && setup_menu && use_multiplayer &&
            menu->page_id == MFL_PAGE_MULTIPLAYER_HUB && menu->selected == 0) {
            previous->direction_flags[3] = 0;
            input->direction_flags[3] = 255;
            input->down = 255;
        } else
#endif
        if (g_message_state == 0 && setup_menu && use_multiplayer &&
            menu->page_id == MENU_PAGE_TEAM_COLOUR_SELECT &&
            (player_color_id[colour_controller].color_id < 1 || player_color_id[second_controller].color_id < 2)) {
            unsigned int pick = player_color_id[colour_controller].color_id < 1 ? colour_controller : second_controller;
            g_player_inputs_previous[pick].direction_flags[1] = 0;
            g_player_inputs[pick].direction_flags[1] = 255;
            g_player_inputs[pick].right = 255;
        } else if (g_message_state == 0 && setup_menu &&
                   (use_multiplayer ? (menu->page_id == MENU_PAGE_MAIN && menu->selected < 1) :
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
