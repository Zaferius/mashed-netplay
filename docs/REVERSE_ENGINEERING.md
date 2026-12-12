# Reverse engineering

Use the pinned Windows PE in the lab's `test-game` directory. Check its hash before relying on the virtual addresses in [the function map](FUNCTION_MAP.md). REA's Windows Ghidra provider uses a read-only import. The lab tool wrapper supplies the local runtime paths.

From the lab root:

```powershell
.\rea.cmd decompile .\test-game\MFL.exe 0x004a5680 --provider ghidra --json
.\rea.cmd xrefs .\test-game\MFL.exe 0x004a5680 --provider ghidra --json
```

Store outputs under the lab's `evidence/` directory. Existing evidence includes `mfl-game-tick.json` and `mfl-controller-poll-player.json`. REA reports observations about the executable. Reconstructed names, inferred semantics and runtime tests have separate status. Ghidra's parameter inference for custom register calls needs comparison with the reconstructed thunks and call sites.

## Phase 5 evidence

The recovered race and spawn branch at `0x00428a20` is recorded in `evidence/p5-respawn-rea.json`. The Standard Play test calls the original placement routine at a controlled tick to exercise the correction path independently of normal elimination. See the two matrix buffers in the placement probe. A scripted placement does not establish how often another game mode invokes it naturally.

The stock effect procedure at `0x00461270` is recorded in `evidence/p5-sparks-rea.json`. Its two emitter calls consume separate scales and a camera-relative origin. The passive path reuses the native emitter functions with those sampled values. The damage queue stays in the host process. The tests in [TEST_RESULTS.md](TEST_RESULTS.md) distinguish drawing, sound submission, native queue writes and the host's gameplay result.

## Phase 10 native menu entry

REA with Ghidra decompiled the stock page constructor at `0x00444c10` and the input dispatcher at `0x004463e0`. The evidence is `p10-menu-page-enter-rea.json` and `p10-menu-update-rea.json` in the lab. The latter has a retained REA evidence reference for the full procedure. The input dispatcher reads the selected row and dispatches its action or destination page. The page constructor reads the pointer table at `0x0060aca8`, stores the list and page in the 0x40-byte MenuRecord and builds the ordinary row and prompt animations.

The pinned main menu list at `0x00609c48` has a five-word multiplayer row followed by the original options row. The patch checks the markers around that location and inserts one new Online Multiplayer row in a separate in-memory list. It preserves the original menu pointer when the companion programs are absent or a netplay game role is already running. The new native page contains Join Room and Join Local Host. It uses the existing menu input, text and animation functions. The menu passes the selected route and the installed executable path to the sibling community Windows app. Credential input, connection state, the lobby and gameplay launch remain in that companion. A native text editing and lobby control path remains open.

## Group Standard Play

Read-only REA and Ghidra runs on the pinned stock executable verified the slot setter at `0x0040ff40` and last-active-player query at `0x0040ff70`. The setter writes the native slot type at setup base + 0xb8 + 4 × slot. The last-active-player scan traverses four slot types from 0xb8 through 0xc4 and returns a slot only when exactly one enabled car is active. Evidence is retained as `group-stock-slot-set.json` and `group-stock-last-active.json`.

The initial v19 tests allocated three or four native player records but stopped with the host in race phase 2 before the first countdown. The host sent its initial setup only once while guests entered the menu at different times. The group variant repeats setup during the pre-countdown window and uses a bounded ordering of the group grid based on the native per-round score changes. The original `grid_position` and `car_spawn` calls still place all cars. The two-driver variant retains the established grid branch. See [Group Racing](GROUP_RACING.md).
