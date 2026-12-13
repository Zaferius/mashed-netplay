# Private room playtest

Keep the installation read-only. Use two licensed, isolated windowed copies with separate writable profiles, identical builds, the matching bridge DLL and the two keyboard bindings in [build instructions](BUILD_INSTRUCTIONS.md). The lab scripts use the sibling directories described there. No automation flags are needed. Do not share a full console capture. Only the invited player should see the MFL1 code. Send the password separately.

## Two people on one PC

1. Close other lab games. In one terminal run `tools\netplay\room-host.cmd --password`. Enter a player name, room name and a temporary password. Copy just the MFL1 value, without quotes. Use `invite` to display it again.
2. In a second terminal run `tools\netplay\room-join.cmd`. Enter a different name and paste the invitation into the hidden prompt. Check a wrong password first, then relaunch with the right one. Check slot 1 on the owner and slot 2 on the guest. Run `status` on the owner.
3. Enter `play` in both terminals. Focus each window in turn. On both choose Multi Player → Standard Play → two individual human players, no bots → single event → Play Game. Keep the same controller order. Confirm the ready screen in each window. The host supplies the supported race settings before loading.
4. Give each physical player one set of controls. In the lab, Player 1 uses S/X and left/right, Player 2 uses keypad 8/5 and 4/6. Confirm with Enter and keypad Enter respectively. Test each control in isolation and simultaneously. Change foreground windows, release all keys and check for stuck inputs. Check simultaneous device input separately from shared keyboard input.
5. Race to standings. Compare round points, eliminations, grid positions, winner, final positions and wins. Only Player 1 advances standings and the winner scene. At the wins page confirm Continue for a same-course rematch. Leave the guest on results. Finish a second match and check cumulative wins.
6. While driving, enter `disconnect` on the guest. Observe neutral remote control on the host. Enter `reconnect` promptly in the same terminal and verify the same slot and recovered controls. Repeat with a delay longer than the 12-second reservation after disconnect detection and expect refusal. A new game cannot take over a live race. Exit both games before `reset` on the owner and reconnect for a new setup.
7. Exit the games, use `leave` on the guest and `stop` on the owner. Verify the same port can be reused, the old code fails and no new process remains. Launch offline with no role or bridge, play Quick Battle and local multiplayer, then check that the installed executable, saves and settings are unchanged.

## Coverage log

For every attempt record build hashes, controls, machine count, network, course, vehicle choices, results on each screen, observed glitches, timing and reproduction steps. Tag each case as human, input driver or protocol fixture. Store only redacted evidence.

- Repeat on different courses, including Rouabout and Tierra N, with different vehicles, colours, weather and pickup settings. Start a fresh game pair for course changes. Compare alternate selections before and after loading.
- Compare turns, jumps, contact, eliminations, respawns and camera framing at opposite edges. Inspect the winning camera and transition back to the grid.
- Check pickup, inventory, activation, visible effect, sound, score, disappearance and next-grid state for each game item. Track mortar, machine gun, depth charge, missile, mine, flamethrower, shotgun, flare, oil, chaos and air strike using the IDs in `src/mfl_consts.h`. Include dropped drums and any additional level-specific items. Mark unavailable items untested.
- For LAN, use separate computers and independent controls. Bind the host to its approved local address using `room-host.cmd --network --bind <LAN-IP>:35783`. Use `room-join.cmd --network` on the other PC. Keep game sockets local. Check loss, reconnect, repeated races and shutdown. Do not change firewall rules without explicit permission.
- Use the current setup on every computer and test two, three and four drivers in the same room. Verify distinct seats, refusal of an extra participant, release and reuse. Repeat the race with independent controls and a mid-race disconnect for each guest seat.
- For Internet verification use different access networks with informed host approval. Test direct IPv6 and IPv4 separately. Record the advertised endpoint type, router mapping and external handshake independently. Confirm an actual race, reconnection, results and mapping removal. A same-LAN or hairpin connection cannot certify this. Document blocked inbound UDP, double NAT and suspected CGNAT without promising a direct route.

## Managed lobby and a different course

Use the Phase 8 or newer console and matching game build. See [setup](BUILD_INSTRUCTIONS.md#managed-lobby). The owner starts with --lobby. To set up course 30 with two distinct vehicle selections, enter `configure 0 0 0 1 1` on the owner. The guest enters `vehicle 2`, then `ready`. Check that a guest who is unready prevents begin. Have the host enter `begin`, then both enter `play`. Use the same native two-player Standard Play route. The game validates the plan against the local table and resolves the course itself.

After a race, close both game windows and enter `finish` in the host console. Keep the owner and guest consoles open. Select a new track with `configure 8 1 0 0 1`, use `ready` on the guest and repeat. Confirm that the seat and room survive. A selected setup index is valid only if the supported installation has that entry.

## Native online entry

Install the current setup in each compatible game copy, then start MFLng.netplay.exe. Use a disposable game folder for testing. Two windows can run from the same patched copy on one PC. Use separate copies for scripted group fixtures.

The Multiplayer choice uses the original menu layout. The pointer is visible there and on the online pages in borderless mode. Use Up and Down to highlight a field and press Enter once to edit it. You can also click it. Typing replaces the existing value on the first key. Press Enter or click Save to keep the edit. Press Escape or click Cancel to discard it. Hold Enter during the first press and confirm the field stays open. Outside a field, Escape or a right click goes back in the online menus. Join Room and Join Local Host stay on the connection form until the server admits the guest. Current Room appears when you return to Online Multiplayer with an active room.

1. In the first game, choose **Multiplayer → Online Multiplayer → Host Room → Create Room**. Verify the room name, host card and driver count. Empty cards should display only **Open slot**.
2. Open another game window and choose **Join Local Host**. Enter the password if one was set and choose **Connect**. Check that the same names, colour icons and readiness appear in both windows. To test manual entry, choose **Join Room** and enter the host's IPv4 address from the shared LAN or VPN. Enter `127.0.0.1` for the manual test on one PC.
3. Open **Race Options** on the host and **View Race Options** on the guest. On the host, use the arrows to change the track, weapon set and car model. Confirm that the preview pictures, weapon icons and selected values agree in both windows. Click your own seat or **Choose Colour**, pick an available icon and check that both rooms show the choice. Try to pick the same colour on the second machine. On the guest, change **Handicap** and choose **Set Ready**.
4. On the guest, choose **Disconnect** and confirm that the host sees the seat as away. Choose **Reconnect** promptly and check the same seat and colour. Then choose **Leave Room** to release the seat and return to Online Multiplayer.
5. On the host, choose **Close Room**. Check the return to Online Multiplayer and verify that another room can be created from the same window. Close the second room too.
6. With two or more connected drivers, click **Start Race** before a guest is ready and verify that the lobby keeps waiting. Have every guest select **Set Ready**, then start the race. Confirm that the existing windows enter the selected race and pass the countdown. Check **Waiting for players...** when the host is still loading or waiting on a peer. Try Escape during loading and verify that the same room returns with readiness cleared.
7. During a race, have the host pause and resume. Check that guests see **The host paused the race.** while paused. Choose **Cancel Race** on the host and verify that everyone returns to the room. Start another race and verify the camera, HUD, **Point Winner** and **Current Standings** again.
8. In a fresh race, exit the host game and check that the guests see the host connection loss and return to the main menu.

For discovery, start with both computers on the same IPv4 LAN or VPN. On the host, open **Host Room** and create the room. Leave the guest on Online Multiplayer and verify that the room, occupancy and access type appear within a few seconds. Select an open room to join immediately. For a locked room, check that the connection form has no IPv4 field, an invalid password is rejected and the right password works. Close the host room while the guest watches the list and check that the row expires. Repeat from independently connected PCs on Hamachi or Radmin VPN. Also test manual IPv4 on the shared VPN to cover the case where broadcasts do not reach the guest. The native list uses local UDP discovery on port 35784. The room connection still uses its own QUIC port.

For three or four separate computers, see [the group setup](GROUP_RACING.md). Walk through each driver's controller, reconnect, results and colour during the race. Record the track, rules and input hardware.


## Three- and four-driver airstrikes

1. Create an online room. Check that **Airstrike markers** are enabled in **Race Options**. Start with three drivers and everyone ready.
2. Eliminate the host while two drivers remain active. Use the physical steering and fire controls to move the crosshair, lock a car and fire. Check the crosshair, lock, missile, smoke, sound and explosion in all windows. Verify that damage and standings agree.
3. Repeat as a guest. Run a four-driver match and repeat with the host and the last guest. Record which driver fired, the input device, track and connection type.
4. With a fresh race, compare distance warnings, wheel smoke, moving explosive barrels, wreck flames, weapon animations and effects on the host and guests. Record the exact weapon or effect and whether the mismatch happens on the first race or a rematch.

[Automated airstrike results](TEST_RESULTS.md#online-keyboard-room-list-and-airstrikes)
