#ifndef MFL_ONLINE_MENU_H
#define MFL_ONLINE_MENU_H

#define MFL_PAGE_ONLINE 0x100
#define MFL_PAGE_ONLINE_SETUP 0x101
#define MFL_PAGE_ONLINE_ROOM 0x102
#define MFL_PAGE_ONLINE_OPTIONS 0x103
#define MFL_PAGE_MULTIPLAYER_HUB 0x105
#define MFL_PAGE_ONLINE_COLOUR 0x106
#define MFL_TEXT_ONLINE 0x1700
#define MFL_TEXT_ONLINE_ROOM_BUTTON 0x1740
#define MFL_ONLINE_ACTION_FIRST 0xfff50000u
#define MFL_ONLINE_BACK_ACTION 0x104
#define MFL_ONLINE_POINTER_BACK 0xffffffffu
#define MFL_ONLINE_POINTER_MULTIPLAYER 0xfffffffeu
#define MFL_ONLINE_KEY_UP 0xfffffffdu
#define MFL_ONLINE_KEY_DOWN 0xfffffffcu
#define MFL_ONLINE_PLAY_ROW 0
#define MFL_ONLINE_READY_ROW 1
#define MFL_ONLINE_VEHICLE_ROW 2
#define MFL_ONLINE_CONNECTION_ROW 3
#define MFL_ONLINE_LEAVE_ROW 4
#define MFL_ONLINE_COLOUR_ROW 5
#define MFL_ONLINE_RULES_ROW 6

void mfl_online_install(char **lists);
int mfl_online_main_menu(const char *items);
void mfl_online_main_button(float x, float y, float width, float height, float width_scale);
void mfl_online_hub_button(int row, float x, float y, float width, float height, float width_scale);
int mfl_online_mouse_page(int page, const char *items, int parent);
void mfl_online_cursor(int active);
void mfl_online_arrow(void);
void mfl_online_queue_back(void);
void mfl_online_option_move(int row, int direction);
char *mfl_online_page(int page);
const unsigned short *mfl_online_text(int id);
int mfl_online_action(int page, unsigned int token);
int mfl_online_pump(void);
void mfl_online_discovery_frame(int page, unsigned int pointer);
int mfl_online_take_room_closed(void);
int mfl_online_take_race_start(void);
int mfl_online_cancel_race_start(void);
int mfl_online_race_active(void);
int mfl_online_end_race(void);
void mfl_online_draw_race_notice(void);
int mfl_online_returning(void);
void mfl_online_returned(void);
void mfl_online_native_frame(int page, int leave_results);
int mfl_online_rows(int page);
int mfl_online_connected(void);
void mfl_online_back(int page);
void mfl_online_draw_page(int page, int selected, float width_scale);
void mfl_online_pointer(int hwnd, int page, int px, int py);
unsigned int mfl_online_take_pointer(void);
int mfl_online_has_join_target(void);
int mfl_online_has_password(void);
int mfl_online_match_ready(void);
extern volatile int g_mfl_online_editing, g_mfl_online_seat, g_mfl_online_game;
int mfl_online_char(unsigned int character);
void mfl_online_enter(int row, int repeat);
void mfl_online_enter_released(void);
void mfl_online_queue_direction(int down);
void mfl_online_cancel_text(void);

#endif
