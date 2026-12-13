# Network protocol

The current installer uses private room transport v1 with flexible game wire 25. The direct developer build retains wire 18. The first section records the earlier single-sender developer input experiment.

## Single-sender loopback experiment

The Windows developer experiment is for one sender on IPv4 loopback. The receiver binds to 127.0.0.1 with exclusive ownership and polls without blocking. An active peer is identified by its source port and nonzero session number. A different sender may take over after expiration. Old and duplicate sequence numbers within a session are rejected with wrapping 32-bit arithmetic. A sample expires at 250 ms and becomes neutral. The receiver checks the sender's Windows tick and bounds the number of packets it processes per poll.

| Byte offset | Payload |
| --- | --- |
| 0–3 | ASCII `MFLI` |
| 4 | Version 1 |
| 5 | Button mask: fire 1, drop 2, taunt 4 |
| 6–7 | Reserved zero bytes |
| 8–11 | Nonzero 32-bit session number |
| 12–15 | 32-bit sequence |
| 16–19 | Sender's Windows GetTickCount value |
| 20–21 | Signed steering, −255 to 255 |
| 22–23 | Unsigned throttle and brake |

Multibyte fields use network byte order. The receiver validates exact packet size, magic, version, reserved fields, buttons, session, axis range and timing. The sender's 20 Hz sample rate and the 250 ms timeout are developer test values. This protocol depends on both processes sharing the Windows clock.

## Two-game loopback protocol, version 18

The race build loads `mfl_race_link_v18` from the local DLL. It uses a different protocol from the single-sender input experiment above. Both games bind exclusively to separate local ports. The header contains a four-byte message tag and three 32-bit values for the session, sequence and sender time. Multibyte fields use network order. Game objects and pointers stay local.

| Tag | Direction | Payload and total datagram limit |
| --- | --- | --- |
| MFPI / MFAI | Host offer / client echo | 28 bytes with course, mode, rules and two vehicle and colour choices |
| MFCI | Client to host | 32 bytes with round, player input and result or exit acknowledgement |
| MFSI | Host to client | 540 to 1,440 bytes with the authoritative frame, camera, result and active masks |
| MFOI / MFMI | Host to client | Oil up to 928 bytes and mortar flight up to 1,120 bytes |
| MFRI / MFDI | Host to client | Rocket up to 392 bytes and dropped models up to 928 bytes |
| MFXI | Host to client | Up to 16 recent events in 1,312 bytes |

The passive game accepts only pages for the current course, session and round, bounded by the main frame sequence, tick and expiry window. Repeated event serials are ignored during replay. The test suite checks malformed lengths, masks, states, floating point values and ordering. See [race synchronization](NETPLAY_ARCHITECTURE.md) for the individual layouts and retries. The same-machine clock, session identifiers and datagram sizes are specific to the local experiment. They do not establish authentication or path MTU safety for Internet traffic.

## Private room transport v1

The MFL1. invitation carries base64url JSON with version, literal endpoint, 128-bit random room ID, 256-bit random bearer token, lock bit and an ephemeral DER certificate. Share it over a trusted private channel. The password travels separately. The guest trusts the invitation certificate for room.mashed.invalid, without DNS or a central directory. QUIC uses TLS 1.3. The initial bidirectional stream carries at most 1024 bytes of JSON. The room transport version and expected game wire must match. The group build expects wire 25 and the separate legacy lane uses wire 18. A successful response binds the connection to a slot and returns a private 256-bit reconnect credential.

The listener uses address retry, 12 concurrent handshakes, a six-second admission deadline, global and per-IP token buckets (32/s and 6/s, bursts 40 and 18), four concurrent bidirectional streams per peer and bounded receive windows. Lobby requests are limited to 128 bytes, 4/s with burst 8. Guest datagrams are limited to 180/s with burst 90. Malformed or wrong-direction traffic is dropped. Repeated violations can close the connection.

A QUIC datagram starts with version 1 and zero-based chunk index (one byte each), original length (u16) and message ID (u32), both big endian. Messages use one or two chunks of up to 1000 bytes. The room bounds each complete message at 1440 bytes for v18 and 1960 bytes for group wire 25. The receiver caches at most 16 partial messages for 125 ms. It translates Windows uptime to local time using the lowest observed offset on this connection and rejects excessive delay. This does not measure absolute one-way latency. The game's existing semantic checks remain in force.

## Group gameplay wire 25

Flexible rooms use the group wire for two to four active drivers. At race start the server freezes live room members and maps their durable seats to dense race slots. The server verifies each guest's setup acknowledgement and control tag against its assigned slot. The host tracks sequence, clock freshness and controls independently per driver.

| Tag | Direction | Payload |
| --- | --- | --- |
| `MFPJ` / `MFAJ` | Host offer / guest echo | 32 and 33 bytes with driver count and four vehicle and colour fields. The guest adds its race slot tag. |
| `MFCJ` | Guest to host | 33 bytes with controls, acknowledgements and slot tag. Offsets 16 and 17 encode aim X and Y with bias 127. The remaining two bytes of that word hold biased steering. |
| `MFSJ` | Host to guest | Authoritative frame with four padded driver records. The minimum size is 956 bytes. Optional pickup, hazard and equipped-model fields follow. |
| `MFAS` | Host to guest | 288-byte airstrike page with a 32-byte header and four 64-byte records containing flags, cursor position, hover and missile pose. |

The host waits for the active guests' setup and round acknowledgements before releasing the countdown. A guest renders the host's airstrike state. The host applies damage. The direct v18 byte format is preserved.

## Native room discovery

The native browser queries IPv4 UDP port 35784 on eligible LAN and VPN interfaces. Typed IPv4 uses a directed lookup to that same port. A reply supplies the separate QUIC endpoint, certificate and LAN-only admission marker. Selecting a list entry uses the stored connection details. Password checks apply to locked rooms. The host checks the receiving local address and the peer subnet. The console and companion workflows can still use private invitations for separately configured rooms. [Connectivity and acceptance](INTERNET_CONNECTIVITY.md)
