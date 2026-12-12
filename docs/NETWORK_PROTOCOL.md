# Network protocol

The implemented Windows developer protocol is for one sender on IPv4 loopback. The receiver binds to 127.0.0.1 with exclusive ownership and polls without blocking. An active peer is identified by its source port and nonzero session number. A different sender may take over after expiration. Old and duplicate sequence numbers within a session are rejected with wrapping 32-bit arithmetic. A sample expires at 250 ms and becomes neutral. The receiver checks the sender's Windows tick and bounds the number of packets it processes per poll.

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

The full online protocol will add peer authentication, slots, session negotiation, reliable race control, sequence handling, rate limiting and explicit snapshot layouts. Choose transport and gameplay update rates after measuring the engine and testing delay and loss.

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

The MFL1. invitation carries base64url JSON with version, literal endpoint, 128-bit random room ID, 256-bit random bearer token, lock bit and an ephemeral DER certificate. Share it over a trusted private channel. The password travels separately. The guest trusts the invitation certificate for room.mashed.invalid, without DNS or a central directory. QUIC uses TLS 1.3. The initial bidirectional stream carries at most 1024 bytes of JSON. Both protocol 1 and game wire 18 must match. A successful response binds the connection to a slot and returns a private 256-bit reconnect credential.

The listener uses address retry, 12 concurrent handshakes, a six-second admission deadline, global and per-IP token buckets (32/s and 6/s, bursts 40 and 18), four concurrent bidirectional streams per peer and bounded receive windows. Lobby requests are limited to 128 bytes, 4/s with burst 8. Guest datagrams are limited to 180/s with burst 90. Malformed or wrong-direction traffic is dropped. Repeated violations can close the connection.

A QUIC datagram starts with version 1 and zero-based chunk index (one byte each), original length (u16) and message ID (u32), both big endian. The 16–1440 byte v18 message uses one or two chunks of up to 1000 bytes. The receiver caches at most 16 partial messages for 125 ms. It translates Windows uptime to local time using the lowest observed offset on this connection and rejects excessive delay. This does not measure absolute one-way latency. The game's existing semantic checks remain in force.

## Group gameplay wire v19

A group invitation adds `drivers` with value 3 or 4. Legacy invitations omit the field and use v18. QUIC admission validates the expected gameplay wire and server protocol. Slots 2 through the configured driver count participate in the race. Every v19 client setup acknowledgement and controls datagram is tagged with its one-based driver seat. The server compares the tag to the admitted QUIC connection. The host tracks sequence, clock freshness and controls independently per seat.

Group setup uses `MFPJ` and `MFAJ` with 32 and 33 bytes respectively. The first payload byte is the driver count. Four vehicle IDs precede four distinct active colours. The unused fourth seat is zero in a three-driver setup. Input uses `MFCJ` at 33 bytes. The host frame uses `MFSJ` with four padded car, body, score, inventory and motion records. The fixed header and frame base total 844 bytes. Existing optional pickup, hazard and equipped-model sections follow. The room permits up to 1848 bytes and the existing two-part transport reassembly remains bounded. The effect datagram tags and gameplay v18 byte format are preserved.

Each group guest must acknowledge the selected setup and new round before the host unpauses its countdown. Result and exit acknowledgement are also tracked per driver. A disconnected driver's input becomes neutral when its last accepted sample expires. The room retains the established reconnect window.
