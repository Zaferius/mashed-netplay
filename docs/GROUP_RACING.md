# Three and four drivers

The original game still owns physics, collisions, pickups, the shared camera and results. A v19 room sends one host snapshot stream to the admitted drivers and checks each inbound control against the sender's authenticated seat. The host game keeps separate sequence, age, setup and acknowledgement state for each remote driver.

The build variants coexist. Use `netplay` and the v18 DLL for two drivers. Use `netplay-group` and the v19 DLL for three or four drivers. Keep each executable with its matching DLL and locally installed game assets. Both room types use the same current MashedServer.exe. A v18 guest cannot drive in a v19 room.

```powershell
.\tools\build_baseline_windows.cmd netplay
.\tools\build_baseline_windows.cmd netplay-group
.\tools\netplay\build-room.ps1 -OutputDirectory ../build-baseline/native-lobby-server
```

The builds land in `../build-baseline/netplay` and `../build-baseline/netplay-group`. To prepare a lab, copy `ours.exe` to `MFLng.netplay.exe`, `ours.map` to `MFLng.netplay.map` and the matching DLL to `mflng` in each isolated game directory. Put the same MashedServer.exe next to the game for the in-game room interface.

## Play

Open the game without a netplay role and choose **Online Multiplayer**. Choose Host Room, Join Room or Join Local Host. The latter accepts a loopback invitation. Enter the name, invitation or room name, and optional password from the in-game form. Use Enter to save a text field and Escape to cancel. The invitation field accepts pasting. The game font's text entry currently accepts printable ASCII.

The seat cards show the player's name, vehicle, readiness and the game's red, blue, green or gold icon. The room assigns the same colour to that seat in the race. The owner can configure the track setup, pickup set, length, markers and host vehicle. Guests choose a vehicle and select **Set Ready**. The host selects **Start Race** when everyone is ready, then guests select **Launch Race**. The lobby stays in the original window while the private server starts a separate game window. In each new window begin the supported native two-human, solo Standard Play flow without bots. The group build expands that setup to the configured three or four slots before the native loader. Each guest drives its own seat using the locally configured first controller.

After all race windows close, the owner selects **Return to Lobby**. The connection and seat assignments persist. The owner selects **Close Room** to end the session. A guest can temporarily **Disconnect** and **Reconnect**, or select **Leave Room** to release the seat. Use separate game copies for simultaneous processes on the same computer. For two players on one keyboard, the established v18 console launchers still supply the shared keyboard route. See [the manual test steps](MANUAL_TESTING.md#native-online-entry).

The same operations are available from the console. Add `--drivers 3` or `--drivers 4` to the owner. Group rooms use managed readiness automatically. Select a free local UDP port per game process when developing several instances on the same PC.

## Verify

```powershell
$server = '../build-baseline/native-lobby-server/MashedServer.exe'
python tools/netplay/check_group_race.py $server ../evidence/group-three.json ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../group-game-3/MFLng.netplay.exe
python tools/netplay/check_group_race.py $server ../evidence/group-four.json ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../group-game-3/MFLng.netplay.exe ../group-game-4/MFLng.netplay.exe
python tools/netplay/check_online_menu.py ../native-room-client/MFLng.netplay.exe ../evidence/native-room.json --mode password
```

The input driver is synthetic and each participant is a separate native game process. Use the manual matrix for human drives, LAN and separate networks.
