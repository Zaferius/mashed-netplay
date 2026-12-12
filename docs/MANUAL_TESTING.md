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
- For three and four people, use v19 on every computer and select the matching driver count on the host. Verify distinct seats, refusal of an extra participant, release and reuse. Repeat the race with independent controls and a mid-race disconnect for each guest seat.
- For Internet verification use different access networks with informed host approval. Test direct IPv6 and IPv4 separately. Record the advertised endpoint type, router mapping and external handshake independently. Confirm an actual race, reconnection, results and mapping removal. A same-LAN or hairpin connection cannot certify this. Document blocked inbound UDP, double NAT and suspected CGNAT without promising a direct route.

## Managed lobby and a different course

Use the Phase 8 or newer console and matching game build. See [setup](BUILD_INSTRUCTIONS.md#managed-lobby). The owner starts with --lobby. To set up course 30 with two distinct vehicle selections, enter `configure 0 0 0 1 1` on the owner. The guest enters `vehicle 2`, then `ready`. Check that a guest who is unready prevents begin. Have the host enter `begin`, then both enter `play`. Use the same native two-player Standard Play route. The game validates the plan against the local table and resolves the course itself.

After a race, close both game windows and enter `finish` in the host console. Keep the owner and guest consoles open. Select a new track with `configure 8 1 0 0 1`, use `ready` on the guest and repeat. Confirm that the seat and room survive. A selected setup index is valid only if the supported installation has that entry.

## Native online entry

Install the same variant in each compatible game copy, then start MFLng.netplay.exe. Use v18 for two drivers or v19 for three or four. Keep the original game folder and test copies separate when running both roles on one PC.

1. In the first game, choose **Online Multiplayer → Host Room → Create Room**. Keep the address at `127.0.0.1` for testing on one PC. Verify the room name, host card, open seat cards and driver count. Choose **Copy Invitation**.
2. In another game copy, choose **Online Multiplayer → Join Local Host**. Open the invitation field, paste the invitation with Ctrl+V, press Enter, enter the password if one was set and choose **Connect**. Check that the same name, colour icon, vehicle and readiness appear in both windows. With a real LAN peer, the owner binds to the approved LAN address and the guest uses **Join Room**.
3. On the guest, change **Vehicle** and choose **Set Ready**. Check the card on the host. The room assigns red, blue, green and gold by seat order. Vehicle selection and readiness appear separately.
4. On the guest, choose **Disconnect** and confirm that the host sees the seat as away. Choose **Reconnect** promptly and check the same seat and colour. Then choose **Leave Room** to release the seat and return to Online Multiplayer.
5. On the host, choose **Close Room**. Check the return to Online Multiplayer and verify that another room can be created from the same window. Close the second room too.
6. For a race, have all guest drivers ready up. Choose **Start Race** on the host and **Launch Race** in each guest lobby. Enter the native Standard Play setup from each new race window. Keep the lobby windows open. After closing the race windows, choose **Return to Lobby** on the host. Verify new readiness and another start in the same room.

For three or four separate computers, see [the group setup](GROUP_RACING.md). Walk through each driver's controller, reconnect, results and colour during the race. Record the track, rules and input hardware.
