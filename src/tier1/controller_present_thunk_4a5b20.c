#include "mfl_tier2.h"
#include "mfl_fix.h"
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
extern int mfl_room_menu_controller(int index);
#endif
/*004a70c0*/ extern int controller_present_004a70c0(int controller_index);

/* Jump stub at 0x4a5b20: forwards to controller_present_004a70c0 (cdecl, one stack argument). */
int
controller_present_thunk_4a5b20(int controller_index)
{
#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
  if (mfl_room_menu_controller(controller_index))
    return 1;
#endif
  return controller_present_004a70c0(controller_index);
}
