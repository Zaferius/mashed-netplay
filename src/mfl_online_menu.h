#ifndef MFL_ONLINE_MENU_H
#define MFL_ONLINE_MENU_H

#define MFL_PAGE_ONLINE 0x100
#define MFL_PAGE_ONLINE_SETUP 0x101
#define MFL_PAGE_ONLINE_ROOM 0x102
#define MFL_PAGE_ONLINE_OPTIONS 0x103
#define MFL_TEXT_ONLINE 0x1700
#define MFL_TEXT_ONLINE_ROOM_BUTTON 0x1740
#define MFL_ONLINE_ACTION_FIRST 0xfff50000u
#define MFL_ONLINE_BACK_ACTION 0x104
#define MFL_ONLINE_PLAY_ROW 0
#define MFL_ONLINE_READY_ROW 1
#define MFL_ONLINE_VEHICLE_ROW 2
#define MFL_ONLINE_CONNECTION_ROW 3
#define MFL_ONLINE_LEAVE_ROW 4

void mfl_online_install(char **lists);
char *mfl_online_page(int page);
const unsigned short *mfl_online_text(int id);
int mfl_online_action(int page, unsigned int token);
int mfl_online_pump(void);
int mfl_online_take_room_closed(void);
void mfl_online_draw_room(int selected);
int mfl_online_has_invitation(void);
int mfl_online_has_password(void);
int mfl_online_match_ready(void);
extern volatile int g_mfl_online_editing, g_mfl_online_seat, g_mfl_online_game;
int mfl_online_char(unsigned int character);
void mfl_online_cancel_text(void);

#endif
