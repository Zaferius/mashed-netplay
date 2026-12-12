# Private room server

One Windows x64 process owns one room. The same program in join mode connects one guest. The owner can run the x86 host game on the same PC. There is no backend service. The game selects its role explicitly and remains responsible for all physics, RNG, race rules, rendering and results.

## Transport decision

The standalone process terminates QUIC and forwards validated messages through a connected loopback UDP socket. The alternative of managing a network listener embedded in the game via IPC would move public packet parsing, TLS and room lifetime into the x86 game and couple them to menu transitions. The bridge costs an extra local hop. It isolates the public transport, keeps credentials out of the game, and lets the room survive game exit. A local process with access to the same Windows account is trusted. Loopback UDP alone provides no protection from a malicious local process.

The optional MFL_NETPLAY_BRIDGE_PORT changes the DLL peer only. The original logical ports, keyboard routing, direct tests, gameplay epochs and game validation remain. The owner sends setup before state. Only slot 2 may return matching setup acknowledgements and control frames. A room has 2–4 members including the owner. The v18 simulation has two human drivers. Members 3 and 4 cannot inject controls or start a third driver. Ready and vehicle fields are lobby preferences.

A connection loss reserves the slot for 12 seconds after detection. A private in-memory reconnect key restores the same bridge session. Delayed disconnect callbacks cannot remove a replacement connection. A clean departure frees a lobby seat. Slot 2 stays protected during an active race even after reservation expiry. Rejoining a running race requires the original live game and bridge. Use reset only after closing both games. Stop closes connections and releases sockets without terminating the user's game.

## Operator interface

Interactive host and join read names, a hidden invitation on join and optional hidden password. Only the operator sees invitation output. In --pipe mode the first line is private JSON (name, room, invite, password as applicable), followed by bounded line commands and JSON replies. Never capture the private stream in diagnostics. The pipe-mode stderr event stream contains time_ms, event, slot and protocol. Interactive prompts also use stderr. The game inherits neither control pipes nor test driver variables.

See [wire format](NETWORK_PROTOCOL.md), [manual scenarios](MANUAL_TESTING.md) and [setup](BUILD_INSTRUCTIONS.md#private-room-console).

## Managed lobby

Start the owner with `--lobby` to require an explicit plan and the active guest's readiness. The managed lobby capability is optional in the admission response. The direct and original room paths remain compatible. In managed mode `players` is a read-only query. A readiness update carries the observed settings revision. Reconfiguration invalidates readiness and an armed match freezes the configuration. The owner is the only process that can configure, begin and finish.

The host resolves the configured index in the installed game's Standard Play table and applies options through the existing pre-load setup hook. The owner process forwards the host's setup only when it matches the frozen plan. The passive game loads and validates the native setup as before. After both games close, finish clears the gameplay epoch and keeps authenticated connections and their seat assignments. The next match has a new sequence number and fresh game processes. Same-course in-game rematches still use the original results flow.

## Current v19 rooms and the native lobby

Use the existing v18 game and DLL for a two-driver room. A group room uses a v19 game and DLL for every participating driver. The server fans out the original host's frames and authenticates each guest input by seat. It checks setup acknowledgements and accepts gameplay data only in the armed match. Every remote drive record and acknowledgement has independent state in the host game.

The in-game lobby opens a hidden server process using inheritable anonymous pipes. The console and Windows Forms interfaces remain available. The private pipe serializes bounded display fields for the native menu and accepts the existing room commands. The two UI modes open the same rooms. See [Group Racing](GROUP_RACING.md).
