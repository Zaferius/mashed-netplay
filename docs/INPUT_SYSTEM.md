# Input system

`joypads_poll_frame` polls four controller configurations. It invokes `controller_poll_player` with the controller index in EBX only when `controller_present_004a70c0` succeeds. The callee copies the 76-byte current record to the previous record, clears the current one and populates it from actions and device axes. REA found the stock call at `0x004a5974` inside `joypads_poll_frame` (entry `0x004a5930`).

| Offset | Field |
| --- | --- |
| `0x00..0x03` | Left, right, up, down strengths |
| `0x04..0x05` | Accelerate and brake |
| `0x07..0x08` | Fire and drop |
| `0x09..0x0b` | Pause, menu select and menu back |
| `0x0c..0x0f` | Digital direction flags |
| `0x13` | Copy of fire |
| `0x14`, `0x18` | Analog X and Y |
| `0x3f` | Taunt |

The offsets are asserted in `src/mfl_types.h` and are consistent with the REA observation. The keyboard path normalizes directional differences by 255; mirror mode swaps the digital left and right strengths. Weapon code compares the current and previous state to distinguish press, hold and release. A race slot's `controller` at offset `0x0` is distinct from the position of that slot in `g_player_slots`.

The prototype should replace only an explicitly selected second human's gameplay input after preserving the previous frame. Configure two local human slots through the game. Observe the actual slot/controller mapping, countdown turbo, mirror handling, timeout, held/released weapons and return to local input outside the race. A remote sample must not trigger menu or pause commands. The standalone x86 adapter and test now check the second human's real controller index. They reject shared and invalid controllers, menus, inactive players and non-racing phases. They cover mirror handling and neutral input after a timeout, using the same validated sample shape as the loopback receiver. The developer hook now runs after the native frame poll. It only selects the second record when there are two human slots with distinct controller mappings, and only during countdown or racing. The loopback backend closes when those conditions cease. The two-player smoke drove both input slots through the real engine. The test alters Player 1's native test input inside the game and uses external UDP for Player 2. The race reached standings after confirming Player 2 motion and timeout neutrality. The interactive two-human test remains open.

## Two windows on one PC

Both launch scripts enable `MFL_NETPLAY_SHARED_KEYBOARD=1` unless overridden. The host owns slot 1, and the client sends slot 2 over the usual UDP path. DirectInput still polls in the foreground. During a confirmed countdown or race the focused game publishes the other keyboard player's mapped throttle, brake, directions and three gameplay buttons on its own HWND. The background game accepts those fields only from a foreground window advertising the reversed port pair, with a sample no older than 100 ms. Other foreground applications produce neutral controls. No keyboard hook, raw keystrokes, menu actions or pause inputs are shared. This shortcut assumes matching keyboard profiles and slot order on the same desktop. Set the flag to 0 to use independent devices.

The test harness substitutes a choice of its own child HWNDs and two mapped throttle values, then withdraws both for an interval. It never moves desktop focus or sends Windows key events. A physical keyboard playthrough remains a separate check.
