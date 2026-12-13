# Private room server

One Windows x64 process owns one room. The same program in join mode connects one guest. The owner can run the x86 host game on the same PC. There is no backend service. The game selects its role explicitly and remains responsible for all physics, RNG, race rules, rendering and results.

## Transport decision

The standalone process terminates QUIC and forwards validated messages through a connected loopback UDP socket. The alternative of managing a network listener embedded in the game via IPC would move public packet parsing, TLS and room lifetime into the x86 game and couple them to menu transitions. The bridge costs an extra local hop. It isolates the public transport, keeps credentials out of the game, and lets the room survive game exit. A local process with access to the same Windows account is trusted. Loopback UDP alone provides no protection from a malicious local process.

The optional MFL_NETPLAY_BRIDGE_PORT changes the DLL peer only. The original logical ports, keyboard routing, direct tests, gameplay epochs and game validation remain. The owner sends setup before state. The v18 compatibility simulation has two active drivers. Only its assigned guest may return setup acknowledgements and controls. The current flexible rooms use the group layout described below.

A connection loss reserves the slot for 12 seconds after detection. A private in-memory reconnect key restores the same bridge session. Delayed disconnect callbacks cannot remove a replacement connection. A clean departure frees a lobby seat. The active race retains its frozen driver assignments even after a lobby reservation expires. Rejoining a running race requires the original live game and bridge. Use reset only after closing both games. Stop closes connections and releases sockets without terminating the user's game.

## Operator interface

Interactive host and join read names, a hidden invitation on join and optional hidden password. Only the operator sees invitation output. In --pipe mode the first line is private JSON (name, room, invite, password as applicable), followed by bounded line commands and JSON replies. Never capture the private stream in diagnostics. The pipe-mode stderr event stream contains time_ms, event, slot and protocol. Interactive prompts also use stderr. The game inherits neither control pipes nor test driver variables.

See [wire format](NETWORK_PROTOCOL.md), [manual scenarios](MANUAL_TESTING.md) and [setup](BUILD_INSTRUCTIONS.md#private-room-console).

## Managed console lobby

Start the owner with `--lobby` to require an explicit plan and the active guest's readiness. The managed lobby capability is optional in the admission response. The direct and original room paths remain compatible. In managed mode `players` is a read-only query. A readiness update carries the observed settings revision. Reconfiguration invalidates readiness and an armed match freezes the configuration. The owner is the only process that can configure, begin and finish.

The host resolves the configured index in the installed game's Standard Play table and applies options through the existing pre-load setup hook. The owner process forwards the host's setup only when it matches the frozen plan. The passive game loads and validates the native setup as before. After both games close, finish clears the gameplay epoch and keeps authenticated connections and their seat assignments. The next match has a new sequence number and fresh game processes. Same-course in-game rematches still use the original results flow.

## Current flexible rooms and the native lobby

The installer uses game wire 25 for two, three and four active drivers. The host freezes the connected roster and settings at the start. A flexible room maps persistent room seats to contiguous race slots. The server checks acknowledgements and gameplay datagrams against the armed match and the authenticated slot. The host game tracks remote controls and acknowledgements independently for each driver. The direct v18 game and bridge remain available for compatibility tests.

The native lobby starts a hidden helper on private inherited pipes. It sends bounded menu state and receives host and guest room commands. The native start command loads the race in each current game window and the room survives normal completion or cancellation. The console and Windows Forms interfaces remain available. [Group Racing](GROUP_RACING.md)

Native hosting listens on eligible local IPv4 interfaces for discovery. Listed open rooms connect directly and locked listings ask for the password. The admission marker from discovery is scoped to the LAN path. Private invitation handling remains available for separately configured rooms. [Network protocol](NETWORK_PROTOCOL.md#native-room-discovery)
