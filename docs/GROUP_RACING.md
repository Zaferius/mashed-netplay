# Flexible rooms for two to four drivers

The original game still owns physics, collisions, pickups, the shared camera and results. A flexible room sends one host snapshot stream to the drivers selected at the start of a race. Each inbound control is checked against the authenticated room seat and its assigned race slot. The host game keeps separate sequence, age, setup and acknowledgement state for each remote driver.

The installer uses `netplay-group` with game wire 25 for all supported room sizes. Keep the game with its matching bridge and locally installed game assets. The separate `netplay` build uses the direct v18 wire for developer compatibility tests.

```powershell
.\tools\build_baseline_windows.cmd netplay
.\tools\build_baseline_windows.cmd netplay-group
.\tools\netplay\build-room.ps1 -OutputDirectory ../build-baseline/airstrike-server
```

The builds land in `../build-baseline/netplay` and `../build-baseline/netplay-group`. To prepare a lab, copy `ours.exe` to `MFLng.netplay.exe`, `ours.map` to `MFLng.netplay.map` and the matching DLL to `mflng` in each isolated game directory. Put the same MashedServer.exe next to the game for the in-game room interface.

## Play

Open the game without a netplay role and choose **Multiplayer → Online Multiplayer**. Choose an open listing to join immediately or a locked listing to enter its password without an IP field. Use **Host Room** to create a room, **Join Room** to enter the host's IPv4 for an unlisted room, or **Join Local Host** on the same PC. Use Enter once to open a highlighted field and again to save. Escape cancels editing. The IPv4 field accepts pasting. The game font's text entry currently accepts printable ASCII.

Each occupied seat shows the driver's name, readiness and colour icon. Empty seats display **Open slot**. Select your seat or **Choose Colour** to pick one of the six original icons. The room uses that colour in the race. The owner can preview and change the track, weapon set, race length, markers, car model and host handicap in **Race Options**. Guests can view those settings and choose their own handicap. Each connected guest selects **Set Ready**. With at least two people connected, **Start Race** loads the selected Standard Play race in each participant's current game window. The first available local input device is used for the race.

Return from the race to reopen the room in the same window. Escape cancels an in-progress start. The connection and seat assignments persist, and the guests ready up again for the next race. The owner selects **Close Room** to end the session. A guest can temporarily **Disconnect** and **Reconnect**, or select **Leave Room** to release the seat. Two windowed instances can read the same installed assets on one PC. For two players on one keyboard, the established v18 console launchers still supply the shared keyboard route. See [the manual test steps](MANUAL_TESTING.md#native-online-entry).

For console testing, start the owner with `--flexible` and use `configure`, `begin`, `play` and `finish`. A flexible room keeps the room seats for reconnects and assigns consecutive race slots to the people connected at the start. Select a free local UDP port per game process when developing several instances on the same PC.

## Verify

```powershell
$server = '../build-baseline/airstrike-server/MashedServer.exe'
python tools/netplay/check_group_race.py $server ../evidence/group-three.json ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../group-game-3/MFLng.netplay.exe --flexible-room
python tools/netplay/check_group_race.py $server ../evidence/group-four.json ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../group-game-3/MFLng.netplay.exe ../group-game-4/MFLng.netplay.exe --flexible-room
python tools/netplay/check_online_controls.py ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../evidence/native-room.json --drivers 2 --flexible
```

For airstrike coverage, add `--airstrike-shooter 1` to exercise the host, or `--airstrike-shooter 2` on the three-driver run and `--airstrike-shooter 4` on the four-driver run for a guest. Use a fresh report path for each run. The fixture uses native game processes with synthetic inputs. For physical controls and separate-network races, use the [manual matrix](MANUAL_TESTING.md#three--and-four-driver-airstrikes).
