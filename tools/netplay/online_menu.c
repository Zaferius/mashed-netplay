/* Native private-room pages. MashedServer runs without a console window.
 * All credentials pass over inherited, local pipes. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "mfl_fix.h"
#include "mfl_consts.h"
#include "mfl_online_menu.h"

enum {
    FRAME = 0xff000000u, ROW = 0xff040000u, PAGE = 0xff050000u,
    ITEM_END = 0xff060000u, MENU_END = 0xff070000u, PROMPTS = 0xff080000u,
    INPUT_BEGIN = 0xff090000u, INPUT_END = 0xff0a0000u,
    INPUT_UP = 0xff0b0000u, INPUT_DOWN = 0xff0c0000u,
    INPUT_SELECT = 0xff100000u, INPUT_BACK = 0xff110000u, ACTION = 0xff140000u
};
enum Text {
    TITLE = MFL_TEXT_ONLINE, JOIN, LOCAL, HOST, CURRENT, SETUP, NAME, ROOM_NAME, PASSWORD,
    START, ROOM, OPTIONS, TRACK, ITEMS, LENGTH, MARKERS, HOST_CAR, ADDRESS,
    MULTIPLAYER_TITLE, LOCAL_MULTIPLAYER, COLOURS, VEHICLE_MODEL,
    LAST_TEXT = VEHICLE_MODEL
};
enum Action {
    JOIN_ROOM = MFL_ONLINE_ACTION_FIRST, JOIN_LOCAL, HOST_ROOM, VIEW_ROOM,
    EDIT_NAME, EDIT_ROOM_NAME, EDIT_PASSWORD, CONNECT,
    OPEN_OPTIONS, TOGGLE_READY, SELECT_VEHICLE, PLAY_GAME, TOGGLE_CONNECTION,
    FINISH_MATCH, LEAVE_ROOM, CHANGE_TRACK, CHANGE_ITEMS, CHANGE_LENGTH, CHANGE_MARKERS, CHANGE_CAR,
    EDIT_ADDRESS, OPEN_ONLINE, OPEN_LOCAL, OPEN_COLOURS, CHANGE_MODEL,
    PICK_RED, PICK_BLUE, PICK_GREEN, PICK_GOLD, PICK_PINK, PICK_BLACK
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    , OPEN_LAN_1, OPEN_LAN_2, OPEN_LAN_3, OPEN_LAN_4, NEXT_LAN_ROOMS
#endif
};
enum Mode { GUEST, LOCAL_GUEST, OWNER };
enum Field { NO_FIELD, FIELD_NAME, FIELD_ROOM, FIELD_PASSWORD, FIELD_ADDRESS };
enum { EDIT_LIMIT = 128, LINE_LIMIT = 512, GAME_ROWS = 4 };

#define MENU_HEADER(title) FRAME, title, PROMPTS, 2, 0xff020000u, 0x50, 0xff030000u, 0x78
#define BUTTON(text, action) ROW, text, ACTION, action, ITEM_END
#define ROOM_BUTTON(action) BUTTON(MFL_TEXT_ONLINE_ROOM_BUTTON, action)
#define MENU_FOOTER INPUT_BEGIN, INPUT_UP, INPUT_DOWN, INPUT_SELECT, INPUT_BACK, INPUT_END, MENU_END

enum { MAIN_MULTIPLAYER_DESTINATION = 16, MAIN_ITEM_COUNT = 39 };
static unsigned int main_items[MAIN_ITEM_COUNT];
static const unsigned int multiplayer_items[] = {
    MENU_HEADER(MULTIPLAYER_TITLE), BUTTON(TITLE, OPEN_ONLINE),
    BUTTON(LOCAL_MULTIPLAYER, OPEN_LOCAL), MENU_FOOTER
};
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { LAN_ROWS = 4, LAN_CACHE = 16, LAN_ROW_TIMEOUT = 3000 };
static unsigned int lan_items[LAN_ROWS + 1][2][8 + (LAN_ROWS + 4) * 5 + 6];
#else
static const unsigned int online_items[] = {
    MENU_HEADER(TITLE), BUTTON(JOIN, JOIN_ROOM), BUTTON(LOCAL, JOIN_LOCAL), BUTTON(HOST, HOST_ROOM),
    MENU_FOOTER
};
#endif
static const unsigned int active_online_items[] = {
    MENU_HEADER(TITLE), BUTTON(CURRENT, VIEW_ROOM), MENU_FOOTER
};
static const unsigned int host_setup_items[] = {
    MENU_HEADER(SETUP), BUTTON(NAME, EDIT_NAME), BUTTON(ROOM_NAME, EDIT_ROOM_NAME),
    BUTTON(PASSWORD, EDIT_PASSWORD), BUTTON(START, CONNECT), MENU_FOOTER
};
static const unsigned int guest_setup_items[] = {
    MENU_HEADER(SETUP), BUTTON(NAME, EDIT_NAME), BUTTON(ADDRESS, EDIT_ADDRESS),
    BUTTON(PASSWORD, EDIT_PASSWORD), BUTTON(START, CONNECT), MENU_FOOTER
};
static const unsigned int known_room_setup_items[] = {
    MENU_HEADER(SETUP), BUTTON(NAME, EDIT_NAME), BUTTON(PASSWORD, EDIT_PASSWORD),
    BUTTON(START, CONNECT), MENU_FOOTER
};
enum { HOST_FINISH_ROW = 2, HOST_CLOSE_ROW, HOST_COLOUR_ROW };
static const unsigned int host_items[] = {
    MENU_HEADER(ROOM),
    ROOM_BUTTON(PLAY_GAME), ROOM_BUTTON(OPEN_OPTIONS), ROOM_BUTTON(FINISH_MATCH),
    ROOM_BUTTON(LEAVE_ROOM), ROOM_BUTTON(OPEN_COLOURS), MENU_FOOTER
};
static const unsigned int guest_items[] = {
    MENU_HEADER(ROOM),
    ROOM_BUTTON(PLAY_GAME), ROOM_BUTTON(TOGGLE_READY), ROOM_BUTTON(SELECT_VEHICLE),
    ROOM_BUTTON(TOGGLE_CONNECTION), ROOM_BUTTON(LEAVE_ROOM), ROOM_BUTTON(OPEN_COLOURS),
    ROOM_BUTTON(OPEN_OPTIONS), MENU_FOOTER
};
static const unsigned int settings_items[] = {
    MENU_HEADER(OPTIONS), BUTTON(TRACK, CHANGE_TRACK), BUTTON(ITEMS, CHANGE_ITEMS),
    BUTTON(LENGTH, CHANGE_LENGTH), BUTTON(MARKERS, CHANGE_MARKERS),
    BUTTON(HOST_CAR, CHANGE_CAR), BUTTON(VEHICLE_MODEL, CHANGE_MODEL), MENU_FOOTER
};
static const unsigned int colour_items[] = {
    MENU_HEADER(COLOURS), ROOM_BUTTON(PICK_RED), ROOM_BUTTON(PICK_BLUE), ROOM_BUTTON(PICK_GREEN),
    ROOM_BUTTON(PICK_GOLD), ROOM_BUTTON(PICK_PINK), ROOM_BUTTON(PICK_BLACK), MENU_FOOTER
};

enum { COLOUR_COUNT = 6, TRACK_COUNT = 45, MODEL_COUNT = 15 };

typedef struct {
    int course, powerups, length, markers, ability, model, available;
} RaceOptions;

typedef struct {
    int present, online, ready, vehicle;
    char name[33];
    int colour;
} Player;

extern void *g_app_770f68;
extern void draw_rect(float x, float y, float w, float h, unsigned int colour);
extern void text_draw_plain(const char *text, float x, float y, unsigned int colour, float scale, int flags);
extern void team_color_rgba(int team, unsigned char *rgba);
extern int team_color_names(int team);
extern const int *const *race_setup_struct_5(void);
extern int find_texture_dict_d(const char *name);
extern int powerup_icon_texture(int powerup);
extern void *g_powerup_icons_txd;
extern const int g_game_state_records_0_[];
extern const char *const PTR_s_Training1_00608228[];
extern const char *const PTR_g_data_6086d8_00608750[];
extern const int g_menu_draw_608790[];
extern void ui_rt2d_text_draw(int id, float x, float y, unsigned int colour, float scale, int flags);
extern int draw_sprite_uv(int texture, float x, float y, float w, float h, unsigned int colour,
    float u0, float u1, float v0, float v1, int a, int b);
static HANDLE server, input, output;
static enum Mode mode;
volatile int g_mfl_online_editing, g_mfl_online_seat, g_mfl_online_game;
static int connected, suspended, waiting_status, launch_after_arm;
static int closing, room_closed, room_drivers;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { ROOM_CAPACITY = 4, RACE_START_TIMEOUT = 30000 };
static unsigned int native_match, native_started;
static unsigned int native_race_state;
enum { ROOM_RACE_LIVE = 1, ROOM_RACE_PAUSED = 2 };
extern int mfl_netplay_countdown_ready(void);
static int native_pending, native_seen_racing, native_returning, native_cancel;
extern int mfl_native_room_socket(int slot, unsigned short bridge);
extern int mfl_native_room_configure(int slot, int drivers, unsigned short bridge, int model,
                                     const char *settings, const char *colours);
extern void mfl_native_room_reset(void);
extern int mfl_room_start_existing(void);
extern void mfl_room_stop_existing(void);
extern int g_race_phase, g_app_state, g_frontend_state;
extern int g_mfl_netplay_setup_stage;
extern void app_enter_frontend(int page);
extern void app_flag_76e7f8_set(void);
extern void race_restart(void);

#else
enum { ROOM_CAPACITY = 2 };
#endif
static unsigned int match_id, next_query, edit_end;
static int replace_text, edit_enter_held;
static unsigned int pointer_action;
static float pointer_width = 1.0f;
typedef struct {
    float x, y, right, bottom;
} MenuBounds;
static MenuBounds main_button, hub_buttons[2];
static int cursor_shows;
static int course_index, powerups = 1, race_length, host_vehicle = 1;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static int markers = 1;
#else
static int markers;
#endif
static int model_group, model_selected, option_direction = 1;
static RaceOptions shared_options, pending_options;
static char name[33] = "Driver", room[33] = "Private race", password[EDIT_LIMIT + 1];
static char address[16], room_id[23], selected_room_title[33];
static char edit_buffer[EDIT_LIMIT + 1], incoming[LINE_LIMIT], room_status[65];
static char current_room_name[33];
static Player seats[GAME_ROWS], pending_seats[GAME_ROWS];
static unsigned int incoming_size;

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
typedef struct {
    unsigned int seen, players, capacity, locked;
    char title[33], ip[16], id[23];
} LanRoom;

static LanRoom lan_cache[LAN_CACHE];
static int lan_count, lan_page, lan_reception_failed;
static unsigned int lan_started, lan_size;
static HANDLE browser, browser_input, browser_output;
static char lan_line[LINE_LIMIT];

static int lan_visible(void)
{
    int remaining = lan_count - lan_page * LAN_ROWS;
    return remaining < LAN_ROWS ? remaining : LAN_ROWS;
}

static const unsigned int *lan_menu(void)
{
    static const unsigned int header[] = { MENU_HEADER(TITLE) };
    static const unsigned int rows[][5] = {
        ROOM_BUTTON(OPEN_LAN_1), ROOM_BUTTON(OPEN_LAN_2),
        ROOM_BUTTON(OPEN_LAN_3), ROOM_BUTTON(OPEN_LAN_4),
    };
    static const unsigned int more[] = { ROOM_BUTTON(NEXT_LAN_ROOMS) };
    static const unsigned int actions[] = {
        BUTTON(HOST, HOST_ROOM), BUTTON(JOIN, JOIN_ROOM), BUTTON(LOCAL, JOIN_LOCAL), MENU_FOOTER
    };
    int count = lan_visible(), paged = lan_count > LAN_ROWS;
    unsigned int *items = lan_items[count][paged];
    unsigned int *next = items;
    if (!*items) {
        memcpy(next, header, sizeof header);
        next += _countof(header);
        memcpy(next, rows, sizeof rows[0] * count);
        next += _countof(rows[0]) * count;
        if (paged) {
            memcpy(next, more, sizeof more);
            next += _countof(more);
        }
        memcpy(next, actions, sizeof actions);
    }
    return items;
}
#endif

int mfl_online_has_join_target(void)
{
    return *address != 0;
}

int mfl_online_has_password(void)
{
    return password[0] != 0;
}

int mfl_online_match_ready(void)
{
    return match_id != 0;
}


static int sibling(const wchar_t *file, wchar_t *out, DWORD size)
{
    DWORD length = GetModuleFileNameW(0, out, size), i = 0;
    if (!length || length >= size)
        return 0;
    while (length && out[length - 1] != L'\\')
        --length;
    if (!length)
        return 0;
    while (file[i] && length + i + 1 < size) {
        out[length + i] = file[i];
        ++i;
    }
    if (file[i])
        return 0;
    out[length + i] = 0;
    length = GetFileAttributesW(out);
    return length != INVALID_FILE_ATTRIBUTES && !(length & FILE_ATTRIBUTE_DIRECTORY);
}

static void notify(const char *message)
{
    strncpy_s(room_status, sizeof room_status, message, _TRUNCATE);
}

static void close_handles(void)
{
    if (connected || closing)
        room_closed = 1;
    if (input) CloseHandle(input);
    if (output) CloseHandle(output);
    if (server) CloseHandle(server);
    input = output = server = 0;
    incoming_size = 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (!native_match)
        mfl_native_room_socket(-1, 0);
#endif
    closing = room_drivers = 0;
    connected = suspended = waiting_status = launch_after_arm = 0;
    g_mfl_online_seat = g_mfl_online_game = 0;
    match_id = 0;
    current_room_name[0] = 0;
    memset(seats, 0, sizeof seats);
    shared_options.available = pending_options.available = 0;
}

int mfl_online_take_room_closed(void)
{
    int closed = room_closed;
    room_closed = 0;
    return closed;
}

static int send_line(const char *command)
{
    DWORD bytes, amount = (DWORD)strlen(command);
    if (!input || amount > 4095 ||
        !WriteFile(input, command, amount, &bytes, 0) || bytes != amount ||
        !WriteFile(input, "\n", 1, &bytes, 0) || bytes != 1) {
        notify("Server connection closed");
        close_handles();
        return 0;
    }
    return 1;
}

static void configure_race(void)
{
    char command[64];
    if (!connected || mode != OWNER || match_id)
        return;
    sprintf_s(command, sizeof command, "configure %d %d %d %d %d %d",
        course_index, powerups, race_length, markers, host_vehicle, model_group);
    send_line(command);
}

static void reply(char *line)
{
    int slot, online, ready, vehicle, drivers, capacity, active, colour;
    RaceOptions options = {0};
    unsigned int id;
    char value[34];
    if (sscanf_s(line, "listening %d", &drivers) == 1 && drivers >= 2 && drivers <= 4) {
        connected = 1;
        room_drivers = drivers;
        g_mfl_online_seat = 1;
        SecureZeroMemory(password, sizeof password);
        strcpy_s(current_room_name, sizeof current_room_name, room);
        notify("Private room ready");
        configure_race();
    } else if (sscanf_s(line, "joined %d %d", &slot, &drivers) == 2) {
        if (slot >= 2 && slot <= 4 && drivers >= 2 && drivers <= 4) {
            connected = 1;
            room_drivers = drivers;
            g_mfl_online_seat = slot;
            SecureZeroMemory(password, sizeof password);
            notify("Joined private room");
        }
    } else if ((value[0] = 0, sscanf_s(line, "room %d %d %u %d %32[^\n]", &drivers, &capacity, &id,
                                      &active, value, (unsigned int)sizeof value)) >= 4) {
        if (drivers >= 2 && drivers <= 4 && capacity >= drivers && capacity <= 4) {
            room_drivers = drivers;
            match_id = id;
            if (value[0])
                strcpy_s(current_room_name, sizeof current_room_name, value);
            memset(pending_seats, 0, sizeof pending_seats);
            pending_options.available = 0;
            for (slot = 0; slot < GAME_ROWS; ++slot)
                pending_seats[slot].colour = slot;
        }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    } else if (sscanf_s(line, "race_state %u %d", &id, &active) == 2) {
        if (mode != OWNER && id == native_match && (unsigned int)active <= 3)
            native_race_state = (unsigned int)active;
#endif
    } else if (sscanf_s(line, "options %d %d %d %d %d %d", &options.course, &options.powerups,
                        &options.length, &options.markers, &options.ability, &options.model) == 6) {
        if ((unsigned int)options.course < TRACK_COUNT && (unsigned int)options.powerups < 3 &&
            (unsigned int)options.length < 3 && (unsigned int)options.markers < 2 &&
            (unsigned int)options.ability < 4 && (unsigned int)options.model < MODEL_COUNT) {
            options.available = 1;
            pending_options = options;
        }
    } else if (sscanf_s(line, "colour %d %d", &slot, &colour) == 2) {
        if (slot >= 1 && slot <= GAME_ROWS && colour >= 0 && colour < COLOUR_COUNT)
            pending_seats[slot - 1].colour = colour;
    } else if (sscanf_s(line, "player %d %d %d %d %32[^\n]", &slot, &online, &ready, &vehicle,
                        value, (unsigned int)sizeof value) == 5 && slot >= 1 && slot <= 4) {
        Player *player = &pending_seats[slot - 1];
        player->present = 1;
        player->online = online == 1;
        player->ready = ready == 1;
        player->vehicle = vehicle >= 0 && vehicle < 4 ? vehicle : 0;
        strcpy_s(player->name, sizeof player->name, value);
    } else if (!strcmp(line, "end_room")) {
        memcpy(seats, pending_seats, sizeof seats);
        shared_options = pending_options;
        waiting_status = 0;
    } else if (sscanf_s(line, "armed %u", &id) == 1 && id) {
        match_id = id;
        notify("Race ready");
        if (launch_after_arm)
            send_line("play");
        launch_after_arm = 0;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    } else if (!strncmp(line, "race_start ", 11)) {
        unsigned int bridge, model;
        char settings[20], colours[8];
        if (!native_match && sscanf_s(line + 11, "%u %d %d %u %u %19s %7s",
                &id, &slot, &drivers, &bridge, &model, settings, (unsigned int)sizeof settings,
                colours, (unsigned int)sizeof colours) == 7 && id && bridge <= 65535 && model < 15) {
            match_id = native_match = id;
            native_started = GetTickCount();
            native_pending = 1;
            native_seen_racing = native_cancel = 0;
            native_race_state = 0;
            notify("Loading race");
            if (!mfl_room_start_existing() ||
                !mfl_native_room_configure(slot, drivers, (unsigned short)bridge, model, settings, colours)) {
                native_match = 0;
                native_pending = 0;
                mfl_room_stop_existing();
                mfl_native_room_reset();
                send_line("race_done");
                notify("Could not start race. Check your controller");
            } else {
                g_mfl_online_game = (int)GetCurrentProcessId();
            }
        }
#endif
    } else if (sscanf_s(line, "game_started %d", &slot) == 1 && slot > 0) {
        g_mfl_online_game = slot;
        notify("Game running");
    } else if (!strcmp(line, "game_exited")) {
        g_mfl_online_game = 0;
        notify("Race window closed");
    } else if (!strcmp(line, "lobby_ready")) {
        match_id = 0;
        notify("Room ready for next race");
    } else if (!strcmp(line, "suspended")) {
        suspended = 1;
        waiting_status = 0;
        notify("Disconnected. Select Reconnect");
    } else if (!strcmp(line, "resumed")) {
        suspended = 0;
        notify("Reconnected");
    } else if (!strncmp(line, "error ", 6)) {
        launch_after_arm = waiting_status = 0;
        if (!strcmp(line + 6, "credentials")) notify("Room password rejected");
        else if (!strcmp(line + 6, "driver_not_ready")) notify("Waiting for drivers to ready up");
        else if (!strcmp(line + 6, "new_match_required")) notify("Wait for the host to start");
        else if (!strcmp(line + 6, "match_armed")) notify("Race settings are locked");
        else if (!strcmp(line + 6, "colour_taken")) notify("That colour is already taken");
        else if (!strcmp(line + 6, "colour_unavailable")) notify("Host needs the updated setup");
        else if (!strcmp(line + 6, "version")) notify("Room uses another game build");
        else if (!strcmp(line + 6, "capacity")) notify("Private room is full");
        else if (!strcmp(line + 6, "busy")) notify("Race in progress. Join after it ends");
        else if (!strcmp(line + 6, "need_two_drivers")) notify("At least two drivers must be connected");
        else if (!strcmp(line + 6, "room_not_found")) notify("No room found at this IP address");
        else if (!strcmp(line + 6, "room_changed")) notify("Room changed. Select it again");
        else if (!strcmp(line + 6, "room_port_in_use")) notify("Close the other hosted room and retry");
        else if (!strcmp(line + 6, "network_disabled")) notify("Use Join Room for a network address");
        else notify("Room request failed");
    } else if (!strcmp(line, "launch_failed")) {
        notify("Could not launch game");
    } else if (!strcmp(line, "stopped") || !strcmp(line, "left") || !strcmp(line, "server_closed")) {
        notify("Room closed");
        close_handles();
    }
}

int mfl_online_pump(void)
{
    char bytes[512];
    DWORD available, size, i;
    unsigned int now = GetTickCount(), budget = 8;
    while (output && budget-- && PeekNamedPipe(output, 0, 0, 0, &available, 0) && available &&
           ReadFile(output, bytes, available < sizeof bytes ? available : sizeof bytes, &size, 0)) {
        for (i = 0; i < size; ++i) {
            if (bytes[i] == '\n') {
                if (incoming_size < sizeof incoming) {
                    incoming[incoming_size] = 0;
                    reply(incoming);
                    SecureZeroMemory(incoming, incoming_size);
                }
                incoming_size = 0;
            } else if (bytes[i] != '\r' && incoming_size < sizeof incoming) {
                incoming[incoming_size++] = bytes[i];
            }
        }
    }
    if (server && WaitForSingleObject(server, 0) == WAIT_OBJECT_0)
        close_handles();
    if (connected && !suspended && !closing && (!waiting_status || now - next_query > 2500) &&
        now - next_query > (g_mfl_online_game ? 400u : 700u)) {
        next_query = now;
        waiting_status = send_line(mode == OWNER ? "status" : "players");
    }
    return g_mfl_online_editing != NO_FIELD || (edit_end && now - edit_end < 180);
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
int mfl_online_take_race_start(void)
{
    int pending = native_pending;
    native_pending = 0;
    if (pending)
        mfl_online_cancel_text();
    return pending;
}

int mfl_online_race_active(void)
{
    return native_match != 0;
}

int mfl_online_end_race(void)
{
    if (!native_match)
        return 0;
    native_cancel = 1;
    return 1;
}

unsigned int g_mfl_online_wait_notices, g_mfl_online_pause_notices;

void mfl_online_draw_race_notice(void)
{
    const char *message;
    if (!native_match)
        return;
    if (mode != OWNER && (native_race_state & ROOM_RACE_PAUSED)) {
        message = "The host paused the race.";
        ++g_mfl_online_pause_notices;
    } else if (!(native_race_state & ROOM_RACE_LIVE) && !native_seen_racing) {
        message = "Waiting for players...";
        ++g_mfl_online_wait_notices;
    } else {
        return;
    }
    draw_rect(160.0f, 222.0f, 320.0f, 38.0f, 0xe61b222c);
    text_draw_plain(message, 320.0f, 241.0f, 0xfff8f1e9, 0.65f, 2);
}

int mfl_online_cancel_race_start(void)
{
    if (!native_match || native_seen_racing)
        return 0;
    native_cancel = 1;
    return 1;
}

int mfl_online_returning(void)
{
    return native_returning;
}

void mfl_online_returned(void)
{
    native_returning = 0;
}

void mfl_online_native_frame(int page, int leave_results)
{
    int timed_out, exited, room_ended, host_lost;
    if (!native_match)
        return;
    mfl_online_pump();
    if (!native_pending && g_race_phase == RACE_PHASE_RACING)
        native_seen_racing = 1;
    if (mode == OWNER) {
        int paused = native_seen_racing && g_race_phase == RACE_PHASE_RACING && g_app_state != APP_STATE_RACE;
        if (!(native_race_state & ROOM_RACE_LIVE) && mfl_netplay_countdown_ready() &&
            send_line("race_live"))
            native_race_state |= ROOM_RACE_LIVE;
        if (paused != !!(native_race_state & ROOM_RACE_PAUSED) &&
            send_line(paused ? "race_pause" : "race_resume"))
            native_race_state ^= ROOM_RACE_PAUSED;
    }
    timed_out = !native_seen_racing &&
        (g_mfl_netplay_setup_stage < 0 || GetTickCount() - native_started >= RACE_START_TIMEOUT);
    host_lost = mode != OWNER && (!connected || suspended);
    room_ended = host_lost || !connected || (!match_id && !waiting_status);
    exited = !native_pending && page == MENU_PAGE_MAIN && g_frontend_state == 3;
    if (!timed_out && !exited && !room_ended && !leave_results && !native_cancel)
        return;

    native_match = 0;
    native_pending = 0;
    g_mfl_online_game = 0;
    mfl_room_stop_existing();
    mfl_native_room_reset();
    if (host_lost && connected) {
        send_line("leave");
        close_handles();
    } else if (connected) {
        send_line("race_done");
    } else {
        mfl_native_room_socket(-1, 0);
    }
    native_returning = connected;
    notify(host_lost ? "Connection to the host was lost" :
           room_ended && mode != OWNER ? "The host ended the race." :
           timed_out ? "Race start timed out. Ready up and try again" :
           native_cancel ? "Race cancelled" : "Returning to private room");
    native_cancel = 0;
    if (!exited) {
        if (g_app_state == APP_STATE_RACE || g_app_state == APP_STATE_RACE_START ||
            g_app_state == APP_STATE_RACE_MESSAGE || g_app_state == APP_STATE_FRONTEND ||
            g_app_state == APP_STATE_MENU)
            race_restart();
        g_frontend_state = 0;
        app_enter_frontend(MENU_PAGE_MAIN);
        app_flag_76e7f8_set();
    }
}
#endif

static int write_json_value(char **next, char *end, const char *value)
{
    if (*next >= end)
        return 0;
    *(*next)++ = '"';
    while (*value) {
        if (*next + 2 >= end)
            return 0;
        if (*value == '"' || *value == '\\')
            *(*next)++ = '\\';
        *(*next)++ = *value++;
    }
    *(*next)++ = '"';
    return 1;
}

static int settings_json(char *buffer, size_t length)
{
    const char *fields[] = {"name", "room", "password", "room_id", "ip"};
    const char *values[] = {name, room, password, room_id, address};
    char *next = buffer, *end = buffer + length - 3;
    unsigned int i, count = mode == OWNER ? 4 : 5;
    *next++ = '{';
    for (i = 0; i < count; ++i) {
        if (i)
            *next++ = ',';
        if (!write_json_value(&next, end, fields[i]) || next >= end)
            return 0;
        *next++ = ':';
        if (!write_json_value(&next, end, values[i]))
            return 0;
    }
    *next++ = '}';
    *next = 0;
    return 1;
}

static int bind_address_ok(const char *value)
{
    unsigned int pieces = 0;
    while (*value) {
        const char *first = value;
        unsigned int number = 0, digits = 0;
        while (*value >= '0' && *value <= '9' && digits < 3) {
            number = number * 10 + (unsigned int)(*value++ - '0');
            ++digits;
        }
        if (!digits || number > 255 || (digits > 1 && *first == '0'))
            return 0;
        ++pieces;
        if (!*value)
            return pieces == 4;
        if (*value++ != '.')
            return 0;
    }
    return 0;
}

static HANDLE launch_helper(const wchar_t *exe, wchar_t *command, HANDLE *write, HANDLE *read)
{
    SECURITY_ATTRIBUTES security = {sizeof security, 0, TRUE};
    STARTUPINFOW info = {0};
    PROCESS_INFORMATION child = {0};
    HANDLE in_read = 0, out_write = 0, errors = INVALID_HANDLE_VALUE;
    HANDLE process = 0;
    info.cb = sizeof info;
    errors = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, 0);
    if (errors != INVALID_HANDLE_VALUE &&
        CreatePipe(&in_read, write, &security, 8192) &&
        CreatePipe(read, &out_write, &security, 8192) &&
        SetHandleInformation(*write, HANDLE_FLAG_INHERIT, 0) &&
        SetHandleInformation(*read, HANDLE_FLAG_INHERIT, 0)) {
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdInput = in_read;
        info.hStdOutput = out_write;
        info.hStdError = errors;
        if (CreateProcessW(exe, command, 0, 0, TRUE, CREATE_NO_WINDOW, 0, 0, &info, &child)) {
            process = child.hProcess;
            CloseHandle(child.hThread);
        }
    }
    if (in_read) CloseHandle(in_read);
    if (out_write) CloseHandle(out_write);
    if (errors != INVALID_HANDLE_VALUE) CloseHandle(errors);
    if (!process) {
        if (*write) CloseHandle(*write);
        if (*read) CloseHandle(*read);
        *write = *read = 0;
    }
    return process;
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static void close_browser(void)
{
    if (browser_input) CloseHandle(browser_input);
    if (browser_output) CloseHandle(browser_output);
    if (browser) CloseHandle(browser);
    browser = browser_input = browser_output = 0;
    lan_size = lan_count = lan_page = 0;
    SecureZeroMemory(lan_cache, sizeof lan_cache);
}

static void receive_lan_room(const char *line, unsigned int now)
{
    LanRoom entry = {0};
    int slot;
    if (sscanf_s(line, "lan_room %u %u %u %15s %22s %32[^\r\n]", &entry.players, &entry.capacity,
                 &entry.locked, entry.ip, (unsigned int)sizeof entry.ip,
                 entry.id, (unsigned int)sizeof entry.id, entry.title, (unsigned int)sizeof entry.title) != 6 ||
        entry.capacity < 2 || entry.capacity > 4 || !entry.players || entry.players >= entry.capacity ||
        entry.locked > 1 || !bind_address_ok(entry.ip) || strlen(entry.id) != 22)
        return;
    for (slot = 0; slot < lan_count; ++slot)
        if (!strcmp(entry.id, lan_cache[slot].id))
            break;
    if (slot == LAN_CACHE)
        return;
    entry.seen = now;
    lan_cache[slot] = entry;
    if (slot == lan_count)
        ++lan_count;
}

void mfl_online_discovery_frame(int page, unsigned int pointer)
{
    char bytes[512];
    DWORD available, size, i;
    unsigned int now = GetTickCount(), budget = 8;
    int slot, kept = 0;
    if (page != MFL_PAGE_ONLINE || connected) {
        if (browser)
            close_browser();
        lan_started = lan_reception_failed = 0;
        return;
    }
    if (pointer)
        return;
    if (!browser && !lan_reception_failed) {
        wchar_t exe[MAX_PATH], command[MAX_PATH + 40];
        lan_started = now;
        if (sibling(L"MashedServer.exe", exe, _countof(exe))) {
            swprintf_s(command, _countof(command), L"\"%s\" browse --native-pipe", exe);
            browser = launch_helper(exe, command, &browser_input, &browser_output);
        }
        lan_reception_failed = !browser;
    }
    if (browser && WaitForSingleObject(browser, 0) == WAIT_OBJECT_0) {
        close_browser();
        lan_reception_failed = 1;
    }
    for (slot = 0; slot < lan_count; ++slot) {
        if (now - lan_cache[slot].seen < LAN_ROW_TIMEOUT) {
            if (kept != slot)
                lan_cache[kept] = lan_cache[slot];
            ++kept;
        }
    }
    lan_count = kept;
    while (browser_output && budget-- && PeekNamedPipe(browser_output, 0, 0, 0, &available, 0) &&
           available && ReadFile(browser_output, bytes, available < sizeof bytes ? available : sizeof bytes, &size, 0)) {
        for (i = 0; i < size; ++i) {
            if (bytes[i] == '\n') {
                if (lan_size < sizeof lan_line) {
                    lan_line[lan_size] = 0;
                    receive_lan_room(lan_line, now);
                }
                lan_size = 0;
            } else if (bytes[i] != '\r' && lan_size < sizeof lan_line) {
                lan_line[lan_size++] = bytes[i];
            }
        }
    }
    if (lan_page * LAN_ROWS >= lan_count)
        lan_page = 0;
}
#endif

static int start_room(void)
{
    wchar_t exe[MAX_PATH], command[2 * MAX_PATH + 160];
    char config[512];
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    const int game_wire = 25;
    int game_port;
#else
    wchar_t game[MAX_PATH];
    const int game_wire = 18;
    const wchar_t *roster = L"--drivers 2";
#endif
    if (server) {
        notify("A private room is already open");
        return 0;
    }
    room_closed = 0;
    if (mode != OWNER && !bind_address_ok(address)) {
        notify("Enter the host's IPv4 address");
        return 0;
    }
    if (!sibling(L"MashedServer.exe", exe, MAX_PATH) ||
#if !MFL_FIX_DEVELOPER_NETPLAY_GROUP
        !GetModuleFileNameW(0, game, MAX_PATH) ||
#endif
        !settings_json(config, sizeof config)) {
        notify("Check the game installation or room details");
        return 0;
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    game_port = mfl_native_room_socket(0, 0);
    if (!game_port) {
        notify("Could not open the local race connection");
        return 0;
    }
    if (mode == OWNER)
        swprintf_s(command, _countof(command), L"\"%s\" host --pipe --native-pipe --in-process --lobby --flexible --capacity %d --local-interfaces --host-port %d",
             exe, ROOM_CAPACITY, game_port);
    else
        swprintf_s(command, _countof(command), L"\"%s\" join --pipe --native-pipe --in-process --game-wire %d %s --client-port %d",
             exe, game_wire, mode == GUEST ? L"--network" : L"", game_port);
#else
    if (mode == OWNER) {
        swprintf_s(command, _countof(command), L"\"%s\" host --pipe --native-pipe --lobby %s --capacity %d --local-interfaces --game \"%s\"",
             exe, roster, ROOM_CAPACITY, game);
    } else {
        swprintf_s(command, _countof(command), L"\"%s\" join --pipe --native-pipe --game-wire %d %s --game \"%s\"",
             exe, game_wire, mode == GUEST ? L"--network" : L"", game);
    }
#endif
    server = launch_helper(exe, command, &input, &output);
    if (!server)
        close_handles();
    if (!server || !send_line(config)) {
        SecureZeroMemory(config, sizeof config);
        notify("Could not start MashedServer");
        return 0;
    }
    SecureZeroMemory(config, sizeof config);
    notify(mode == OWNER ? "Starting private room" : "Joining private room");
    return 1;
}

static void start_edit(enum Field field, const char *value)
{
    strcpy_s(edit_buffer, sizeof edit_buffer, value);
    replace_text = 1;
    edit_enter_held = GetAsyncKeyState(VK_RETURN) < 0;
    notify("");
    g_mfl_online_editing = field;
}

void mfl_online_cancel_text(void)
{
    g_mfl_online_editing = NO_FIELD;
    replace_text = 0;
    edit_end = GetTickCount();
    SecureZeroMemory(edit_buffer, sizeof edit_buffer);
}

void mfl_online_enter(int row, int repeat)
{
    if (repeat)
        return;
    if (g_mfl_online_editing) {
        if (!edit_enter_held)
            mfl_online_char(13);
    } else if (row >= 0) {
        pointer_action = (unsigned int)row + 1;
    }
}

void mfl_online_enter_released(void)
{
    edit_enter_held = 0;
}

void mfl_online_queue_direction(int down)
{
    if (!g_mfl_online_editing)
        pointer_action = down ? MFL_ONLINE_KEY_DOWN : MFL_ONLINE_KEY_UP;
}

int mfl_online_char(unsigned int character)
{
    unsigned int limit;
    size_t length = strlen(edit_buffer);
    char *target;
    int field = g_mfl_online_editing;
    if (!field)
        return 0;
    switch (field) {
    case FIELD_NAME: target = name; limit = 32; break;
    case FIELD_PASSWORD: target = password; limit = EDIT_LIMIT; break;
    case FIELD_ADDRESS: target = address; limit = sizeof address - 1; break;
    default: target = room; limit = sizeof room - 1; break;
    }
    if (character == 13) {
        if (field == FIELD_ADDRESS && !bind_address_ok(edit_buffer)) {
            notify("Enter a valid IPv4 address");
            return 1;
        }
        if ((field == FIELD_NAME || field == FIELD_ROOM)
            && strspn(edit_buffer, " ") == length) {
            notify("Enter a name");
            return 1;
        }
        memcpy(target, edit_buffer, length + 1);
        mfl_online_cancel_text();
        notify("Saved");
    } else if (character == 27) {
        mfl_online_cancel_text();
        notify("Edit cancelled");
    } else if (character == 1) {
        replace_text = 1;
    } else if (character == 8) {
        if (length)
            edit_buffer[replace_text ? 0 : length - 1] = 0;
        replace_text = 0;
    } else if (character == 22) {
        int pasted = 0;
        if (OpenClipboard((HWND)g_app_770f68)) {
            HANDLE contents = GetClipboardData(CF_UNICODETEXT);
            const wchar_t *text = contents ? GlobalLock(contents) : 0;
            if (text) {
                size_t i = 0, limit_words = GlobalSize(contents) / sizeof(wchar_t);
                while (i < limit_words && i < limit && text[i] >= 32 && text[i] <= 126)
                    ++i;
                if (i < limit_words && text[i] == 0) {
                    size_t c;
                    for (c = 0; c < i; ++c)
                        edit_buffer[c] = (char)text[c];
                    edit_buffer[i] = 0;
                    replace_text = 0;
                    pasted = 1;
                }
                GlobalUnlock(contents);
            }
            CloseClipboard();
            notify(pasted ? "Pasted. Enter to save" : "Clipboard text is unavailable for this field");
        } else {
            notify("Could not open clipboard. Try again");
        }
    } else if (character >= 32 && character <= 126) {
        if (replace_text)
            length = 0;
        if (length < limit) {
            edit_buffer[length] = (char)character;
            edit_buffer[length + 1] = 0;
            replace_text = 0;
        }
    }
    return 1;
}

void mfl_online_install(char **lists)
{
    const unsigned int *stock = (const unsigned int *)lists[1];
    wchar_t path[MAX_PATH], role[2];
    if (!stock || stock == main_items || GetEnvironmentVariableW(L"MFL_NETPLAY_ROLE", role, 2) ||
        !sibling(L"MashedServer.exe", path, MAX_PATH))
        return;
    if (stock[13] != ROW || stock[15] != PAGE || stock[MAIN_MULTIPLAYER_DESTINATION] != MENU_PAGE_MULTIPLAYER ||
        stock[17] != ITEM_END || stock[MAIN_ITEM_COUNT - 1] != MENU_END)
        return;
    memcpy(main_items, stock, sizeof main_items);
    main_items[MAIN_MULTIPLAYER_DESTINATION] = MFL_PAGE_MULTIPLAYER_HUB;
    lists[1] = (char *)main_items;
}

int mfl_online_main_menu(const char *items)
{
    return items == (const char *)main_items;
}

void mfl_online_main_button(float x, float y, float width, float height, float width_scale)
{
    main_button.x = x;
    main_button.y = y;
    main_button.right = x + width;
    main_button.bottom = y + height;
    pointer_width = width_scale;
}

void mfl_online_hub_button(int row, float x, float y, float width, float height, float width_scale)
{
    if (row >= 0 && row < 2) {
        MenuBounds *button = &hub_buttons[row];
        button->x = x;
        button->y = y;
        button->right = x + width;
        button->bottom = y + height;
        pointer_width = width_scale;
    }
}

int mfl_online_mouse_page(int page, const char *items, int parent)
{
    return mfl_online_main_menu(items) || mfl_online_page(page) ||
        (page == MENU_PAGE_MULTIPLAYER && parent == MFL_PAGE_MULTIPLAYER_HUB);
}

void mfl_online_arrow(void)
{
    SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32512)));
}

void mfl_online_cursor(int active)
{
    if (active && GetForegroundWindow() == (HWND)g_app_770f68) {
        if (!cursor_shows) {
            int count;
            do {
                count = ShowCursor(TRUE);
                ++cursor_shows;
            } while (count < 0);
            mfl_online_arrow();
        }
    } else {
        while (cursor_shows) {
            ShowCursor(FALSE);
            --cursor_shows;
        }
    }
}

char *mfl_online_page(int page)
{
    switch (page) {
    case MFL_PAGE_MULTIPLAYER_HUB: return (char *)multiplayer_items;
    case MFL_PAGE_ONLINE:
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        return (char *)(connected ? active_online_items : lan_menu());
#else
        return (char *)(connected ? active_online_items : online_items);
#endif
    case MFL_PAGE_ONLINE_SETUP:
        if (mode == OWNER)
            return (char *)host_setup_items;
        return (char *)(mode == LOCAL_GUEST || *room_id ? known_room_setup_items : guest_setup_items);
    case MFL_PAGE_ONLINE_ROOM: return (char *)(mode == OWNER ? host_items : guest_items);
    case MFL_PAGE_ONLINE_OPTIONS: return (char *)settings_items;
    case MFL_PAGE_ONLINE_COLOUR: return (char *)colour_items;
    default: return 0;
    }
}

const unsigned short *mfl_online_text(int id)
{
    static unsigned short buffers[4][65];
    static unsigned int ring;
    unsigned short *out = buffers[ring++ & 3];
    char text[65] = "";
    unsigned int i;
    if (id == MFL_TEXT_ONLINE_ROOM_BUTTON) {
        out[0] = 0;
        return out;
    }
    if (id < TITLE || id > LAST_TEXT)
        return 0;
    switch (id) {
    case MULTIPLAYER_TITLE: strcpy_s(text, 65, "Multiplayer"); break;
    case LOCAL_MULTIPLAYER: strcpy_s(text, 65, "Local Multiplayer"); break;
    case TITLE: strcpy_s(text, 65, "Online Multiplayer"); break;
    case JOIN: strcpy_s(text, 65, "Join Room"); break;
    case LOCAL: strcpy_s(text, 65, "Join Local Host"); break;
    case HOST: strcpy_s(text, 65, "Host Room"); break;
    case CURRENT: strcpy_s(text, 65, "Current Room"); break;
    case SETUP:
        if (g_mfl_online_editing)
            strcpy_s(text, 65, "Type. Enter to save. Escape cancels");
        else if (*selected_room_title)
            sprintf_s(text, 65, "Join %.32s", selected_room_title);
        else
            strcpy_s(text, 65, mode == OWNER ? "Host Room" : "Join Room");
        break;
    case NAME: sprintf_s(text, 65, "Driver name   %.32s", g_mfl_online_editing == FIELD_NAME ? edit_buffer : name); break;
    case ROOM_NAME: sprintf_s(text, 65, "Room name   %.32s", g_mfl_online_editing == FIELD_ROOM ? edit_buffer : room); break;
    case PASSWORD:
        if (g_mfl_online_editing == FIELD_PASSWORD)
            sprintf_s(text, 65, "Password   %u characters", (unsigned int)strlen(edit_buffer));
        else
            sprintf_s(text, 65, "Password   %s", *password ? "Set" : "Optional");
        break;
    case START: strcpy_s(text, 65, server ? "Connecting..." : mode == OWNER ? "Create Room" : "Connect"); break;
    case ROOM: strcpy_s(text, 65, "Private Room"); break;
    case OPTIONS: strcpy_s(text, 65, "Race Options"); break;
    case TRACK: strcpy_s(text, 65, "Track"); break;
    case ITEMS: strcpy_s(text, 65, "Weapons"); break;
    case LENGTH: strcpy_s(text, 65, "Race length"); break;
    case MARKERS: strcpy_s(text, 65, "Airstrike markers"); break;
    case HOST_CAR: strcpy_s(text, 65, "Host handicap"); break;
    case VEHICLE_MODEL: strcpy_s(text, 65, "Car model"); break;
    case COLOURS: strcpy_s(text, 65, "Choose Colour"); break;
    case ADDRESS:
        sprintf_s(text, 65, "Host IPv4   %.15s", g_mfl_online_editing == FIELD_ADDRESS ? edit_buffer : address);
        break;
    default: break;
    }
    for (i = 0; text[i] && i < 64; ++i)
        out[i + 1] = (unsigned char)text[i];
    out[0] = (unsigned short)i;
    return out;
}

static int room_ready(void)
{
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    int i, guests = 0;
    for (i = 1; i < room_drivers; ++i) {
        if (seats[i].online) {
            if (!seats[i].ready)
                return -1;
            ++guests;
        }
    }
    return guests > 0;
#else
    return room_drivers == 2 && seats[1].online && seats[1].ready;
#endif
}


static const char *const colour_names[COLOUR_COUNT] = {"Red", "Blue", "Green", "Gold", "Pink", "Black"};
static const char *const weapon_modes[] = {"Off", "Track set", "Random"};
static const char *const race_lengths[] = {"Short", "Medium", "Long"};
static const int ability_labels[] = {0xe6, 0xd5, 0xd6, 0xd7};

enum {
    ROOM_TOP = 119, ROOM_STEP = 38, ROOM_BUTTON_HEIGHT = 33, ROOM_TAIL = 410,
    SEAT_LEFT = 59, SEAT_TOP = 250, SEAT_STEP = 74, SEAT_WIDTH = 174, SEAT_HEIGHT = 66,
    OPTION_LEFT = 335, OPTION_TOP = 119, OPTION_STEP = 43, OPTION_HEIGHT = 38,
    COLOUR_LEFT = 59, COLOUR_TOP = 122, COLOUR_STEP_X = 176, COLOUR_STEP_Y = 117,
    COLOUR_WIDTH = 168, COLOUR_HEIGHT = 108
};

#define TEXT_WHITE 0xfff8f5eeu
#define TEXT_MUTED 0xffc8b9a6u
#define ACCENT 0xff6abdf0u
#define CARD 0xff382a20u
#define CARD_FOCUS 0xff4a392bu

static const int *track_entry(int index)
{
    return race_setup_struct_5()[1 + index];
}

static int model_base(int index)
{
    /* The Standard Play loader uses the second word of the selected entry. */
    return (track_entry(index)[1] / 6) * 6;
}

static int family(const int *entry)
{
    int wanted = (entry[1] / 6) * 6, i;
    for (i = 0; g_menu_draw_608790[i] >= 0; i += 3) {
        if (g_menu_draw_608790[i] == wanted)
            return i;
    }
    return 0;
}

static void sprite(int texture, float x, float y, float width, float height, unsigned int tint)
{
    if (texture)
        draw_sprite_uv(texture, x, y, width, height, tint, 0.0f, 1.0f, 0.0f, 1.0f, 1, 1);
}

static void track_picture(int index, float x, float y, float width, float height)
{
    const char *texture = PTR_s_Training1_00608228[index * 2];
    draw_rect(x, y, width, height, 0xff211810);
    if (texture)
        sprite(find_texture_dict_d(texture), x, y, width, height, 0xffffffff);
}

static void track_title(int index, float x, float y, float scale)
{
    /* track1mess through track15mess share the order of the photo table. */
    ui_rt2d_text_draw(74 + index % MODEL_COUNT, x, y, TEXT_WHITE, scale, 0);
}

static void model_title(int index, float x, float y, float scale)
{
    ui_rt2d_text_draw(g_menu_draw_608790[family(track_entry(index)) + 2],
        x, y, TEXT_WHITE, scale, 0);
}

static void model_picture(int index, float x, float y, float size)
{
    int icon = g_menu_draw_608790[family(track_entry(index)) + 1];
    sprite(find_texture_dict_d(PTR_g_data_6086d8_00608750[icon]),
        x, y, size, size, 0xffffffff);
}

static void weapon_icons(const RaceOptions *race, float x, float y, float size, int limit)
{
    static const int random_pool[] = {9, 12, 7, 17, 10, 11, 16, 18, 19};
    int i, drawn = 0;
    if (!race->powerups || !g_powerup_icons_txd)
        return;
    for (i = 0; i < (race->powerups == 1 ? 5 : (int)(sizeof random_pool / sizeof random_pool[0])); ++i) {
        int kind = race->powerups == 1 ? g_game_state_records_0_[track_entry(race->course)[0] * 5 + i] :
            random_pool[i];
        int icon = powerup_icon_texture(kind);
        if (icon) {
            sprite(icon, x + drawn * (size + 3.0f), y, size, size, 0xffffffff);
            if (++drawn == limit)
                break;
        }
    }
}

static RaceOptions room_options(void)
{
    if (mode == OWNER) {
        RaceOptions local = {course_index, powerups, race_length, markers, host_vehicle, model_group, 1};
        return local;
    }
    return shared_options;
}

static int colour_owner(int colour)
{
    int slot;
    for (slot = 0; slot < GAME_ROWS; ++slot) {
        if (seats[slot].present && seats[slot].colour == colour)
            return slot + 1;
    }
    return 0;
}

static int can_edit_room(void)
{
    return connected && !suspended && !closing && !g_mfl_online_game && !match_id;
}

static void draw_seat(int slot, float x, float y)
{
    const Player *player = &seats[slot];
    int local = slot + 1 == g_mfl_online_seat;
    int online = player->online && !(local && suspended);
    unsigned int colour;
    char state[32], truncated_name[19];

    if (!player->present) {
        draw_rect(x, y, SEAT_WIDTH, SEAT_HEIGHT, 0xc0292725);
        draw_rect(x, y, SEAT_WIDTH, 1.0f, 0xff514d48);
        text_draw_plain("Open slot", x + 87.0f, y + 34.0f, 0xffbdb9b5, 0.58f, 2);
        return;
    }
    team_color_rgba(player->colour, (unsigned char *)&colour);
    draw_rect(x, y, SEAT_WIDTH, SEAT_HEIGHT, CARD);
    draw_rect(x, y, SEAT_WIDTH, 3.0f, colour);
    draw_rect(x + 8.0f, y + 13.0f, 42.0f, 42.0f, local ? CARD_FOCUS : 0xff211810);
    sprite(team_color_names(player->colour), x + 8.0f, y + 13.0f, 42.0f, 42.0f,
        online ? 0xffffffff : 0x90ffffff);
    sprintf_s(truncated_name, sizeof truncated_name, "%.18s", player->name);
    text_draw_plain(truncated_name, x + 57.0f, y + 23.0f, TEXT_WHITE, 0.48f, 0);
    sprintf_s(state, sizeof state, "%s%s", !online ? "Away" : slot == 0 ? "Host" :
        player->ready ? "Ready" : "Waiting", local ? "  /  You" : "");
    text_draw_plain(state, x + 57.0f, y + 43.0f,
        online && player->ready ? 0xffa3dbac : TEXT_MUTED, 0.43f, 0);
}

static void draw_panel(const char *title)
{
    draw_rect(46.0f, 80.0f, 548.0f, 375.0f, 0xf41e1510);
    draw_rect(46.0f, 80.0f, 548.0f, 2.0f, ACCENT);
    text_draw_plain(title, 61.0f, 103.0f, TEXT_WHITE, 0.73f, 0);
}

static void race_summary(const RaceOptions *race)
{
    draw_rect(59.0f, 119.0f, 356.0f, 116.0f, CARD);
    if (!race->available || !track_entry(race->course)) {
        text_draw_plain("Waiting for race options", 72.0f, 177.0f, TEXT_MUTED, 0.53f, 0);
        return;
    }
    track_picture(race->course, 59.0f, 119.0f, 167.0f, 82.0f);
    draw_rect(59.0f, 201.0f, 167.0f, 34.0f, 0xff2b2018);
    track_title(race->course, 68.0f, 212.0f, 0.51f);
    {
        char variant[20];
        sprintf_s(variant, sizeof variant, "Variant %d", race->course / MODEL_COUNT + 1);
        text_draw_plain(variant, 68.0f, 226.0f, TEXT_MUTED, 0.37f, 0);
    }
    text_draw_plain("CAR MODEL", 236.0f, 133.0f, TEXT_MUTED, 0.36f, 0);
    model_picture(race->model, 354.0f, 122.0f, 55.0f);
    model_title(race->model, 236.0f, 153.0f, 0.58f);
    draw_rect(235.0f, 177.0f, 170.0f, 1.0f, 0xff695849);
    text_draw_plain("WEAPONS", 236.0f, 193.0f, TEXT_MUTED, 0.36f, 0);
    text_draw_plain(weapon_modes[race->powerups], 236.0f, 215.0f, TEXT_WHITE, 0.51f, 0);
    weapon_icons(race, 305.0f, 201.0f, 18.0f, 5);
}

static void draw_options(int selected)
{
    const RaceOptions race = room_options();
    const char *labels[] = {"Track", "Weapons", "Race length", "Airstrike markers", "Host handicap", "Car model"};
    int i, editing = mode == OWNER && can_edit_room();

    draw_panel("Race Options");
    if (!race.available || !track_entry(race.course)) {
        text_draw_plain("Waiting for race options", 60.0f, 144.0f, TEXT_MUTED, 0.55f, 0);
        return;
    }
    draw_rect(59.0f, 119.0f, 263.0f, 245.0f, CARD);
    track_picture(race.course, 59.0f, 119.0f, 263.0f, 129.0f);
    track_title(race.course, 69.0f, 264.0f, 0.70f);
    {
        char variant[20];
        sprintf_s(variant, sizeof variant, "Variant %d", race.course / MODEL_COUNT + 1);
        text_draw_plain(variant, 69.0f, 283.0f, TEXT_MUTED, 0.43f, 0);
    }
    draw_rect(69.0f, 296.0f, 244.0f, 1.0f, 0xff695849);
    text_draw_plain(weapon_modes[race.powerups], 69.0f, 308.0f, TEXT_MUTED, 0.43f, 0);
    weapon_icons(&race, 67.0f, 326.0f, 23.0f, 9);

    for (i = 0; i < 6; ++i) {
        float y = OPTION_TOP + OPTION_STEP * (float)i;
        draw_rect(OPTION_LEFT, y, 244.0f, OPTION_HEIGHT, selected == i && editing ? CARD_FOCUS : CARD);
        if (editing) {
            draw_rect(OPTION_LEFT, y, 24.0f, OPTION_HEIGHT, 0xff2b2018);
            draw_rect(555.0f, y, 24.0f, OPTION_HEIGHT, 0xff2b2018);
            text_draw_plain("<", OPTION_LEFT + 8.0f, y + 19.0f, ACCENT, 0.52f, 0);
            text_draw_plain(">", 563.0f, y + 19.0f, ACCENT, 0.52f, 0);
        }
        text_draw_plain(labels[i], 370.0f, y + 10.0f, TEXT_MUTED, 0.39f, 0);
        switch (i) {
        case 0: track_title(race.course, 370.0f, y + 26.0f, 0.50f); break;
        case 1: text_draw_plain(weapon_modes[race.powerups], 370.0f, y + 26.0f, TEXT_WHITE, 0.53f, 0); break;
        case 2: text_draw_plain(race_lengths[race.length], 370.0f, y + 26.0f, TEXT_WHITE, 0.53f, 0); break;
        case 3: text_draw_plain(race.markers ? "On" : "Off", 370.0f, y + 26.0f, TEXT_WHITE, 0.53f, 0); break;
        case 4: ui_rt2d_text_draw(ability_labels[race.ability], 370.0f, y + 26.0f, TEXT_WHITE, 0.53f, 0); break;
        case 5:
            model_title(race.model, 370.0f, y + 26.0f, 0.53f);
            model_picture(race.model, 513.0f, y + 2.0f, 34.0f);
            break;
        }
    }
    text_draw_plain(editing ? "Changes apply immediately" : "Host controls race options",
        61.0f, 386.0f, TEXT_MUTED, 0.48f, 0);
}

static void draw_colours(int selected)
{
    int i;
    draw_panel("Choose Colour");
    for (i = 0; i < COLOUR_COUNT; ++i) {
        float x = COLOUR_LEFT + COLOUR_STEP_X * (float)(i % 3);
        float y = COLOUR_TOP + COLOUR_STEP_Y * (float)(i / 3);
        int owner = colour_owner(i);
        int mine = owner && owner == g_mfl_online_seat;
        unsigned int colour;
        team_color_rgba(i, (unsigned char *)&colour);
        draw_rect(x, y, COLOUR_WIDTH, COLOUR_HEIGHT, selected == i || mine ? CARD_FOCUS : CARD);
        draw_rect(x, y, COLOUR_WIDTH, mine ? 4.0f : 2.0f, colour);
        sprite(team_color_names(i), x + 58.0f, y + 8.0f, 52.0f, 52.0f,
            owner && !mine ? 0xa0ffffff : 0xffffffff);
        text_draw_plain(colour_names[i], x + 84.0f, y + 71.0f, TEXT_WHITE, 0.60f, 2);
        text_draw_plain(mine ? "Selected" : owner ? seats[owner - 1].name : "Available",
            x + 84.0f, y + 89.0f, mine ? 0xffa3dbac : TEXT_MUTED, 0.44f, 2);
    }
    text_draw_plain(room_status, 61.0f, 380.0f, TEXT_MUTED, 0.48f, 0);
}

static void draw_room(int selected)
{
    const Player *own = g_mfl_online_seat ? &seats[g_mfl_online_seat - 1] : &seats[0];
    const char *labels[MFL_ONLINE_RULES_ROW + 1];
    int enabled[MFL_ONLINE_RULES_ROW + 1];
    int slots = room_drivers;
    int live = connected && !suspended && !closing;
    int rows = mode == OWNER ? HOST_COLOUR_ROW + 1 : MFL_ONLINE_RULES_ROW + 1;
    int leave_row = mode == OWNER ? HOST_CLOSE_ROW : MFL_ONLINE_LEAVE_ROW;
    int colour_row = mode == OWNER ? HOST_COLOUR_ROW : MFL_ONLINE_COLOUR_ROW;
    int i, count = 0;
    RaceOptions race = room_options();
    char occupancy[24];

    draw_panel(current_room_name[0] ? current_room_name : "Private room");
    race_summary(&race);
    for (i = 0; i < slots; ++i) {
        count += seats[i].online && !(i + 1 == g_mfl_online_seat && suspended);
        draw_seat(i, SEAT_LEFT + 182.0f * (i % 2), (float)(SEAT_TOP + SEAT_STEP * (i / 2)));
    }
    sprintf_s(occupancy, sizeof occupancy, "%d / %d drivers", count, slots);
    text_draw_plain(occupancy, 575.0f, 104.0f, TEXT_MUTED, 0.51f, 1);
    if (mode == OWNER) {
        labels[0] = "Start Race";
        labels[1] = "Race Options";
        labels[HOST_FINISH_ROW] = "Return to Lobby";
        enabled[0] = can_edit_room() && room_ready() > 0;
        enabled[1] = can_edit_room();
        enabled[HOST_FINISH_ROW] = live && match_id && !g_mfl_online_game;
    } else {
        labels[0] = "Launch Race";
        labels[1] = own->ready ? "Set Waiting" : "Set Ready";
        labels[2] = "Handicap";
        labels[3] = suspended ? "Reconnect" : "Disconnect";
        enabled[0] = live && match_id && !g_mfl_online_game;
        enabled[1] = enabled[2] = can_edit_room();
        enabled[3] = connected && !closing;
        labels[MFL_ONLINE_RULES_ROW] = "View Race Options";
        enabled[MFL_ONLINE_RULES_ROW] = connected;
    }
    labels[leave_row] = closing ? (mode == OWNER ? "Closing room" : "Leaving room") :
        !server ? "Back to Online" : mode == OWNER ? "Close Room" : "Leave Room";
    enabled[leave_row] = !closing;
    labels[colour_row] = "Choose Colour";
    enabled[colour_row] = can_edit_room() && own->present;
    for (i = 0; i < rows; ++i) {
        float y = ROOM_TOP + ROOM_STEP * (float)i;
        unsigned int accent = i == leave_row && server ? 0xff8276f1 : ACCENT;
        unsigned int tint = enabled[i] ? TEXT_WHITE : 0xff9d9082;
        draw_rect(426.0f, y, 153.0f, ROOM_BUTTON_HEIGHT, i == selected ? CARD_FOCUS : CARD);
        if (i == selected || (i == 0 && enabled[i]))
            draw_rect(426.0f, y, 3.0f, ROOM_BUTTON_HEIGHT, accent);
        if (i == MFL_ONLINE_VEHICLE_ROW && mode != OWNER) {
            text_draw_plain(labels[i], 436.0f, y + 9.0f, TEXT_MUTED, 0.36f, 0);
            ui_rt2d_text_draw(ability_labels[own->vehicle], 436.0f, y + 22.0f, tint, 0.52f, 0);
        } else {
            text_draw_plain(labels[i], 436.0f, y + 17.0f, tint, 0.54f, 0);
        }
    }
    text_draw_plain(room_status, 188.0f, 429.0f, TEXT_MUTED, 0.47f, 0);
}

int mfl_online_rows(int page)
{
    const unsigned int *items = (const unsigned int *)mfl_online_page(page);
    int count = 0;
    if (items)
        while (items[8 + count * 5] == ROW)
            ++count;
    return count;
}

int mfl_online_connected(void)
{
    return connected;
}

void mfl_online_back(int page)
{
    if (page == MFL_PAGE_ONLINE_SETUP) {
        if (server && !connected)
            close_handles();
        notify("");
    }
}

enum { FORM_TOP = 118, FORM_STEP = 42, FORM_HEIGHT = 38, BACK_HEIGHT = 36 };
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
enum { LAN_TOP = 145, LAN_STEP = 32, LAN_HEIGHT = 28, LAN_MORE_TOP = 274,
       LAN_ACTION_TOP = 307, LAN_ACTION_STEP = 27, LAN_ACTION_HEIGHT = 23, LAN_FOOTER = 390 };
#endif

static int footer_top(int page, int rows)
{
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (page == MFL_PAGE_ONLINE && !connected)
        return LAN_FOOTER;
#endif
    if (page == MFL_PAGE_ONLINE_ROOM || page == MFL_PAGE_ONLINE_OPTIONS ||
        page == MFL_PAGE_ONLINE_COLOUR)
        return ROOM_TAIL;
    return FORM_TOP + FORM_STEP * rows + 32;
}

static void draw_menu_label(int id, float x, float y, float scale, unsigned int colour)
{
    char label[65];
    const unsigned short *text = mfl_online_text(id);
    unsigned int length = text[0], i;
    for (i = 0; i < length; ++i)
        label[i] = (char)text[i + 1];
    label[length] = 0;
    text_draw_plain(label, x, y, colour, scale, 0);
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
static int lan_row_top(int row)
{
    int room_rows = lan_visible();
    if (row < room_rows)
        return LAN_TOP + row * LAN_STEP;
    if (lan_count > LAN_ROWS) {
        if (row == room_rows)
            return LAN_MORE_TOP;
        ++room_rows;
    }
    return LAN_ACTION_TOP + (row - room_rows) * LAN_ACTION_STEP;
}

static int lan_row_height(int row)
{
    return row < lan_visible() ? LAN_HEIGHT : LAN_ACTION_HEIGHT;
}

static void draw_lan_browser(const unsigned int *items, int count, int selected)
{
    int row, room_rows = lan_visible();
    draw_rect(46.0f, 80.0f, 548.0f, LAN_FOOTER + BACK_HEIGHT + 8.0f - 80.0f, 0xf41e1510);
    draw_rect(46.0f, 80.0f, 548.0f, 2.0f, 0xff6abdf0);
    draw_menu_label(TITLE, 61.0f, 103.0f, 0.69f, TEXT_WHITE);
    text_draw_plain("Available Rooms", 62.0f, 132.0f, TEXT_MUTED, 0.49f, 0);
    text_draw_plain("Players", 409.0f, 132.0f, TEXT_MUTED, 0.43f, 0);
    text_draw_plain("Access", 509.0f, 132.0f, TEXT_MUTED, 0.43f, 0);
    draw_rect(59.0f, LAN_TOP, 520.0f, LAN_MORE_TOP - LAN_TOP - 6.0f, 0xff281e17);
    if (!lan_count) {
        const char *status = lan_reception_failed ? "Room list unavailable" :
                GetTickCount() - lan_started < 1600 ? "Looking for rooms..." : "No joinable rooms found";
        text_draw_plain(status, 71.0f, 201.0f, TEXT_MUTED, 0.54f, 0);
    }
    for (row = 0; row < count; ++row) {
        float y = (float)lan_row_top(row);
        float height = (float)lan_row_height(row);
        draw_rect(59.0f, y, 520.0f, height, row == selected ? 0xff4a392c : 0xff382a20);
        if (row == selected)
            draw_rect(59.0f, y, 3.0f, height, 0xff6abdf0);
        if (row < room_rows) {
            const LanRoom *room_entry = &lan_cache[lan_page * LAN_ROWS + row];
            char occupancy[12];
            sprintf_s(occupancy, sizeof occupancy, "%u / %u", room_entry->players, room_entry->capacity);
            text_draw_plain(room_entry->title, 71.0f, y + 18.0f, TEXT_WHITE, 0.54f, 0);
            text_draw_plain(occupancy, 411.0f, y + 18.0f, TEXT_WHITE, 0.50f, 0);
            text_draw_plain(room_entry->locked ? "Password" : "Open", 509.0f, y + 18.0f,
                            room_entry->locked ? TEXT_MUTED : TEXT_WHITE, 0.45f, 0);
        } else if (lan_count > LAN_ROWS && row == room_rows) {
            char pages[32];
            sprintf_s(pages, sizeof pages, "More rooms   %d / %d",
                      lan_page + 1, (lan_count + LAN_ROWS - 1) / LAN_ROWS);
            text_draw_plain(pages, 71.0f, y + 15.0f, TEXT_WHITE, 0.49f, 0);
        } else {
            draw_menu_label(items[9 + row * 5], 71.0f, y + 15.0f, 0.53f, TEXT_WHITE);
        }
    }
    if (*room_status)
        text_draw_plain(room_status, 188.0f, LAN_FOOTER + 20.0f, TEXT_MUTED, 0.47f, 0);
}
#endif

void mfl_online_draw_page(int page, int selected, float width_scale)
{
    const unsigned int *items = (const unsigned int *)mfl_online_page(page);
    int i, count = mfl_online_rows(page);
    float footer = (float)footer_top(page, count);
    pointer_width = width_scale;
    if (page == MFL_PAGE_ONLINE_ROOM) {
        draw_room(selected);
    } else if (page == MFL_PAGE_ONLINE_OPTIONS) {
        draw_options(selected);
    } else if (page == MFL_PAGE_ONLINE_COLOUR) {
        draw_colours(selected);
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    } else if (page == MFL_PAGE_ONLINE && !connected) {
        draw_lan_browser(items, count, selected);
#endif
    } else {
        draw_rect(46.0f, 80.0f, 548.0f, footer + BACK_HEIGHT + 9.0f - 80.0f, 0xf41e1510);
        draw_rect(46.0f, 80.0f, 548.0f, 2.0f, 0xff6abdf0);
        draw_menu_label(items[1], 61.0f, 103.0f, 0.69f, 0xfff8f5ee);
        for (i = 0; i < count; ++i) {
            float y = FORM_TOP + FORM_STEP * (float)i;
            int selected_row = i == selected;
            draw_rect(59.0f, y, 520.0f, FORM_HEIGHT, selected_row ? 0xff4a392c : 0xff382a20);
            if (selected_row)
                draw_rect(59.0f, y, 3.0f, FORM_HEIGHT, g_mfl_online_editing ? 0xff7fdfad : 0xff6abdf0);
            draw_menu_label(items[9 + i * 5], 72.0f, y + 20.0f, 0.58f,
                server && !connected ? 0xffa88e81 : 0xfff8f5ee);
        }
        if (*room_status)
            text_draw_plain(room_status, 61.0f, footer - 12.0f, 0xffe6dfd2, 0.51f, 0);
    }
    draw_rect(59.0f, footer, 116.0f, BACK_HEIGHT, 0xff382a20);
    text_draw_plain(g_mfl_online_editing ? "Cancel" : "Back", 71.0f, footer + 20.0f, 0xfff8f5ee, 0.55f, 0);
    if (g_mfl_online_editing) {
        draw_rect(463.0f, footer, 116.0f, BACK_HEIGHT, 0xff4a392c);
        text_draw_plain("Save", 475.0f, footer + 20.0f, 0xfff8f5ee, 0.55f, 0);
    }
}

void mfl_online_queue_back(void)
{
    if (g_mfl_online_editing)
        mfl_online_char(27);
    else
        pointer_action = MFL_ONLINE_POINTER_BACK;
}

void mfl_online_pointer(int hwnd, int page, int px, int py)
{
    RECT rect;
    float x, y;
    int row, room_page = page == MFL_PAGE_ONLINE_ROOM;
    int options_page = page == MFL_PAGE_ONLINE_OPTIONS;
    int top = room_page ? ROOM_TOP : options_page ? OPTION_TOP : FORM_TOP;
    int step = room_page ? ROOM_STEP : options_page ? OPTION_STEP : FORM_STEP;
    int height = room_page ? ROOM_BUTTON_HEIGHT : options_page ? OPTION_HEIGHT : FORM_HEIGHT;
    int left = room_page ? 426 : options_page ? OPTION_LEFT : 59;
    int rows = mfl_online_rows(page), footer = footer_top(page, rows);
    if (!GetClientRect((HWND)hwnd, &rect) || rect.right <= 0 || rect.bottom <= 0)
        return;
    x = 320.0f + (640.0f * px / rect.right - 320.0f) / pointer_width;
    y = 480.0f * py / rect.bottom;
    if (page == MENU_PAGE_MAIN) {
        if (x >= main_button.x && x < main_button.right && y >= main_button.y && y < main_button.bottom)
            pointer_action = MFL_ONLINE_POINTER_MULTIPLAYER;
        return;
    }
    if (page == MFL_PAGE_MULTIPLAYER_HUB || page == MENU_PAGE_MULTIPLAYER) {
        if (page == MFL_PAGE_MULTIPLAYER_HUB) {
            for (row = 0; row < 2; ++row) {
                const MenuBounds *button = &hub_buttons[row];
                if (x >= button->x && x < button->right && y >= button->y && y < button->bottom) {
                    pointer_action = (unsigned int)row + 1;
                    return;
                }
            }
        }
        if (y >= 418.0f && y < 450.0f && x >= 150.0f && x < 244.0f)
            mfl_online_queue_back();
        return;
    }
    if (y >= footer && y < footer + BACK_HEIGHT) {
        if (x >= 59.0f && x < 175.0f) {
            mfl_online_queue_back();
        } else if (g_mfl_online_editing && x >= 463.0f && x < 579.0f) {
            mfl_online_char(13);
        }
        return;
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (page == MFL_PAGE_ONLINE && !connected) {
        if (x >= 59.0f && x < 579.0f) {
            for (row = 0; row < rows; ++row) {
                int row_top = lan_row_top(row);
                if (y >= row_top && y < row_top + lan_row_height(row)) {
                    pointer_action = (unsigned int)row + 1;
                    break;
                }
            }
        }
        return;
    }
#endif
    if (page == MFL_PAGE_ONLINE_COLOUR) {
        if (x >= COLOUR_LEFT && x < 579.0f && y >= COLOUR_TOP && y < COLOUR_TOP + 2 * COLOUR_STEP_Y) {
            int column = (int)(x - COLOUR_LEFT) / COLOUR_STEP_X;
            row = (int)(y - COLOUR_TOP) / COLOUR_STEP_Y;
            if (x - COLOUR_LEFT - column * COLOUR_STEP_X < COLOUR_WIDTH &&
                y - COLOUR_TOP - row * COLOUR_STEP_Y < COLOUR_HEIGHT)
                pointer_action = (unsigned int)(row * 3 + column + 1);
        }
        return;
    }
    if (room_page && g_mfl_online_seat) {
        int slot = g_mfl_online_seat - 1;
        int seat_x = SEAT_LEFT + 182 * (slot % 2);
        int seat_y = SEAT_TOP + SEAT_STEP * (slot / 2);
        if (x >= seat_x && x < seat_x + SEAT_WIDTH && y >= seat_y && y < seat_y + SEAT_HEIGHT) {
            pointer_action = (mode == OWNER ? HOST_COLOUR_ROW : MFL_ONLINE_COLOUR_ROW) + 1;
            return;
        }
        if (x >= 59.0f && x < 415.0f && y >= ROOM_TOP && y < 235.0f) {
            pointer_action = (mode == OWNER ? MFL_ONLINE_READY_ROW : MFL_ONLINE_RULES_ROW) + 1;
            return;
        }
    }
    if (g_mfl_online_editing || y < top || x < left || x >= 579.0f)
        return;
    row = (int)(y - top) / step;
    if (row < rows && y - top - row * step < height) {
        if (options_page)
            mfl_online_option_move(row, x < OPTION_LEFT + 24 ? -1 : 1);
        else
            pointer_action = (unsigned int)row + 1;
    }
}

void mfl_online_option_move(int row, int direction)
{
    if (row >= 0 && row < mfl_online_rows(MFL_PAGE_ONLINE_OPTIONS)) {
        option_direction = direction;
        pointer_action = (unsigned int)row + 1;
    }
}

unsigned int mfl_online_take_pointer(void)
{
    unsigned int action = pointer_action;
    pointer_action = 0;
    return action;
}

int mfl_online_action(int page, unsigned int token)
{
    char command[24];
    Player *own = g_mfl_online_seat ? &seats[g_mfl_online_seat - 1] : &seats[0];
    if (!mfl_online_page(page) || token < JOIN_ROOM ||
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        token > NEXT_LAN_ROOMS)
#else
        token > PICK_BLACK)
#endif
        return -1;
    if (g_mfl_online_editing || (edit_end && GetTickCount() - edit_end < 180))
        return 0;
    if (closing)
        return 0;
    if (server && !connected)
        return 0;
    if (token >= PICK_RED && token <= PICK_BLACK) {
        if (can_edit_room() && own->present) {
            int colour = (int)(token - PICK_RED);
            int owner = colour_owner(colour);
            if (owner && owner != g_mfl_online_seat) {
                notify("That colour is already taken");
            } else {
                notify("");
                sprintf_s(command, sizeof command, "colour %d", colour);
                send_line(command);
            }
        }
        return 0;
    }
    if (page == MFL_PAGE_ONLINE_OPTIONS) {
        int step = option_direction;
        option_direction = 1;
        if (mode == OWNER && can_edit_room()) {
            switch (token) {
            case CHANGE_TRACK:
                do {
                    course_index = (course_index + TRACK_COUNT + step) % TRACK_COUNT;
                } while (!track_entry(course_index));
                if (!model_selected)
                    model_group = course_index % MODEL_COUNT;
                break;
            case CHANGE_ITEMS: powerups = (powerups + 3 + step) % 3; break;
            case CHANGE_LENGTH: race_length = (race_length + 3 + step) % 3; break;
            case CHANGE_MARKERS: markers ^= 1; break;
            case CHANGE_CAR: host_vehicle = (host_vehicle + 4 + step) % 4; break;
            case CHANGE_MODEL: {
                int current_base = model_base(model_group);
                model_selected = 1;
                do {
                    model_group = (model_group + MODEL_COUNT + step) % MODEL_COUNT;
                } while (model_base(model_group) == current_base);
                break;
            }
            default: return 0;
            }
            configure_race();
        }
        return 0;
    }
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    if (token >= OPEN_LAN_1 && token <= OPEN_LAN_4 && page == MFL_PAGE_ONLINE && !server) {
        int row = (int)(token - OPEN_LAN_1);
        if (row < lan_visible()) {
            const LanRoom *entry = &lan_cache[lan_page * LAN_ROWS + row];
            mode = GUEST;
            strcpy_s(address, sizeof address, entry->ip);
            strcpy_s(room_id, sizeof room_id, entry->id);
            strcpy_s(selected_room_title, sizeof selected_room_title, entry->title);
            SecureZeroMemory(password, sizeof password);
            if (entry->locked)
                notify("Enter the room password");
            else
                start_room();
            return MFL_PAGE_ONLINE_SETUP;
        }
        return 0;
    }
    if (token == NEXT_LAN_ROOMS && page == MFL_PAGE_ONLINE && lan_count > LAN_ROWS) {
        lan_page = (lan_page + 1) % ((lan_count + LAN_ROWS - 1) / LAN_ROWS);
        return 0;
    }
#endif
    switch (token) {
    case OPEN_ONLINE: return MFL_PAGE_ONLINE;
    case OPEN_LOCAL: return MENU_PAGE_MULTIPLAYER;
    case JOIN_ROOM: case JOIN_LOCAL: case HOST_ROOM:
        if (server)
            return MFL_PAGE_ONLINE_ROOM;
        mode = token == HOST_ROOM ? OWNER : token == JOIN_LOCAL ? LOCAL_GUEST : GUEST;
        strcpy_s(address, sizeof address, mode == LOCAL_GUEST ? "127.0.0.1" : "");
        room_id[0] = selected_room_title[0] = 0;
        SecureZeroMemory(password, sizeof password);
        notify("");
        return MFL_PAGE_ONLINE_SETUP;
    case VIEW_ROOM: return connected ? MFL_PAGE_ONLINE_ROOM : 0;
    case EDIT_NAME: start_edit(FIELD_NAME, name); break;
    case EDIT_ROOM_NAME: start_edit(FIELD_ROOM, room); break;
    case EDIT_PASSWORD: start_edit(FIELD_PASSWORD, password); break;
    case EDIT_ADDRESS:
        if (!server && mode == GUEST && !*room_id)
            start_edit(FIELD_ADDRESS, address);
        break;
    case CONNECT:
        start_room();
        break;
    case OPEN_OPTIONS:
        if (connected && (mode != OWNER || can_edit_room())) {
            notify("");
            option_direction = 1;
            return MFL_PAGE_ONLINE_OPTIONS;
        }
        break;
    case OPEN_COLOURS:
        if (can_edit_room() && own->present) {
            notify("");
            return MFL_PAGE_ONLINE_COLOUR;
        }
        break;
    case TOGGLE_READY:
        if (connected && mode != OWNER && !suspended && !g_mfl_online_game && !match_id)
            send_line(own->ready ? "wait" : "ready");
        break;
    case SELECT_VEHICLE:
        if (connected && mode != OWNER && !suspended && !g_mfl_online_game && !match_id) {
            sprintf_s(command, sizeof command, "vehicle %d", (own->vehicle + 1) % 4);
            send_line(command);
        }
        break;
    case PLAY_GAME:
        if (!connected || suspended || g_mfl_online_game)
            break;
        if (mode == OWNER) {
            if (match_id)
                break;
            if (room_ready() <= 0) {
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
                notify(room_ready() < 0 ? "Waiting for drivers to ready up" : "At least two drivers must be connected");
#else
                notify("Waiting for drivers to ready up");
#endif
                break;
            }
            launch_after_arm = 1;
            send_line("begin");
        } else if (match_id) {
            send_line("play");
        } else {
            notify("Wait for the host to start");
        }
        break;
    case TOGGLE_CONNECTION:
        if (connected && mode != OWNER)
            send_line(suspended ? "reconnect" : "disconnect");
        break;
    case FINISH_MATCH:
        if (connected && mode == OWNER && match_id && !g_mfl_online_game)
            send_line("finish");
        break;
    case LEAVE_ROOM:
        if (!server)
            return MFL_ONLINE_BACK_ACTION;
        closing = 1;
        if (send_line(mode == OWNER ? "stop" : "leave"))
            notify(mode == OWNER ? "Closing room" : "Leaving room");
        break;
    }
    return 0;
}
