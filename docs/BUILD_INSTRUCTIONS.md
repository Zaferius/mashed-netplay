# Local Windows baseline build

Use the public CI link lane with native MSVC x86, an x86 Windows SDK, and MSYS2 MINGW32 GCC/binutils and MSYS Python. The older original-compiler verification lane is documented in [BUILDING.md](BUILDING.md).

The MSYS2 packages used for the local lane are `python`, `diffutils`, `mingw-w64-i686-binutils`, and `mingw-w64-i686-gcc`. From the source directory:

```powershell
.\tools\build_baseline_windows.cmd fixes
```

Use `off` for the no-fixes comparison. The wrapper looks for MSYS2 under the lab's `tools/msys64`. Override it with `MFL_MSYS2` if installed elsewhere. MSVC is located with `vswhere`. Set `MFL_VCTOOLS_VERSION=14.44` to select the CI compiler when it is installed. The first successful local fixes build used MSVC toolset 14.50.35717, MinGW GCC 16.2.0 and MSYS Python 3.15.2.

The game executable is built from source and public link tables. The build reuses the matching release's `mflrw.dll` from `test-game` as the RenderWare import reference. Set `MFL_RW_DLL` to select another copy of that pinned binary. Runtime tests use the matching release's graphics, audio and video DLLs with the user's original game data.

Build outputs and logs are placed in the lab's `build-baseline` directory. Source and build paths should be free of spaces because upstream shell scripts use unquoted paths. Run one build per checkout at a time because upstream generates files under the source directory.

## Test the executable

From the source directory, copy the generated executable and map into the separate runtime copy:

```powershell
Copy-Item ..\build-baseline\fixes\ours.exe ..\test-game\MFLng.baseline.exe
Copy-Item ..\build-baseline\fixes\ours.map ..\test-game\MFLng.baseline.map
..\launch-test.cmd baseline
```

Use `..\launch-test.cmd original` for the stock test copy. Start one game at a time. From the title, press Enter and dismiss the save prompts if shown. For offline play choose Single Player → Arcade Modes → Quick Battle, accept a color, course and game mode, then press Start. Verify that the course renders, the vehicle responds, and the round reaches Current Standings. For the local check choose Multi Player → Standard Play, activate two distinct local controllers, and verify both vehicles in one race.

While a supported executable is running, the read-only checker can verify the upstream title markers:

```powershell
python tools/netplay/probe_title.py <process-id> ..\test-game\MFLng.baseline.exe
```

## Run the instrumented Quick Battle smoke test

This separate developer executable injects only the inputs used by the offline smoke test. It follows the same menu, controller-polling, track-loading and race code as the fixes variant. The runner enables the test for its own child process and reads the executable's symbols to verify progress.

Start with a separate `smoke-game` copy of the test installation. Set its `mflng_settings.cfg` to `skip_intro=1`, `skip_save_wait=1` and `skip_flyover=1`. From the source directory:

```powershell
.\tools\build_baseline_windows.cmd smoke
Copy-Item ..\build-baseline\smoke\ours.exe ..\smoke-game\MFLng.smoke.exe
Copy-Item ..\build-baseline\smoke\ours.map ..\smoke-game\MFLng.smoke.map
python tools/netplay/quick_battle_smoke.py ..\smoke-game\MFLng.smoke.exe ..\evidence\quick-battle-smoke.json
```

The test requires a course menu, the course start, live racing and the standings phase in order. The runner clears inherited multiplayer, UDP input, trace and role settings for this child. It records the window activation marker with each observation. By default the runner leaves the normal offline wait intact, so keep the game focused during the race.

For unattended windowed tests, append `--wake-inactive` to the command above. While the game reports an inactive windowed race, the runner checks ownership of the child window and posts `WM_NULL` every 30 ms to release the message wait. It leaves the keyboard and foreground window alone. The option does not cover exclusive full screen.

To test this behavior with the version 15 lab copy, run the following command. It sends a synthetic `WM_ACTIVATE` with `WA_INACTIVE` to the child during racing, enables the wake option and requires at least 3,000 units of race clock progress while inactive as well as the normal standings check.

```powershell
python tools/netplay/quick_battle_smoke.py ../smoke-game/MFLng.netplay-rocket-offline.exe ../evidence/race-focus-wake.json --check-background
```

## Exercise the standalone input transport

From an x86 MSVC Developer Command Prompt in the source directory:

```batch
mkdir ..\evidence\loopback
cl /nologo /TC /std:c11 /W4 /WX /O2 /MT /Fo..\evidence\loopback\ /Fe..\evidence\loopback\input_monitor.exe netplay\loopback_input.c tools\netplay\input_monitor.c /link ws2_32.lib
python tools\netplay\check_loopback.py ..\evidence\loopback\input_monitor.exe
```

For an interactive check, start the monitor and use its printed port with `python tools/netplay/send_input.py <port>` from a second console. Enter `-120 255 0 1` in the sender and press Enter in the monitor. Expect `1 -120 255 0 1`. Quit the sender, wait at least 250 ms and poll again. Expect `0 0 0 0 0`. A scripted run uses `--sample -120 255 0 1 --seconds 2`.

The x86 bridge test sends a real UDP datagram and applies the resulting sample to an engine `PlayerInput` record. It checks that Player 1 keeps its own control value and Player 2 returns to neutral after the sender closes.

```batch
cl /nologo /TC /std:c11 /W3 /WX /O2 /MT /I src /Fo..\evidence\loopback\ /Fe..\evidence\loopback\check_player2_input.exe netplay\player2_input.c netplay\loopback_input.c tools\netplay\check_player2_input.c /link ws2_32.lib
..\evidence\loopback\check_player2_input.exe
```

## Launch the local Player 2 prototype

From the source directory, build the developer executable and its x86 backend and place them in a separate copy of the game directory:

```powershell
.\tools\build_baseline_windows.cmd player2
Copy-Item ..\build-baseline\player2\ours.exe ..\player2-game\MFLng.player2.exe
Copy-Item ..\build-baseline\player2\ours.map ..\player2-game\MFLng.player2.map
Copy-Item ..\build-baseline\player2\mfl_player2.dll ..\player2-game\mflng\mfl_player2.dll
..\launch-player2.cmd
```

The lab launcher selects UDP port 35780. The optional keyboard fixture (`python tools/netplay/prepare_player2_keyboards.py ../player2-game`) gives Player 1 Enter and Player 2 Numpad Enter for the menus. It preserves existing profiles. In the game, enter Multi Player → Standard Play and select two separate human controller slots. Player 1 keeps its configured local device. The receiver opens on 127.0.0.1 during countdown and racing. Send a test sample from another console:

```powershell
python tools/netplay/send_input.py 35780 --sample 0 255 0 0 --seconds 6
```

Observe Player 2 accelerate while Player 1 still responds to local input. Close the sender and confirm that the remote controls return to neutral. The receiver closes outside the active phases. Keep the activation setting unset to start the developer executable with normal local input.

## Run the two-player game smoke test

Build `player2-smoke` for the automated match. Use a separate `player2-smoke-game` copy of the development installation. Copy the two controller profiles, use a windowed configuration, and install the smoke executable, map and backend in that copy.

```powershell
.\tools\build_baseline_windows.cmd player2-smoke
Copy-Item ..\build-baseline\player2-smoke\ours.exe ..\player2-smoke-game\MFLng.player2-smoke.exe
Copy-Item ..\build-baseline\player2-smoke\ours.map ..\player2-smoke-game\MFLng.player2-smoke.map
Copy-Item ..\build-baseline\player2-smoke\mfl_player2.dll ..\player2-smoke-game\mflng\mfl_player2.dll
python tools/netplay/check_player2_game.py ..\player2-smoke-game\MFLng.player2-smoke.exe ..\evidence\player2-live-race.json
```

The runner chooses an ephemeral loopback port. The smoke executable selects two colors through native menu input records and drives Player 1 inside the game. The external runner supplies real UDP input to Player 2. It checks live native input bytes, motion, neutral input after packet loss and the standings transition, using read-only process observations.

## Compare simulation traces from two game processes

Prepare `trace-game-a` and `trace-game-b` as separate copies of the windowed two-player fixture. Give each copy its own writable game directory and matching controller profiles, video settings, game assets, and runtime DLLs. The runner sets a separate `LOCALAPPDATA` for each process. Keep the two windows open while the test is running. The RNG trace requires the matching lab release's `mflrw.dll` with SHA-256 `34cae587ff8ed671afce43f844ee67648624d5a18d66cfb10c3c90bb7413bfc8` because it reads that DLL's internal table layout.

```powershell
.\tools\build_baseline_windows.cmd trace
foreach ($copy in 'trace-game-a', 'trace-game-b') {
    Copy-Item ..\build-baseline\trace\ours.exe "..\$copy\MFLng.trace.exe"
    Copy-Item ..\build-baseline\trace\ours.map "..\$copy\MFLng.trace.map"
}
python tools/netplay/compare_race_traces.py ..\trace-game-a\MFLng.trace.exe ..\trace-game-b\MFLng.trace.exe ..\evidence\race-trace-verified-native.json
python tools/netplay/compare_race_traces.py ..\trace-game-a\MFLng.trace.exe ..\trace-game-b\MFLng.trace.exe ..\evidence\race-trace-verified-seeded.json --seeded
python tools/netplay/compare_race_traces.py ..\trace-game-a\MFLng.trace.exe ..\trace-game-b\MFLng.trace.exe ..\evidence\race-trace-verified-asymmetric.json --seeded-second
```

The developer variant enables scripted native inputs and a windowed background race only when the runner opts in. Each process captures countdown and racing at the original 50-tick phase driver. A trace stops at the racing exit or after 900 samples. The runner reads the completed buffers, checks the race setup and common input prefix, and reports the first differences and per-car motion. The seed options reset RenderWare's gameplay random generator at the first countdown step for both processes or just the second process. Track setup and earlier menu activity precede that reset.

## Run the two-game loopback prototype

Prepare `netplay-host-game` and `netplay-client-game` as separate windowed copies of the two-player fixture. Install the same build and backend in both copies.

```powershell
.\tools\build_baseline_windows.cmd netplay
foreach ($copy in 'netplay-host-game', 'netplay-client-game') {
    Copy-Item ..\build-baseline\netplay\ours.exe "..\$copy\MFLng.netplay.exe"
    Copy-Item ..\build-baseline\netplay\ours.map "..\$copy\MFLng.netplay.map"
    Copy-Item ..\build-baseline\netplay\mfl_race_link.dll "..\$copy\mflng\mfl_race_link.dll"
}
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-standings.json
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-setup.json --alternate-setup host --drop-setup --timeout 120
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-setup-loss.json --alternate-setup client --drop-setup --rematch --client-first --drop-results --drop-match-exit
python tools/netplay/check_race_rejections.py ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-setup-rejections.json
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-body.json --rounds 2 --check-impacts --client-first --drop-results --timeout 125
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-bonus-verified.json --rounds 2 --check-impacts --drop-pickups --drop-results --client-first --timeout 128
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-bonus-random-verified.json --alternate-setup host --drop-setup --check-random-pickups --timeout 150
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-standings-loss.json --client-first --drop-results
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-two-rounds-lights.json --rounds 2 --client-first --drop-results
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-full-match.json --full-match
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-full-match-loss.json --full-match --client-first --drop-results
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-post-match.json --post-match
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-post-match-loss.json --post-match --client-first --drop-results --drop-match-exit
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-rematch.json --rematch
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-rematch-loss.json --rematch --client-first --drop-results --drop-match-exit
python tools/netplay/check_race_link.py ..\netplay-host-game\MFLng.netplay.exe ..\netplay-client-game\MFLng.netplay.exe ..\evidence\race-link-disconnect.json --client-first --disconnect
```

The runner reserves two loopback ports, gives each child its own writable profile, and drives both menus through native input records. The host's smoke input drives slot 1. The client process supplies slot 2's throttle over UDP. The runner compares poses at common ticks, verifies the rendered score rows and winner in both windows and checks receipt of the result acknowledgement. The two-round and full-match exercises advance through the host's native Continue path and delay the client's initial ready message for the second countdown by 300 ms. The full-match fixture brakes the host car after the first 24 steps with remote throttle and uses the native race simulation to decide the result. The loss run skips the first three sends of the final result. Update both game executables and both backend DLLs together when changing protocol versions.

The post-match exercise also presses Continue on the host after the winner banner settles. It verifies the native results panel, player order, and one win credited to the winner on both copies. The post-match loss run also skips the first three transition sends and the first three transition acknowledgements.

The rematch exercise waits seven seconds after the first match exit, advances the host's results pages and accepts the same-course prompt. It checks for a fresh 4–4 start with the previous win retained, then verifies another full match through the second results panel on the original sockets. The runner samples each game's local rules, vehicle IDs and slot colours during racing and compares them to the first round. The runner reads each game's loaded course ID separately from its native course record. The loss options apply to the first match. Leave both windows alone during the scripted test.

For manual fixture setup, run `tools\netplay\launch-host.cmd` and `tools\netplay\launch-client.cmd` in separate terminals. On both copies choose Multiplayer, Standard Play, two individual human players, no bots and a single event. Continue to Play Game on both. The host's course, vehicle choices, colours and supported race options replace the client's choices before loading. Confirm the native ready screen in each window. An absent peer can leave the other window waiting. Close the test windows to cancel. The scripts use UDP ports 35781 and 35782 on `127.0.0.1`. Both launchers accept matching `MFL_NETPLAY_HOST_PORT` and `MFL_NETPLAY_CLIENT_PORT` overrides. Use the same two keyboard profiles and slot order on both games. Focus each window separately for menu input. During the race either game may be in front. The lab profiles use S and X for Player 1 acceleration and braking and the left and right arrows for steering. Player 2 uses keypad 8 and 5 for acceleration and braking and keypad 4 and 6 for steering. The menu confirmations are Enter and keypad Enter. Setting `MFL_NETPLAY_SHARED_KEYBOARD=0` before starting both scripts disables the local keyboard shortcut. The host uses Player 1's Continue control to advance from standings and from the winner scene. To play the same course again, advance from the host's points page to wins, select Continue and confirm the rematch. Leave the client on results. It follows the host automatically. Declining a rematch or changing courses together is outside the current fixture.

### Run the Phase 5 acceptance tests

Use the same windowed lab copies as above, each with its own two configured keyboard profiles and writable save file. Close any running games in these copies. From the repository root run the following command with a fresh output directory.

```powershell
python tools/netplay/check_phase5.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/phase5-check
```

The runner checks both executables, link maps, backends and writable paths. It runs 13 scenarios and writes a summary, individual JSON reports and console logs. Use `--only rematch` for the two-match check or `--only keyboard` for the mapped controls test. A subset is marked incomplete. Each optional `--pair HOST_EXE CLIENT_EXE` adds a worker using two other isolated copies. All workers must use identical binaries. Test ports are assigned on loopback.

The race probe compares every common sampled racing tick by round and tick, including the two active model masks, angular motion and camera. Any disagreement fails the run. The separate native motion audit compares drawn camera and spin records against received state. Cross-process reads can overlap an update. It reports unresolved reads and fails above one per hundred verified draws. Coverage is limited to observed ticks. In the keyboard exercise the harness first selects the host, then neither game, then the client as the input source. This is simulated focus and mapped input, without operating the user's keyboard.

The `mine` and `drum` runs omit three model pages at release, check native poses and sounds and compare the next grid. The `follow` exercise varies the second driver's acceleration so the native game can select a target. The test reads the chosen target on the host and observes the flight on both peers. The automated drivers in these object and rocket tests brake the first car after 300 powered steps per round to separate the cars. The manual launch scripts disable these fixtures.

### Check the x86 setup protocol

Use an x86 Visual Studio developer prompt from the repository root after building the netplay variant.

```bat
cl /nologo /TC /std:c11 /W3 /WX /O2 /MT /Fo..\build-baseline\check_race_wire.obj /Fe..\build-baseline\check_race_wire.exe tools\netplay\check_race_setup.c /link /MANIFEST:EMBED ws2_32.lib
..\build-baseline\check_race_wire.exe "%CD%\..\build-baseline\netplay\mfl_race_link.dll"
```

The DLL exercise sends valid and malformed datagrams over loopback and verifies the acknowledgement bytes. In the game runner, `--alternate-setup host` or `--alternate-setup client` changes that peer's pending native selections just before exchanging them. The normal scripted fixture uses course 30. The alternate uses course 3 and different models, colours, power-up and time selections. `--drop-setup` skips the first three sends from each peer.

The `--rounds 2 --check-impacts` exercise uses the normal course 30 fixture. It watches new course and car contact records on the host, then compares the games' actual car records, body flags, damage values and individual RenderWare part bits against their snapshots. It requires a matching draw within 30 engine steps of each contact, an inactive damaged car that remains visible, and the same slot restored at the next grid. The observed race must include both contact types. The test does not force a collision or edit live memory. The DLL test also verifies both vehicle records, malformed flags, non-finite damage, bounds and truncated packets.

Use `--check-pickups` on course 30 for an unmodified race. The runner compares each local slot and the first model's transform with the same host tick. It tracks the first cube's draw count before collection, through at least 120 render passes while hidden, and after it returns to view. `--drop-pickups` enables that check and suppresses three host frames at collection and three at return. With two rounds it also checks that snapshots continue through late standings. `--alternate-setup host --check-random-pickups` follows a complete cycle for a special slot on course 3. Random selection can legally choose the same icon again.

### Compare animated course models

Run from the repository root after deploying the netplay build to both copies.

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-movers-verified.json --check-paths --rounds 2 --check-impacts --drop-pickups --client-first --drop-results --timeout 135
```

The read-only probe compares each model and both rotating parts for the same host tick. It requires actual movement, rotation and a native draw in each process. With `--alternate-setup host --drop-setup --check-paths --check-random-pickups` it checks the alternate single-round fixture on course 3. The x86 packet harness checks inactive slots, finite cursors and rotation bounds. The live rejection probe also checks that the client rejects a missing slot and a cursor past the loaded spline duration before applying the frame.

### Verify the physical obstacles on Rouabout and Tierra N

Run from the repository root after deploying the current executable and transport DLL to both game copies.

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-hazards-rouabout-verified.json --hazard-course rouabout --require-hazard-contact --drop-hazards --rounds 2 --drop-results --timeout 100
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-hazards-tierra-verified.json --hazard-course tierra --check-hazards --drop-hazards --disconnect --timeout 80
```

The Rouabout fixture steers the host car towards the first local spline obstacle. The game resolves the hit through its usual trigger callback. The read-only probe requires a native contact event and matching movement in both games, then checks the three initial poses at the next grid and the result after each round. Both fixtures compare the two rotating frames and two shadow matrices and skip three host snapshots. The Tierra N run ends during racing and verifies input neutralization when the client closes.

### Exercise a native equipped item

Run from the repository root after deploying the current executable and DLL to both game copies.

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-inventory-verified.json --drop-inventory --rounds 2 --drop-results --timeout 130
```

On course 30 the second player collects oil, sends the normal use and drop input, then starts another round. The runner compares the host's actual slot and charge with the snapshots and checks the rendered client model's matrix and atomics on matching ticks. `--drop-inventory` suppresses three snapshots at each inventory transition. The separate pickup regression keeps the original straight-ahead inputs and checks the cube collection and return cycle.

### Verify placed oil

Run from the repository root with the same version of the game and DLL deployed to each test copy.

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-oil-verified.json --drop-inventory --drop-oil --rounds 2 --drop-results --timeout 130
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-oil-expiry-verified.json --check-oil-expiry --timeout 230
```

The first run uses normal pickup, fire and drop inputs and skips two groups of three oil pages. The primary frames continue. The probe reads both particle pools, compares native matrix submissions and checks that they clear together at the next grid. The expiry fixture brakes both cars after the pickup and verifies that the host's native lifetime expires and the client removes both layers before the next grid. It keeps sampling if the game switches to standings.

### Verify mortar flight

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-mortar-verified.json --alternate-setup host --drop-mortar --rounds 2 --drop-results --timeout 135
```

Player 2 collects and fires a mortar on course 3. The host skips three mortar pages at launch and three during flight. The probe compares the model matrices and reads the native smoke pool and launch sound submission count. It verifies that the first available page restores the shell and that the host and client clear it before the next grid. Use `--check-mortar` to exercise the same inputs without suppressing pages.

### Verify mortar impacts

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-mortar-impact-verified.json --alternate-setup host --drop-mortar --drop-mortar-impact --rounds 2 --drop-results --timeout 135
```

Three impact pages are suppressed while the primary frames continue. The probe compares the received blast position and surface matrix and inspects the native smoke, flash, surface sprite and damage queue. It also checks that the first surviving event is played once and that the next grid clears the sprites. Use `--check-mortar-impact` to leave the impact pages intact.

### Verify camera motion and mid-race placement

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-p5-spawn-early.json --alternate-setup host --check-respawn --timeout 90
```

The host uses the original grid and spawn calls for the second car at tick 215 and skips three snapshots. The probe checks both transform buffers on the passive client, the first placement after the gap, continued racing and matching results. Use `--check-motion` alone on other courses to compare the native viewport frame and both angular velocity records on drawn racing steps without forcing a placement.

### Verify rocket flight

```powershell
python tools/netplay/check_race_link.py ../netplay-host-game/MFLng.netplay.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/race-rocket-verified.json --alternate-setup host --drop-rocket --rounds 2 --drop-results --timeout 135
```

The host equips Player 2's empty slot through the stock equip function on course 3. Player 2 fires with the regular remote input. The host suppresses three rocket pages at launch and three during flight. The probe compares native model matrices, ribbon particles and the active flight voice's position. It checks removal on both peers and a clean second grid. The loss fixture also skips three impact pages. It compares an ordered checksum of the native puff positions and shades, both emitter records, the received burst position, the replay tick and the inactive client damage queue. Use `--check-rocket` to exercise the same input with all rocket pages sent.

## Private room console

Prepare the isolated game copies using the netplay build above, including the matching mfl_race_link.dll and maps. On a development PC with Rust 2024 edition support and the x64 MSVC toolchain run the following commands from the repo. Use fresh evidence names for each run.

```powershell
.\tools\netplay\build-room.ps1
$server = '../build-baseline/phase6/MashedServer.exe'
$h = '../netplay-host-game/MFLng.netplay.exe'
$c = '../netplay-client-game/MFLng.netplay.exe'
python tools/netplay/check_room.py $server ../evidence/room-ipv4.json
python tools/netplay/check_room.py $server ../evidence/room-ipv6.json --ipv6
python tools/netplay/check_room_launch.py ../evidence/room-titles.json
python tools/netplay/check_race_link.py $h $c ../evidence/room-resume.json --server $server --room-resume --check-motion --timeout 135
python tools/netplay/check_race_link.py $h $c ../evidence/room-rematch.json --server $server --alternate-setup client --drop-setup --client-first --rematch --drop-results --drop-match-exit --timeout 300
python tools/netplay/check_phase5.py $h $c ../evidence/room-direct-regression
```

The locked release build tests before copying MashedServer.exe. The server links the MSVC runtime statically. End users do not need the build toolchain. The check scripts, maps and lab folders are developer-only. Use [the manual playtest guide](MANUAL_TESTING.md) for the interactive scripts and human acceptance.

## Managed lobby

Use the fresh game build in two separate copies and build the current server into `../build-baseline/phase8`. The managed commands below use setup index, pickup set, race length, markers and host vehicle in that order. The native game resolves the setup index.

```powershell
..\build-baseline\phase8\MashedServer.exe host --lobby --capacity 2 --game ..\phase8-host-game\MFLng.netplay.exe
..\build-baseline\phase8\MashedServer.exe join --game ..\phase8-client-game\MFLng.netplay.exe
python tools/netplay/check_room_lobby.py ../build-baseline/phase8/MashedServer.exe ../phase8-host-game/MFLng.netplay.exe ../phase8-client-game/MFLng.netplay.exe ../evidence/lobby-check
```

Use two terminals for the interactive commands. The automated fixture instead uses its own owner, guest and game processes.

## Windows room manager

Run `tools/netplay/build-room-ui.ps1` to produce `../build-baseline/phase9/MashedRooms.exe`. Put the current MashedServer.exe in that folder. Open MashedRooms.exe with the selected game path as the optional argument, or browse for a game. The host form starts a standard room. Use the managed console for changing tracks and locking ready status.

```powershell
python tools/netplay/check_room_ui.py ../build-baseline/phase9/MashedRooms.exe ../netplay-host-game/MFLng.netplay.exe ../evidence/gui-owner.json
python tools/netplay/check_room_ui.py ../build-baseline/phase9/MashedRooms.exe ../netplay-client-game/MFLng.netplay.exe ../evidence/gui-guest.json --guest
```

The --join and --join-local modes open the guest window. The latter restricts the connection to an invitation with a loopback address. Both ask for the invitation and any password in protected fields. Copy invitation is an explicit clipboard action.

## Native online entry

Build the x86 netplay game after the menu changes. In the test copy place MashedRooms.exe and MashedServer.exe beside MFLng.netplay.exe. Keep the matching bridge DLL in mflng. Open the game without either netplay role. Select **Multiplayer → Online Multiplayer** to open the room list. Listed open rooms join directly and locked rooms prompt for the password. **Join Room** opens the host IPv4 form for unlisted rooms. **Join Local Host** uses loopback. The development probes exercise these paths using menu input driven by the test build.

```powershell
python tools/netplay/check_online_controls.py ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../evidence/native-online.json --drivers 2 --flexible
python tools/netplay/check_lan_browser.py ../group-game-1/MFLng.netplay.exe ../group-game-2/MFLng.netplay.exe ../evidence/native-local.json
```

See the [installer preview](RELEASE.md) for packaging separate from the development copies.

## Group and in-game room builds

See [Group Racing](GROUP_RACING.md) for the unified wire 25 group build and separate direct v18 developer lane, including the group airstrike fixture. The in-game menus require a current MashedServer.exe beside the game. Use the native menu probes above with two compatible disposable game copies and fresh evidence paths. The Phase 5 runner retains its default sample interval. Use `--sample-ms 5` for a higher-frequency repeat on an isolated pair. It changes observation cadence only.
