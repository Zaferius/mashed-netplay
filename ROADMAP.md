# Mashed Netplay roadmap

## Status on 2026-12-13

| Phase | Status | Evidence and remaining acceptance |
| --- | --- | --- |
| 1. Windows baseline | Development baseline accepted | Pinned x86 build and offline race exercised. Original stock executable faults at DirectSound startup on the lab machine. Manual stock comparison and two-human local play remain open. |
| 2. Input pipeline | Implemented | Native human slots, input binding, tick ordering and vehicle ownership traced and exercised. |
| 3. Remote input | Implemented and tested | Loopback supplied steering, throttle, braking and weapon input. Timeout returned remote input to neutral. |
| 4. Synchronization | Architecture selected and tested | The native game on the host remains authoritative. Trace comparison, snapshot replay and repeatable race fixtures support the decision. |
| 5. Two game processes | Automated acceptance passed | Dedicated v18 developer path remains buildable. Direct mortar and offline Standard Play passed separately on the current checkpoint. |
| 6. Private server | Implemented and tested on loopback | QUIC admission, guest roles, password, reconnect and multi-member forwarding exercised. Independent-network acceptance is part of phase 7. [Server architecture](docs/SERVER_ARCHITECTURE.md) |
| 7. LAN and internet | LAN implemented. Internet acceptance open. | Room discovery, direct IPv4 and same-PC joining passed on one machine. Earlier two-PC LAN play was user-reported. An approved STUN and UPnP probe completed with cleanup. Human VPN play across connections, direct Internet play and global IPv6 reachability still need verification. |
| 8. Lobby | Implemented and tested | A single room supports two to four connected drivers, readiness gating, persistent seats, colour choice and race settings. |
| 9. Windows room manager | Implemented and tested | Companion host start, launch, shutdown, socket release, private join, ready, reconnect and leave passed on one PC. |
| 10. In-game room and race | Implemented and tested | Native controls, list joining without IP entry, existing-window race, cancel and return, and three- and four-driver airstrikes passed their fixtures. Broader human and visual coverage remains open. |
| Windows release | Local preview verified | Unified game wire 25 setup passed 26 checks on disposable copies. Release preparation uses the existing GitHub fork and the distinct Mashed Netplay 0.1.0 Preview name. Clean Windows acceptance and explicit installer redistribution permission remain open. [Release guide](docs/RELEASE.md) |

## Windows gameplay baseline decision

The stock executable faults in its DirectSound startup path on the test machine. Use the pinned fixes build with the existing replacement audio backend as the integration baseline. The dedicated offline smoke build exercised the real Quick Battle menu, course load, moving race clock and standings. A manual stock versus rebuilt comparison and a two-human local race remain open. The separate two-player game smoke verified external UDP input, independent native control records, motion, neutral input after timeout and standings.

## Two-process synchronization decision

The concurrent trace covered 900 steps per process in a Standard Play fixture. Equal starting RNG conditions produced identical measured car state. Changing the seed in one process produced different car motion and collision-query counts at identical inputs and step timings. The connected loopback fixture now uses host-authoritative snapshots and the game's native shared viewport on the passive client. Both processes complete two consecutive matches, show the winner and advance to the native results menu with the same placements. The host confirms the rematch on the original course. The host now supplies initial race settings before the client loads. Two-player tests now cover vehicle state after course and car contacts, elimination and restoration on the following grid. Placed pickups follow the host through collection and return. Path-driven course models and their rotating parts follow the host on the two tested courses. The spline obstacles and rotating assembly used by Rouabout and Tierra N follow the host. The client follows the host’s equipped inventory and displays the primary mounted clump. Placed oil slicks use the native decal and shine on both peers. Mortar flight renders its model and smoke trail from host snapshots and submits the native launch sounds. Mortar detonations also replay the native smoke, flash, ground marker and sound from host events. The client draws rocket flight and its native ribbon and moves the flight voice. Both cars now carry angular motion and spawn counters. A controlled mid-race placement survives three missed snapshots. The host supplies the native shared viewport pose and lens. Rocket exhaust, sparks and the common explosion sound and decal now use host events. The passive game now also draws dropped mine and drum models. The native restart can preserve distant mines. Windowed games can share mapped driving controls on the same PC. The final build passed the 13-case loopback suite, with 9,360 common racing steps and zero observed state differences. The same two processes completed eight rounds, two results menus and a same-course rematch. See [the synchronization decision](docs/NETPLAY_ARCHITECTURE.md) and [test evidence and limits](docs/TEST_RESULTS.md).

## Next milestone

1. Run the current setup with two humans on separate PCs. Verify open and locked joins, readiness, repeated races, pause, cancel and host loss. Extend this to three and four drivers and retest the airstrike with physical controls.
2. Run the same scenario from independent internet connections using a shared Hamachi or Radmin VPN. Check both discovery and manual IPv4. Track an approved, independently routed direct Internet race as a separate acceptance gate.
3. Broaden guest visuals across courses and weapon variants, especially vehicles, effects and repeated standings. Install and uninstall on a clean Windows host.
4. Follow [upstream issue #4](https://github.com/mashed-reverse-engineering/MFL-recomp/issues/4) and finish redistribution and corresponding-source checks before a public Windows release.

EOS was discussed as a possible future transport. The current milestone uses existing LAN and VPN paths. [Manual test matrix](docs/MANUAL_TESTING.md#native-online-entry) · [Release audit](docs/RELEASE_AUDIT.md)
