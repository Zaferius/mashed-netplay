# Game architecture

See [upstream's subsystem map](GAME_STRUCTURE.md), [structure definitions](STRUCTS.md) and [netplay input notes](INPUT_SYSTEM.md).

The original x86 exe dispatches race phases from `game_tick`. Upstream names the surrounding time accumulator `game_update` and reports 50 clock units per simulation slice. The 60 Hz interpretation and the relationship to rendered frames need a runtime measurement. The current and previous input arrays are populated through a separate per-frame poll. Simulation can consume a polled input record on more than one tick.

`cars_step` resolves a player's controller, then passes the corresponding `PlayerInput` to car simulation. Weapon logic reads the current and previous records separately. The camera, physics, scoring and race rules stay part of the engine. Obtain state from the game rather than adding copies of these systems to the server.

The loopback build selects the simulation owner before the native race step. The host applies the second player's current controls, runs the original update and publishes the resulting state. The client renders both local vehicles and the shared viewport from the newest accepted frame. It skips local race physics, updates local presentation objects and returns input and acknowledgements. A spawn counter changes both pose buffers together. A new round or match uses the native setup and scoreboard paths. The test runner reads the two processes independently and correlates samples by network round and host tick. See [NETPLAY_ARCHITECTURE.md](NETPLAY_ARCHITECTURE.md).
