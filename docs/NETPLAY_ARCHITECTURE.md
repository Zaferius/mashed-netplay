# Netplay architecture

## Current game and room integration

The game in the host window owns physics, race results and damage. The installer uses the flexible wire 25 group layout for two to four drivers. Guests receive the host's numbered state and presentation events. The passive game interpolates native camera and car poses and replays selected effects, including the Point Winner label, distance warnings, tyre smoke, moving barrels, wreck fire and airstrikes. [Guest scene evidence](TEST_RESULTS.md#guest-race-and-standings-rendering)

The native online menus control a separate room helper. The host starts the race in each participant's existing game window after connected guests ready up. Room membership can persist between races. [Room server architecture](SERVER_ARCHITECTURE.md#current-flexible-rooms-and-the-native-lobby) · [Current wire format](NETWORK_PROTOCOL.md#group-gameplay-wire-25)

## Earlier developer experiments

The Player 2 loopback prototype injects the second human slot's controls through the native input record. Automated races verified motion, timeout to neutral and the transition to standings. That path is available for the host to consume remote input in the two-process prototype.

## Synchronization decision for the first connection

Use the host game as the only writer of gameplay state. Send remote controls to the host through the native input path. Send the client's view numbered host state updates and a reliable race result. Preserve the original simulation on the host and the original course, cars and shared viewport on both games.

| Model | Gameplay fidelity and stability | Bandwidth and latency | Engine integration |
| --- | --- | --- | --- |
| Host state snapshots | All players receive one outcome for collisions, damage and race progression. | Sends vehicle and entity state as well as controls. Interpolation adds a small presentation delay whose size needs network testing. | Requires a passive rendering path and explicit replication for entities and events. Keeps the native simulation in a single game process. |
| Deterministic input lockstep | Matching inputs repeat the measured local fixture when RNG state matches. A seed difference produces distinct motion under identical inputs. | Sends primarily controls. A missing tick delays all peers unless they predict or can roll back. | Requires a synchronized starting state and proven repeatability across tracks, entity creation and load order, frame scheduling, and supported PCs. |
| Local prediction with host corrections | The host can resolve disagreements while the local car reacts immediately. | Sends inputs and correction state. Correction size and frequency depend on play and network conditions. | Replaying car physics would also need affected collision bodies, timers, weapons and RNG state. Introduce prediction only after measuring the snapshot path. |

For the first live loopback milestone, test one host advancing the race and one receiver drawing the latest two vehicle poses with the native shared viewport. Give each snapshot a race identity and a host tick. Interpolate between received poses and use the race identity to reset interpolation at a restart. Extend the verified path to countdown, independent network input, authoritative events and results before calling it a synchronized race. Measure update size and playback delay while testing packet loss and reordering.

## Two-process evidence

The Windows x86 trace ran two separate native games at the same time with two scripted players in Standard Play on course 30. Each pair matched inputs for 900 samples, including 788 racing steps. The tested build used 50 engine ticks per phase step and per sampled frame. Both processes reported x87 control word `0x007f`. Same-seed pairs agreed for the whole window in the recorded car states, collision indicators and RNG hashes.

Resetting only the second process's RNG to seed 1 produced different RNG hashes at countdown sample 0. Car orientation first differed at sample 372, and the last triangle query first differed at sample 402. Peak separation between corresponding car positions reached 3.22 and 2.92 world units. The input bytes, race phase and clocks still agreed at those samples. One machine, one track and a trace ending during racing bound these results. Later rounds, dynamic entity creation order, a full result, different frame scheduling and cross-machine repeatability still require live testing. See [test evidence](TEST_RESULTS.md).

## Client presentation boundary

`race_spawn_cars` (`0x004103d0`) initializes cars by active slot and derives grid placement from the previous points change. Phase 2 then dispatches course-specific setup and resets effects and weapons before the countdown. The trace starts after these calls. A live client will need the host's resolved slot and grid assignments for each round, and subsequent entity creation, respawns and removals will need stable identifiers scoped to that race.

`race_start_setup` dispatches countdown and racing in 50-tick increments. `race_update_cars_and_stats` (`0x004295b0`) handles respawns, native physics, race events and stats. The REA export of the stock executable confirms that call order. `race_update_common` (`0x00411dd0`) calls it before per-frame vehicle setup and camera updates, then advances weapons, triggers and damage separately. Suppressing the car step alone would leave those other systems able to change gameplay.

`vehicle_setup_references` (`0x004237d0`) consumes the car matrix and updates the native RenderWare clump and its culling bounds. It also queries the course and registers the car's trigger sphere. A passive client needs the presentation work with gameplay side effects gated. `race_update_cameras` (`0x00410de0`) builds the shared view from local car records. `camera_race_setup` takes the race phase, active slots and car modes into account when choosing the active-race view or a flyover. Feed committed host poses, flags and phase into this path before the client renders. Verify camera framing and winner transitions as part of the playback test. `race_render_viewport` (`0x00412e00`) can continue drawing the initialized track, vehicle records and HUD locally.

## First loopback implementation

The `netplay` developer build loads `mfl_race_link.dll` after a role and two distinct loopback ports are configured. The two connected UDP sockets are nonblocking and accept packets from their configured peer endpoints. The versioned messages carry a session value, sequence and same-machine timestamp. Version 18 uses a 32-byte control message (`MFCI`) and a 540-byte base snapshot (`MFSI`). Each placed pickup adds 24 bytes. Rouabout and Tierra N add 196 bytes for the rotating object. Each visible equipped model adds 52 bytes. The maximum primary snapshot is 1,440 bytes. Oil, mortar flight, transient effects and rocket flight use separate pages capped at 928, 1,120, 1,312 and 392 bytes respectively. The client sends 1.9 KB/s at 60 Hz before network overhead.

### Shared camera and car motion

The host sends the current angular velocity vector, angular speed and a per-car spawn counter on every primary frame. The counter advances only after a successful native car spawn during racing. On a counter change the passive client seeds both car matrix buffers with the first received post-spawn pose. A later snapshot repairs a lost spawn transition. The native Standard Play elimination rules remain in charge. The test can call the native grid and spawn routines explicitly during a race.

The passive client still runs the camera pass for local model selection. It then applies the host's resolved 3 by 4 viewport transform, including any mirror flip, and refreshes the lens using the local aspect ratio. The standings screen retains its own view window. The receiver checks the three axes for unit lengths and orthogonality, bounds the translation and lens, and rejects nonfinite motion. A completely empty camera record leaves the local view intact during initialization. Only the accepted host step is presented. The client does not predict a second trajectory.

### Course selection and loading

Before the native loader runs, the host sends a 28-byte setup offer (`MFPI`). The 16-byte header uses the same session, sequence and timestamp checks as gameplay. The twelve payload bytes encode the slot count, Standard Play mode, setup index, course ID, model group, power-up selection, time limit choice, marker flag, two vehicle choices and two colours. The client checks the bounds and resolves the index in its own setup table. Empty entries and inconsistent course IDs cannot start a load. Local controller assignments stay on each machine.

The client applies the host choices before loading. At the first countdown both games check their native configuration and actual course. The client echoes its loaded settings (`MFAI`). The host repeats the offer until it sees an exact match, then repeats the initial countdown until the first controls arrive. Each poll is nonblocking. A missing peer can leave a game waiting at load or countdown. A cancellation path and user-facing timeout diagnostics remain open.

### Race and results

The host writes player 2 controls through the same `PlayerInput` mapping as the earlier prototype. The client allows local course and vehicle loading to finish, then consumes countdown and race ticks without running the race phase driver. It updates car records, RenderWare vehicle frames and the shared camera from received snapshots. The pose path bypasses vehicle trigger registration and the common physics, weapons, damage and stats updates. The client displays the newest snapshot and holds it between arrivals.

A physics slot and a rendered vehicle have different lifetimes. An eliminated car can still have a visible wreck. Each snapshot appends two 40-byte body records with the vehicle flags masked to `0x3438`, body variant, player status, control lock, two damage values and four 32-bit part masks. Damage must be finite and nonnegative. The upper limit is the float immediately above 50 (0x42480001), observed at late standings. Part bits 0 through 127 address the local vehicle's initialized atomics. The packet carries no object addresses. The passive client restores the host's resolved selection after local camera updates, preserving unrelated flags. Every snapshot restates the full selection, so a missed change is repaired by the next accepted snapshot.

### Animated course models

Each snapshot carries eight path records in native slot order between the vehicle bodies and pickup count. Each record contains two 32-bit words. The first is zero for an inactive slot or an integer from 1 through 7200 for the child rotation phase. The second is the native path cursor as a finite float in seconds. The client checks slot occupancy, local frames and cursor bounds against the loaded course. It samples its own spline, sets the clump transform and applies the two opposite rotations to the mounted parts. The path cursor is restated on every snapshot and the phase allows the next packet to catch up after a missed one. Short gaps reproduce the native 50-unit steps. Longer gaps can accumulate a small rotational difference from using larger increments. Reloading a model resets its phase accumulator. Ordinary grid transitions retain it.

This path covers the clump table at stock VA `0x008c8860`. It applies the native render transforms through the passive client. Physical platforms, falling objects and track-specific moving gates have separate update paths.

### Physics-driven obstacles on Rouabout and Tierra N

Each course loads three spline objects in the same native order. On the host, `spline_object_update` places each clump at its current cursor, updates its collision body, integrates speed and registers the trigger. Capture the cursor used to place the clump before integration. The decoder accepts finite cursors in [0, 1] for courses 2 and 6, and zero on the other courses. The receiver checks that its course and local clumps match, then positions them with the same native spline function. Collision, impulses and trigger registration run in the host game.

These two courses also share a rotating object built from a base frame, a tilting frame and two projected shadow transforms. Each accepted snapshot carries their four bases and positions and the common shadow length. The decoder bounds the float components and checks the exact packet length for the course and pickup count. The client updates its local frames and the matrices consumed by the shadow renderer. It leaves pointers, geometry and physics body state local. Full poses and cursors are present on each snapshot, so the client can recover on the next packet after loss.

### Equipped items

Each player record carries the held descriptor ID and the normalized amount remaining. It uses the game's existing per-weapon charge functions on the host. A present model adds the root world transform and a 32-bit mask of visible atomics. It uses only the model associated with the current slot, with zero as the empty ID. Members of equipment pools keep their native allocation on the host.

The passive client resolves an equivalent clump from its loaded model pool and validates the visibility mask against the local atomic count. The viewport draws it using RenderWare alongside the cars. The snapshot repeats the entire equipped state, so the model appears or disappears on the next accepted snapshot even if packets were missed. Equip, use, drop, collision bodies and projectile physics remain in the host simulation. The copied model records cover the primary clump. The drum attachment uses its own model page. Other secondary parts have not been audited exhaustively.

### Oil slicks

The host's 64 native slick slots are divided into four pages of 16. The primary race snapshot includes their active bits. The host sends a supplemental oil page (`MFOI`) for each nonempty page. It carries the course, round, host tick and the same session and sequence as the primary frame. The 32-byte header is followed by 56 bytes per present slick for the transform, growth scale and life fraction. An isolated slick adds an 88-byte datagram. The largest page is 928 bytes.

The decoder validates the page index, expected length, scalar ranges and pose components before updating its cache. Pages never advance the primary frame sequence. For a missing page the client can reuse the most recent applicable data within the existing 250 ms window and only for slots the host still marks active. A primary frame that clears a slot invalidates the cached copy. The round and course bind the cache to its loaded fixture.

Both games submit the decal and shine through the native oil particle pools. The client copies presentation fields and calculates the shine from its local camera. It leaves the lifecycle and slipperiness trigger table to the host. Ignition decals, smoke and sounds have separate update paths.

### Mortar shells

The primary frame has one active bit for each of the 32 native shell slots. Up to two mortar pages (`MFMI`) carry 16 slots each, with independent cache entries from oil. Each present shell adds a 68-byte record after the 32-byte header. Its fields are the launch tick, age, world transform and launch coordinates. The round, slot and launch tick together identify a launch. The shared effect decoder bounds the page length and float values, and rejects a launch tick after the page's host tick.

The passive client positions the locally loaded shell clump and feeds each new accepted position into the game's 15-point smoke generator. A missing page preserves the last applicable model transform and uploaded trail while the slot remains active. The client clears both when the primary frame removes the shell. It calls the two native spatial launch sounds once per launch if the first applicable page arrives within 12 host ticks. The host retains the native shell pool's active flag, flight update, collision registration and damage. The smoke history is reconstructed from positions received by the client.

### Transient effect playback

The host records the detonation tick, exact blast origin and native smoke scale. For a floor hit it also records the impact marker's matrix and decal scale. A separate `MFXI` page repeats up to 16 recent events for 18 host ticks. Each 80-byte record includes an effect kind. A mortar event carries a round-scoped serial, tick, blast position, smoke scale, decal scale and 12-component surface transform. Zero decal scale encodes an absent floor marker. The 32-byte header shares the epoch, sequence, round, tick and course checks with the other effect pages.

The receiver ages the page against the accepted race frame, then uses its serials to play each impact once. The original smoke emitter, flash and surface sprite run against local assets. The client advances their native presentation pools using host tick progress. It calls the native spatial explosion sound and projects the cosmetic scorch with the course geometry. The host retains the explosion queue, damage, force and trigger dispatch. Particle variation is local. The first visible stage can arrive later after packet loss.

### Rocket flight

The primary frame includes the active mask for five native missile slots. A single `MFRI` page shares the effect page header and decoder. Each 72-byte rocket record contains the launch tick, age, world transform, launch position and the owning player used by the sound engine. The decoder validates the slot mask and the owner against the two-player roster. One accepted primary frame can remove a rocket even when its effect page is missing.

The client positions the local missile clump and builds the native ribbon from accepted poses. An independently lost rocket page preserves the last applicable pose and ribbon. The native launch voice plays once for a recent launch. A flight voice follows the last applicable position and stops when that owner has no visible rocket or when the host stream stalls for 250 ms. The rocket flight, target selection, collision triggers and blast damage stay on the host. The host also reports the native exhaust position and shade and the two independently sampled emitter scales at the camera-biased burst position. The client replays the effects with the original particle functions. Its explosion sound and decal use the actual world position. A general queue hook also sends sound and decal events for other blasts and avoids duplicating the richer events for mortars and rockets. The bounded history can evict the oldest events when more than 16 effects occur in a burst.

### Dropped models

Two masks identify 32 mine slots and eight drum slots. The host sends world transforms in two 16-slot mine banks and a single eight-slot drum bank using `MFDI`. Each entry has a state, elapsed seconds and 12 floats for the model transform. The primary masks remove stale occupants even if a supplemental page is lost. A subsequent page restores missing models. A stalled feed hides the client models after 250 ms.

The client draws a local mine clump with the native glow helper. It renders the drum atomic with its world transform on the spin frame under an identity parent. It plays the release cue once on entry to state 2 within the first quarter second. The host retains trigger tests, impulses, damage and lifetime decisions. New rounds discard cached pages. A mine away from the new grid can remain armed in the native game, in which case the host supplies it again.

### Track pickups

The pickup section starts with the number of placed slots and one record per slot in native order. Each record carries a state, icon, special flag, zero reserved byte, countdown, rotation angle and three coordinates. The receiver requires the exact length for the declared count, at most 25. It checks all records against local course data before applying any. It checks the special flag, fixed icon or random pool, local models and a maximum displacement of 16 units per axis from the fixed anchor. This displacement bound is a developer guard tested on courses 30 and 3. Other layouts need verification.

The host alone handles contacts, cooldown expiry and random selection. The client updates local icon textures on changes, translates and rotates the models and rebuilds the glow pool without adding trigger spheres. The original renderer still handles camera culling. The first accepted snapshot after a missed transition restores the current state. The timer may cross slightly below zero for one tick. Ownership, item effects and pickup sounds remain outside this path.

### Standings and rematches

The impact check correlates new host event types 3 and 4 with matching displayed vehicle states. It verifies persistent consequences, including restoration on the next starting grid. Particle bursts, debris, sound and in-round respawns are outside this test.

Once the host enters standings it records the round ID, winning slot, active mask, point totals and visible point changes. Repeated snapshots keep those fields stable and carry the current banner and cup timing. The passive client writes the host's totals into the native score data and uses the original KC panel and cup renderer. It acknowledges the result ID after applying it. The host repeats the result during standings and retries for up to six seconds from the finish if it leaves standings before acknowledgement and the race loop is still running.

The host's Continue action waits for the current result acknowledgement and the native standings timer. On an ordinary round transition it advances the round number and includes the restart grid when it publishes the next countdown on the same connection. The client uses the already-loaded course and runs the native car and HUD setup before accepting that round's snapshots. It drives the countdown lights with the host's panel timer. The host repeats the first countdown state until it receives a control message for the new round. Input and acknowledgements from other rounds are discarded. Cumulative points remain in the native records.

When the native Standard Play winner check enters phase 11, the host sends a terminal result for the current round. It carries the final totals, native winning slot, winner colour and banner position. The client applies the result, selects the native winner camera and acknowledges the result ID. The netplay build also displays the existing KC score panel alongside the native winner banner so that both players can see the final totals. The host accepts Continue after the result is acknowledged and the native delay has elapsed.

After Continue, the host publishes phase 9 with the same round and final result ID. The client requires the matching phase 11 result before applying the exit request. Both games use their native frontend to open the results panel and assign placings from the shared totals. A control flag distinguishes the transition acknowledgement from the earlier acknowledgement of the final result. Each peer services the transition from the main loop for up to six seconds, including after the race tick stops. The host stops repeating the transition when it receives the matching acknowledgement. The client applies the transition once and repeats the acknowledgement during its retry window.

For a same-course rematch the host advances the native results pages and accepts the start-event dialog. The client can view the results and waits for the host to confirm. It keeps listening on the existing socket after the exit retry window closes. A countdown for the same course and exactly the next round invokes the same accepted event path on the client. Both peers run native race setup again. The host holds the countdown until it sees controls for the new round.

The single-event menu normally opens course selection. Only a connected host on the results page takes the native replay prompt here. The passive client has no simulation statistics for the scrolling line. It skips the statistics page search to keep the menu responsive while still rendering the points and wins tables. The host retains its local statistics.

Native tick and result numbers can repeat after setup. The network round number continues increasing across matches, and each side clears its per-round state and previous match acknowledgements. The test runner compares frames by both round and tick.

The fixture supports a single solo Standard Play event with exactly two human slots and no bots. Both games still enter that mode locally. The host chooses the course, vehicle model group, individual vehicle choices, colours and supported race options. Switching tracks after a match, interpolation, other entity and effect replication, detailed statistics and handling the end of a series remain open.
