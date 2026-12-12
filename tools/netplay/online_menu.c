/* Native private-room pages. MashedServer runs without a console window.
 * All credentials pass over inherited, local pipes. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "mfl_fix.h"
#include "mfl_online_menu.h"

enum {
    FRAME = 0xff000000u, ROW = 0xff040000u, PAGE = 0xff050000u,
    ITEM_END = 0xff060000u, MENU_END = 0xff070000u, PROMPTS = 0xff080000u,
    INPUT_BEGIN = 0xff090000u, INPUT_END = 0xff0a0000u,
    INPUT_UP = 0xff0b0000u, INPUT_DOWN = 0xff0c0000u,
    INPUT_SELECT = 0xff100000u, INPUT_BACK = 0xff110000u, ACTION = 0xff140000u
};
enum Text {
    TITLE = MFL_TEXT_ONLINE, JOIN, LOCAL, HOST, CURRENT, SETUP, NAME, CREDENTIAL, PASSWORD,
    MODE, START, ROOM, OPTIONS, TRACK, ITEMS, LENGTH, MARKERS, HOST_CAR, ADDRESS,
    LAST_TEXT = ADDRESS
};
enum Action {
    JOIN_ROOM = MFL_ONLINE_ACTION_FIRST, JOIN_LOCAL, HOST_ROOM, VIEW_ROOM,
    EDIT_NAME, EDIT_CREDENTIAL, EDIT_PASSWORD, CHANGE_MODE, CONNECT,
    OPEN_OPTIONS, TOGGLE_READY, SELECT_VEHICLE, PLAY_GAME, COPY_INVITE, TOGGLE_CONNECTION,
    FINISH_MATCH, LEAVE_ROOM, CHANGE_TRACK, CHANGE_ITEMS, CHANGE_LENGTH, CHANGE_MARKERS, CHANGE_CAR,
    EDIT_ADDRESS
};
enum Mode { GUEST, LOCAL_GUEST, OWNER };
enum Field { NO_FIELD, FIELD_NAME, FIELD_CREDENTIAL, FIELD_PASSWORD, FIELD_ADDRESS };
enum { EDIT_LIMIT = 2048, LINE_LIMIT = 2200, GAME_ROWS = 4 };

#define MENU_HEADER(title) FRAME, title, PROMPTS, 2, 0xff020000u, 0x50, 0xff030000u, 0x78
#define BUTTON(text, action) ROW, text, ACTION, action, ITEM_END
#define ROOM_BUTTON(action) BUTTON(MFL_TEXT_ONLINE_ROOM_BUTTON, action)
#define MENU_FOOTER INPUT_BEGIN, INPUT_UP, INPUT_DOWN, INPUT_SELECT, INPUT_BACK, INPUT_END, MENU_END

static unsigned int main_items[44];
static const unsigned int online_items[] = {
    MENU_HEADER(TITLE), BUTTON(JOIN, JOIN_ROOM), BUTTON(LOCAL, JOIN_LOCAL), BUTTON(HOST, HOST_ROOM),
    BUTTON(CURRENT, VIEW_ROOM), MENU_FOOTER
};
static const unsigned int setup_items[] = {
    MENU_HEADER(SETUP), BUTTON(NAME, EDIT_NAME), BUTTON(CREDENTIAL, EDIT_CREDENTIAL),
    BUTTON(PASSWORD, EDIT_PASSWORD), BUTTON(MODE, CHANGE_MODE), BUTTON(ADDRESS, EDIT_ADDRESS), BUTTON(START, CONNECT), MENU_FOOTER
};
static const unsigned int host_items[] = {
    MENU_HEADER(ROOM),
    ROOM_BUTTON(PLAY_GAME), ROOM_BUTTON(OPEN_OPTIONS), ROOM_BUTTON(COPY_INVITE),
    ROOM_BUTTON(FINISH_MATCH), ROOM_BUTTON(LEAVE_ROOM), MENU_FOOTER
};
static const unsigned int guest_items[] = {
    MENU_HEADER(ROOM),
    ROOM_BUTTON(PLAY_GAME), ROOM_BUTTON(TOGGLE_READY), ROOM_BUTTON(SELECT_VEHICLE),
    ROOM_BUTTON(TOGGLE_CONNECTION), ROOM_BUTTON(LEAVE_ROOM), MENU_FOOTER
};
static const unsigned int settings_items[] = {
    MENU_HEADER(OPTIONS), BUTTON(TRACK, CHANGE_TRACK), BUTTON(ITEMS, CHANGE_ITEMS),
    BUTTON(LENGTH, CHANGE_LENGTH), BUTTON(MARKERS, CHANGE_MARKERS),
    BUTTON(HOST_CAR, CHANGE_CAR), BUTTON(ADDRESS, EDIT_ADDRESS), MENU_FOOTER
};

typedef struct {
    int present, online, ready, vehicle;
    char name[33];
} Player;

extern void *g_app_770f68;
extern void draw_rect(float x, float y, float w, float h, unsigned int colour);
extern void text_draw_plain(const char *text, float x, float y, unsigned int colour, float scale, int flags);
extern void team_color_rgba(int team, unsigned char *rgba);
extern int team_color_names(int team);
extern int draw_sprite_uv(int texture, float x, float y, float w, float h, unsigned int colour,
    float u0, float u1, float v0, float v1, int a, int b);
static HANDLE server, input, output;
static enum Mode mode;
volatile int g_mfl_online_editing, g_mfl_online_seat, g_mfl_online_game;
static int connected, suspended, copy_requested, waiting_status, launch_after_arm;
static int closing, room_closed, room_drivers;
static int draft_players =
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    4;
#else
    2;
#endif
static unsigned int match_id, next_query, edit_end;
static int course_index, powerups = 1, race_length, markers, host_vehicle = 1;
static char name[33] = "Driver", room[33] = "Private race", invited[EDIT_LIMIT + 1], password[129];
static char address[48] = "127.0.0.1";
static char edit_buffer[EDIT_LIMIT + 1], incoming[LINE_LIMIT], room_status[65] = "No room";
static char current_room_name[33];
static Player seats[GAME_ROWS], pending_seats[GAME_ROWS];
static unsigned int incoming_size;

int mfl_online_has_invitation(void)
{
    return invited[0] != 0;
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
    if (input) CloseHandle(input);
    if (output) CloseHandle(output);
    if (server) CloseHandle(server);
    input = output = server = 0;
    incoming_size = 0;
    if (closing)
        room_closed = 1;
    closing = copy_requested = room_drivers = 0;
    connected = suspended = waiting_status = launch_after_arm = 0;
    g_mfl_online_seat = g_mfl_online_game = 0;
    match_id = 0;
    current_room_name[0] = 0;
    memset(seats, 0, sizeof seats);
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
    sprintf_s(command, sizeof command, "configure %d %d %d %d %d",
        course_index, powerups, race_length, markers, host_vehicle);
    send_line(command);
}

static int copy_code(const char *value)
{
    size_t length = strlen(value), i;
    HGLOBAL memory;
    wchar_t *text;
    if (length < 10 || length > EDIT_LIMIT || strncmp(value, "MFL1.", 5) || !OpenClipboard((HWND)g_app_770f68))
        return 0;
    memory = GlobalAlloc(GMEM_MOVEABLE, (length + 1) * sizeof(wchar_t));
    text = memory ? GlobalLock(memory) : 0;
    if (text) {
        for (i = 0; i <= length; ++i)
            text[i] = (unsigned char)value[i];
        GlobalUnlock(memory);
        if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory))
            memory = 0;
    }
    if (memory) GlobalFree(memory);
    CloseClipboard();
    return text && !memory;
}

static void reply(char *line)
{
    int slot, online, ready, vehicle, drivers, capacity, active;
    unsigned int id;
    char value[34];
    if (sscanf_s(line, "listening %d", &drivers) == 1 && drivers >= 2 && drivers <= 4) {
        connected = 1;
        room_drivers = drivers;
        g_mfl_online_seat = 1;
        strcpy_s(current_room_name, sizeof current_room_name, room);
        notify("Private room ready");
        configure_race();
    } else if (sscanf_s(line, "joined %d %d", &slot, &drivers) == 2) {
        if (slot >= 2 && slot <= 4 && drivers >= 2 && drivers <= 4) {
            connected = 1;
            room_drivers = drivers;
            g_mfl_online_seat = slot;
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
        }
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
        waiting_status = 0;
    } else if (sscanf_s(line, "armed %u", &id) == 1 && id) {
        match_id = id;
        notify("Race ready");
        if (launch_after_arm)
            send_line("play");
        launch_after_arm = 0;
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
    } else if (!strncmp(line, "invite ", 7) && copy_requested) {
        notify(copy_code(line + 7) ? "Invitation copied" : "Could not copy invitation");
        copy_requested = 0;
    } else if (!strncmp(line, "error ", 6)) {
        launch_after_arm = waiting_status = 0;
        if (!strcmp(line + 6, "credentials")) notify("Invitation or password rejected");
        else if (!strcmp(line + 6, "driver_not_ready")) notify("Waiting for drivers to ready up");
        else if (!strcmp(line + 6, "new_match_required")) notify("Wait for the host to start");
        else if (!strcmp(line + 6, "match_armed")) notify("Race settings are locked");
        else if (!strcmp(line + 6, "version")) notify("Room uses another game build");
        else if (!strcmp(line + 6, "capacity")) notify("Private room is full");
        else notify("Room request failed");
    } else if (!strcmp(line, "launch_failed")) {
        notify("Could not launch game");
    } else if (!strcmp(line, "stopped") || !strcmp(line, "left") || !strcmp(line, "server_closed")) {
        notify("Room closed");
        connected = 0;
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
        now - next_query > 700) {
        next_query = now;
        waiting_status = send_line(mode == OWNER ? "status" : "players");
    }
    return g_mfl_online_editing != NO_FIELD || (edit_end && now - edit_end < 180);
}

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
    const char *fields[] = {"name", "room", "invite", "password"};
    const char *values[] = {name, room, mode == OWNER ? "" : invited, password};
    char *next = buffer, *end = buffer + length - 3;
    unsigned int i;
    *next++ = '{';
    for (i = 0; i < 4; ++i) {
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
        unsigned int number = 0, digits = 0;
        while (*value >= '0' && *value <= '9' && digits < 3) {
            number = number * 10 + (unsigned int)(*value++ - '0');
            ++digits;
        }
        if (!digits || number > 255)
            return 0;
        ++pieces;
        if (!*value)
            return pieces == 4;
        if (*value++ != '.')
            return 0;
    }
    return 0;
}

static int start_room(void)
{
    SECURITY_ATTRIBUTES security = {sizeof security, 0, TRUE};
    STARTUPINFOW info = {0};
    PROCESS_INFORMATION child = {0};
    HANDLE in_read = 0, out_write = 0, errors = INVALID_HANDLE_VALUE;
    wchar_t exe[MAX_PATH], game[MAX_PATH], command[2 * MAX_PATH + 160];
    wchar_t bind[48];
    char config[3000];
    unsigned int i;
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
    const int game_wire = 19;
#else
    const int game_wire = 18;
#endif
    if (server) {
        notify("A private room is already open");
        return 0;
    }
    room_closed = 0;
    if (!sibling(L"MashedServer.exe", exe, MAX_PATH) || !GetModuleFileNameW(0, game, MAX_PATH) ||
        (mode == OWNER && !bind_address_ok(address)) ||
        (mode != OWNER && strncmp(invited, "MFL1.", 5)) || !settings_json(config, sizeof config)) {
        notify("Check the game, address or invitation");
        return 0;
    }
    for (i = 0; i < sizeof address; ++i)
        bind[i] = (unsigned char)address[i];
    if (mode == OWNER) {
        swprintf_s(command, _countof(command), L"\"%s\" host --pipe --native-pipe --lobby --drivers %d --capacity %d --bind %s:0 %s --game \"%s\"",
             exe, draft_players, draft_players, bind, strcmp(address, "127.0.0.1") ? L"--network" : L"", game);
    } else {
        swprintf_s(command, _countof(command), L"\"%s\" join --pipe --native-pipe --game-wire %d %s --game \"%s\"",
             exe, game_wire, mode == GUEST ? L"--network" : L"", game);
    }
    info.cb = sizeof info;
    errors = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, 0);
    if (errors != INVALID_HANDLE_VALUE &&
        CreatePipe(&in_read, &input, &security, 8192) &&
        CreatePipe(&output, &out_write, &security, 8192) &&
        SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0) &&
        SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0)) {
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdInput = in_read;
        info.hStdOutput = out_write;
        info.hStdError = errors;
        if (CreateProcessW(exe, command, 0, 0, TRUE, CREATE_NO_WINDOW, 0, 0, &info, &child)) {
            server = child.hProcess;
            CloseHandle(child.hThread);
        }
    }
    if (in_read) CloseHandle(in_read);
    if (out_write) CloseHandle(out_write);
    if (errors != INVALID_HANDLE_VALUE) CloseHandle(errors);
    if (!server)
        close_handles();
    if (!server || !send_line(config)) {
        SecureZeroMemory(config, sizeof config);
        notify("Could not start MashedServer");
        return 0;
    }
    SecureZeroMemory(config, sizeof config);
    SecureZeroMemory(password, sizeof password);
    SecureZeroMemory(invited, sizeof invited);
    notify(mode == OWNER ? "Starting private room" : "Joining private room");
    return 1;
}

static void start_edit(enum Field field, const char *value)
{
    strcpy_s(edit_buffer, sizeof edit_buffer, value);
    g_mfl_online_editing = field;
}

void mfl_online_cancel_text(void)
{
    g_mfl_online_editing = NO_FIELD;
    edit_end = GetTickCount();
    SecureZeroMemory(edit_buffer, sizeof edit_buffer);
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
    case FIELD_PASSWORD: target = password; limit = 128; break;
    case FIELD_ADDRESS: target = address; limit = sizeof address - 1; break;
    default:
        target = mode == OWNER ? room : invited;
        limit = mode == OWNER ? 32 : EDIT_LIMIT;
        break;
    }
    if (character == 13) {
        if (field == FIELD_ADDRESS && !bind_address_ok(edit_buffer))
            return 1;
        memcpy(target, edit_buffer, length + 1);
        mfl_online_cancel_text();
    } else if (character == 8 && length) {
        edit_buffer[length - 1] = 0;
    } else if (character == 22 && OpenClipboard((HWND)g_app_770f68)) {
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
            }
            GlobalUnlock(contents);
        }
        CloseClipboard();
    } else if (character >= 32 && character <= 126 && length < limit) {
        edit_buffer[length] = (char)character;
        edit_buffer[length + 1] = 0;
    }
    return 1;
}

void mfl_online_install(char **lists)
{
    const unsigned int *stock = (const unsigned int *)lists[1];
    wchar_t path[MAX_PATH], role[2];
    unsigned int i;
    if (!stock || stock == main_items || GetEnvironmentVariableW(L"MFL_NETPLAY_ROLE", role, 2) ||
        !sibling(L"MashedServer.exe", path, MAX_PATH))
        return;
    if (stock[13] != ROW || stock[15] != PAGE || stock[16] != 3 || stock[17] != ITEM_END || stock[38] != MENU_END)
        return;
    for (i = 0; i < 18; ++i)
        main_items[i] = stock[i];
    main_items[18] = ROW;
    main_items[19] = TITLE;
    main_items[20] = PAGE;
    main_items[21] = MFL_PAGE_ONLINE;
    main_items[22] = ITEM_END;
    for (i = 18; i <= 38; ++i)
        main_items[i + 5] = stock[i];
    lists[1] = (char *)main_items;
}

char *mfl_online_page(int page)
{
    switch (page) {
    case MFL_PAGE_ONLINE: return (char *)online_items;
    case MFL_PAGE_ONLINE_SETUP: return (char *)setup_items;
    case MFL_PAGE_ONLINE_ROOM: return (char *)(mode == OWNER ? host_items : guest_items);
    case MFL_PAGE_ONLINE_OPTIONS: return (char *)settings_items;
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
    case TITLE: strcpy_s(text, 65, "Online Multiplayer"); break;
    case JOIN: strcpy_s(text, 65, "Join Room"); break;
    case LOCAL: strcpy_s(text, 65, "Join Local Host"); break;
    case HOST: strcpy_s(text, 65, "Host Room"); break;
    case CURRENT: strcpy_s(text, 65, "Current Room"); break;
    case SETUP:
        strcpy_s(text, 65, g_mfl_online_editing ? "Type. Enter to save. Escape cancels" :
            mode == OWNER ? "Host Private Room" : "Join Private Room");
        break;
    case NAME: sprintf_s(text, 65, "Name   %.24s", g_mfl_online_editing == FIELD_NAME ? edit_buffer : name); break;
    case CREDENTIAL:
        if (mode == OWNER) sprintf_s(text, 65, "Room   %.24s", g_mfl_online_editing == FIELD_CREDENTIAL ? edit_buffer : room);
        else {
            size_t size = strlen(g_mfl_online_editing == FIELD_CREDENTIAL ? edit_buffer : invited);
            if (size) sprintf_s(text, 65, "Invitation   %u characters", (unsigned int)size);
            else strcpy_s(text, 65, "Invitation   Paste or type");
        }
        break;
    case PASSWORD:
        sprintf_s(text, 65, "Password   %s", *(g_mfl_online_editing == FIELD_PASSWORD ? edit_buffer : password) ? "Set" : "Optional");
        break;
    case MODE:
        if (mode == OWNER) sprintf_s(text, 65, "Drivers   %d", draft_players);
        else strcpy_s(text, 65, mode == LOCAL_GUEST ? "Loopback only" : "Network invitation");
        break;
    case START: strcpy_s(text, 65, mode == OWNER ? "Create Room" : "Connect"); break;
    case ROOM: strcpy_s(text, 65, "Private Room"); break;
    case OPTIONS: strcpy_s(text, 65, "Race Options"); break;
    case TRACK: sprintf_s(text, 65, "Track setup   %d", course_index); break;
    case ITEMS: sprintf_s(text, 65, "Pickup set   %d", powerups); break;
    case LENGTH: sprintf_s(text, 65, "Race length   %d", race_length); break;
    case MARKERS: sprintf_s(text, 65, "Markers   %s", markers ? "On" : "Off"); break;
    case HOST_CAR: sprintf_s(text, 65, "Host vehicle   %d", host_vehicle + 1); break;
    case ADDRESS:
        if (mode == OWNER)
            sprintf_s(text, 65, "IPv4   %.24s", g_mfl_online_editing == FIELD_ADDRESS ? edit_buffer : address);
        else
            strcpy_s(text, 65, "Address from invitation");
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
    int i;
    if (room_drivers < 2)
        return 0;
    for (i = 1; i < room_drivers; ++i) {
        if (!seats[i].online || !seats[i].ready)
            return 0;
    }
    return 1;
}

static void draw_seat(int slot, float x, float y, float h)
{
    static const char *colours[] = {"Red", "Blue", "Green", "Gold"};
    const Player *player = &seats[slot];
    int local = slot + 1 == g_mfl_online_seat;
    int online = player->online && !(local && suspended);
    int large = h > 102.0f;
    float icon_y = y + (large ? 37.0f : 12.0f);
    float icon_size = large ? 58.0f : 42.0f;
    unsigned int colour;
    char line[28];
    int icon;

    team_color_rgba(slot, (unsigned char *)&colour);
    draw_rect(x, y, 170.0f, h, player->present ? 0xef30231b : 0xd5211814);
    draw_rect(x, y, 170.0f, 3.0f, player->present ? colour : 0x7049433c);
    draw_rect(x + 11.0f, icon_y, icon_size, icon_size, 0xb014100c);
    icon = team_color_names(slot);
    if (icon)
        draw_sprite_uv(icon, x + 11.0f, icon_y, icon_size, icon_size,
            player->present ? 0xffffffff : 0x8fffffff, 0.0f, 1.0f, 0.0f, 1.0f, 1, 1);
    sprintf_s(line, sizeof line, "%d  %s%s", slot + 1, colours[slot], local ? "  (You)" : "");
    text_draw_plain(line, x + (large ? 12.0f : 62.0f), y + 25.0f, 0xffe6dfd2, 0.47f, 0);
    if (player->present)
        sprintf_s(line, sizeof line, "Vehicle %d", player->vehicle + 1);
    else
        strcpy_s(line, sizeof line, "Open slot");
    text_draw_plain(line, x + (large ? 82.0f : 62.0f), y + (large ? 66.0f : 44.0f), 0xffb7a896, 0.43f, 0);
    if (player->present) {
        const char *state = !online ? "Away" : slot == 0 ? "Host" : player->ready ? "Ready" : "Waiting";
        sprintf_s(line, sizeof line, "%.16s", player->name);
        text_draw_plain(line, x + 12.0f, y + h - 36.0f, 0xfff8f5ee, 0.56f, 0);
        text_draw_plain(state, x + 12.0f, y + h - 15.0f,
            online && player->ready ? 0xffa3dbac : 0xffc8b9a6, 0.46f, 0);
    }
}

void mfl_online_draw_room(int selected)
{
    const Player *own = g_mfl_online_seat ? &seats[g_mfl_online_seat - 1] : &seats[0];
    const char *labels[MFL_ONLINE_LEAVE_ROW + 1];
    int enabled[MFL_ONLINE_LEAVE_ROW + 1];
    int slots = room_drivers ? room_drivers : mode == OWNER ? draft_players : 0;
    int live = connected && !suspended && !closing;
    int i, count = 0;
    char occupancy[24], vehicle[24], title[34];

    draw_rect(46.0f, 80.0f, 548.0f, 321.0f, 0xf41e1510);
    draw_rect(46.0f, 80.0f, 548.0f, 2.0f, 0xff6abdf0);
    sprintf_s(title, sizeof title, "%.32s", current_room_name[0] ? current_room_name : "Private room");
    text_draw_plain(title, 61.0f, 103.0f, 0xfff8f5ee, 0.72f, 0);
    for (i = 0; i < slots; ++i) {
        count += seats[i].online && !(i + 1 == g_mfl_online_seat && suspended);
        draw_seat(i, 59.0f + 181.0f * (i % 2),
            slots == 2 ? 153.0f : 125.0f + 115.0f * (i / 2), slots == 2 ? 152.0f : 102.0f);
    }
    if (slots) {
        sprintf_s(occupancy, sizeof occupancy, "%d / %d drivers", count, slots);
        text_draw_plain(occupancy, 430.0f, 104.0f, 0xffe6dfd2, 0.52f, 0);
    }
    if (mode == OWNER) {
        labels[0] = "Start Race";
        labels[1] = "Race Options";
        labels[2] = "Copy Invitation";
        labels[3] = "Return to Lobby";
        enabled[0] = live && !g_mfl_online_game && !match_id && room_ready();
        enabled[1] = live && !match_id;
        enabled[2] = live;
        enabled[3] = live && match_id && !g_mfl_online_game;
    } else {
        sprintf_s(vehicle, sizeof vehicle, "Vehicle %d", own->vehicle + 1);
        labels[0] = "Launch Race";
        labels[1] = own->ready ? "Set Waiting" : "Set Ready";
        labels[2] = vehicle;
        labels[3] = suspended ? "Reconnect" : "Disconnect";
        enabled[0] = live && match_id && !g_mfl_online_game;
        enabled[1] = enabled[2] = live && !g_mfl_online_game;
        enabled[3] = connected && !closing;
    }
    labels[MFL_ONLINE_LEAVE_ROW] = closing ? (mode == OWNER ? "Closing room" : "Leaving room") :
        !server ? "Back to Online" : mode == OWNER ? "Close Room" : "Leave Room";
    enabled[MFL_ONLINE_LEAVE_ROW] = !closing;
    for (i = 0; i <= MFL_ONLINE_LEAVE_ROW; ++i) {
        float y = 126.0f + 45.0f * i;
        unsigned int accent = i == MFL_ONLINE_LEAVE_ROW && server ? 0xff8276f1 : 0xff6abdf0;
        unsigned int fill = i == selected ? 0xff4a392b : 0xff382a20;
        draw_rect(426.0f, y, 153.0f, 35.0f, fill);
        if (i == selected || (i == 0 && enabled[i]))
            draw_rect(426.0f, y, 3.0f, 35.0f, accent);
        text_draw_plain(labels[i], 438.0f, y + 18.0f, enabled[i] ? 0xfff8f5ee : 0xffb7a896, 0.55f, 0);
    }
    draw_rect(59.0f, 358.0f, 520.0f, 1.0f, 0xff564839);
    text_draw_plain(room_status, 61.0f, 379.0f, 0xffe6dfd2, 0.49f, 0);
}

int mfl_online_action(int page, unsigned int token)
{
    char command[24];
    Player *own = g_mfl_online_seat ? &seats[g_mfl_online_seat - 1] : &seats[0];
    if (!mfl_online_page(page) || token < JOIN_ROOM || token > EDIT_ADDRESS)
        return -1;
    if (g_mfl_online_editing || (edit_end && GetTickCount() - edit_end < 180))
        return 0;
    if (closing)
        return 0;
    switch (token) {
    case JOIN_ROOM: case JOIN_LOCAL: case HOST_ROOM:
        if (server)
            return MFL_PAGE_ONLINE_ROOM;
        mode = token == HOST_ROOM ? OWNER : token == JOIN_LOCAL ? LOCAL_GUEST : GUEST;
        return MFL_PAGE_ONLINE_SETUP;
    case VIEW_ROOM: return MFL_PAGE_ONLINE_ROOM;
    case EDIT_NAME: start_edit(FIELD_NAME, name); break;
    case EDIT_CREDENTIAL: start_edit(FIELD_CREDENTIAL, mode == OWNER ? room : invited); break;
    case EDIT_PASSWORD: start_edit(FIELD_PASSWORD, password); break;
    case EDIT_ADDRESS:
        if (!server && mode == OWNER) start_edit(FIELD_ADDRESS, address);
        break;
    case CHANGE_MODE:
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
        if (mode == OWNER) draft_players = draft_players == 3 ? 4 : 3;
#endif
        break;
    case CONNECT:
        start_room();
        return MFL_PAGE_ONLINE_ROOM;
    case OPEN_OPTIONS: if (connected && mode == OWNER && !match_id) return MFL_PAGE_ONLINE_OPTIONS; break;
    case TOGGLE_READY:
        if (connected && mode != OWNER && !suspended && !g_mfl_online_game)
            send_line(own->ready ? "wait" : "ready");
        break;
    case SELECT_VEHICLE:
        if (connected && mode != OWNER && !suspended && !g_mfl_online_game) {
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
            if (!room_ready()) {
                notify("Waiting for drivers to ready up");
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
    case COPY_INVITE:
        if (connected && mode == OWNER) {
            copy_requested = 1;
            send_line("invite");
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
    case CHANGE_TRACK: if (!match_id) course_index = (course_index + 1) % 45; configure_race(); break;
    case CHANGE_ITEMS: if (!match_id) powerups = (powerups + 1) % 3; configure_race(); break;
    case CHANGE_LENGTH: if (!match_id) race_length = (race_length + 1) % 3; configure_race(); break;
    case CHANGE_MARKERS: if (!match_id) markers ^= 1; configure_race(); break;
    case CHANGE_CAR: if (!match_id) host_vehicle = (host_vehicle + 1) % 4; configure_race(); break;
    }
    return 0;
}
