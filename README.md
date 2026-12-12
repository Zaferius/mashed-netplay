<div align="center">
  <h1>Mashed Netplay</h1>
  <p><strong>Private multiplayer for Mashed: Fully Loaded on Windows.</strong></p>
  <p>Set up a room in the game, invite friends and race with the original shared camera.</p>
  <p><a href="../../releases">Source preview</a> · <a href="docs/RELEASE.md#build-the-windows-installer">Windows build guide</a> · <a href="docs/MANUAL_TESTING.md#native-online-entry">Playtest guide</a></p>
</div>

## Pick your build

| Build | Drivers | Lobby |
| --- | --- | --- |
| **v18** | 2 | Two-driver Standard Play |
| **v19** | 3 or 4 | Group Standard Play with a seat for each driver |

Everyone in a room uses the same build. The lobby shows each player's vehicle, readiness and original red, blue, green or gold seat icon. The room keeps those colours in the race.

The [GitHub preview](../../releases) provides the source archive. Build the Windows installer with the [release guide](docs/RELEASE.md#build-the-windows-installer). Play requires a compatible PC copy of **Mashed: Fully Loaded** and the Microsoft Visual C++ 2015–2022 Redistributable **x86**.

## From invite to race

1. Launch `MFLng.netplay.exe` and open **Online Multiplayer**.
2. The host selects **Host Room**, sets the driver count and creates the room. Use **Copy Invitation** to share the code privately.
3. Guests use **Join Local Host** for a test on one PC or **Join Room** for a LAN invitation. Everyone picks a vehicle and guests select **Set Ready**.
4. The host selects **Start Race** and guests select **Launch Race**. Complete **Standard Play** in the new race windows, then use **Return to Lobby** on the host for the next race.

Guests can reconnect to a reserved seat or release it with **Leave Room**. **Close Room** returns the host to Online Multiplayer. For a one-PC test, use separate compatible game folders for each process. [Manual playtest](docs/MANUAL_TESTING.md#native-online-entry)

## What the preview has verified

| Check | Coverage |
| --- | --- |
| Races | Two, three and four independent game processes finished races on one PC with automated inputs. |
| Lobby | Password-protected entry, vehicle and ready states, launch, reconnect, leave, close and reopen passed. |
| Installer | Both Windows variants passed 12 install and uninstall checks on separate game copies. |
| Independent networks | Human play across separate PCs, LAN and internet connections remains open. |

The host game simulates the race. MashedServer forwards the private room's traffic over direct UDP QUIC. The guest games apply host snapshots and render locally.

```mermaid
flowchart LR
    HostGame["Host game"] <--> HostRoom["Host room server"]
    HostRoom <-->|Private QUIC| GuestRoom["Guest room client"]
    GuestRoom <--> GuestGame["Guest game"]
```

[Detailed test results](docs/TEST_RESULTS.md) · [Network requirements](docs/INTERNET_CONNECTIVITY.md) · [Technical architecture](docs/NETPLAY_ARCHITECTURE.md)

## Build and contribute

Start with the [Windows build guide](docs/RELEASE.md#build-the-windows-installer) and [roadmap](ROADMAP.md). When reporting a problem, include the build, driver count, track, connection type and the step where it failed. Keep invitations, passwords and reconnect keys private.

Mashed Netplay builds on [MFL-recomp](https://github.com/mashed-reverse-engineering/MFL-recomp/tree/624e5259adab7444f14e87f1c4bd0eafb92bc8fb). The project uses the game files from your own installation. Game assets and the stock executable are supplied by that installation. See the [upstream legal notes](docs/LEGAL.md) and [third-party notices](third_party/LICENSES).
