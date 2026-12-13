<div align="center">
  <h1>Mashed Netplay</h1>
  <p><strong>Private multiplayer for Mashed: Fully Loaded on Windows.</strong></p>
  <p>A community fork of <a href="https://github.com/mashed-reverse-engineering/MFL-recomp">MFL-recomp</a>.</p>
  <p>Host or join a room in the game and race with the original shared camera.</p>
  <p><a href="https://github.com/Zaferius/mashed-netplay/releases/tag/netplay-v0.1.0-windows-preview">Windows preview</a> · <a href="docs/RELEASE.md#build-the-windows-installer">Windows build guide</a> · <a href="docs/MANUAL_TESTING.md#native-online-entry">Playtest guide</a></p>
</div>

## Mashed Netplay 0.1.0 Preview

The unified Windows preview supports private races for two to four drivers. Use the same build on every PC. Current local builds use game wire 25. Download the Windows setup from GitHub Releases. The release also includes the matching source and SHA-256 checksums. Build it using the [Windows build guide](docs/RELEASE.md#build-the-windows-installer). Play requires a compatible PC copy of **Mashed: Fully Loaded** and the Microsoft Visual C++ 2015–2022 Redistributable **x86**. [Download MashedNetplaySetup.exe](https://github.com/Zaferius/mashed-netplay/releases/download/netplay-v0.1.0-windows-preview/MashedNetplaySetup.exe) · [Preview release notes](docs/RELEASE_NOTES.md)

## Host, join and race

1. Launch `MFLng.netplay.exe` and choose **Multiplayer → Online Multiplayer**. Choose **Local Multiplayer** for the original local play modes.
2. The host selects **Host Room**, enters their name and room name, optionally sets a password and creates the room. The room is available on the local network and supported virtual LANs such as Hamachi and Radmin VPN.
3. Select an open room from **Available Rooms** to join immediately. A locked listing prompts for the password without asking for the host's IP. If a room is missing from the list, choose **Join Room** and enter the host's IPv4 on your shared network. To join another window on the same PC, choose **Join Local Host**.
4. Choose an available colour icon and review the track, car model and weapons in **Race Options**. Connected guests choose **Set Ready**. Once there are at least two drivers and every connected guest is ready, the host selects **Start Race**. The race loads in everyone's existing window.
5. Finish the race or have the host cancel back to the room. Guests can **Disconnect** and **Reconnect** to their seats, or choose **Leave Room**. The host uses **Close Room** to end the session.

For keyboard entry, highlight a field with the arrow keys and press Enter to edit. Press Enter again to save, or Escape to cancel. Room fields also accept mouse input. [Manual playtest](docs/MANUAL_TESTING.md#native-online-entry)

## Verification

| Area | Coverage |
| --- | --- |
| Lobby and race flow | Native processes on one Windows PC passed keyboard, room-list, join, ready, start, cancel and return checks. Two windows from one installation were tested. |
| Group racing | Automated inputs verified two-, three- and four-driver races on one PC. Three- and four-driver airstrike tests covered shots by hosts and guests. |
| Setup and compatibility | The release candidate passed 26 installer checks on disposable copies. The separate v18 developer build passed the direct mortar fixture. Offline Standard Play reached standings. |
| Separate machines | The project owner reported a successful two-PC LAN session on an earlier preview. The current build still needs human testing across separate VPN or internet connections, broader track and weapon coverage, and a clean Windows install. |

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

Zafar maintains Mashed Netplay on top of the MFL-recomp team’s reconstructed engine and Windows runtime. The [GitHub fork](https://github.com/Zaferius/mashed-netplay) retains the upstream history. Players supply their own compatible installation, including the stock executable and game assets. [Credits](CREDITS.md) · [Upstream legal notes](docs/LEGAL.md) · [Third-party notices](third_party/LICENSES).
