<div align="center">
  <img src="docs/images/readme-cover.jpg" alt="Mashed race cars driving away from an explosion." width="100%">
  <h1>Mashed Netplay</h1>
  <p><strong>Private races for two to four drivers in Mashed: Fully Loaded on Windows.</strong></p>
  <p>A community fork of <a href="https://github.com/mashed-reverse-engineering/MFL-recomp">MFL-recomp</a>.</p>
  <p><a href="https://github.com/Zaferius/mashed-netplay/releases/latest/download/MashedNetplaySetup.exe"><strong>Download Windows Setup</strong></a> · <a href="https://github.com/Zaferius/mashed-netplay/releases/latest">Windows release</a> · <a href="#in-game-lobby">Screenshots</a> · <a href="#credits">Credits</a></p>
</div>

## In-game lobby

![A three-driver online room showing Ember, Slipstream and Apex, with one open slot and the host's track, car and weapon choices](assets/netplay/online-lobby.png)

| Available rooms | Race options |
| --- | --- |
| [![The room browser showing an open Quarry Night room and the host and join buttons](assets/netplay/available-rooms.png)](assets/netplay/available-rooms.png) | [![The host's Race Options screen with a track preview, car model and weapon icons](assets/netplay/race-options.png)](assets/netplay/race-options.png) |
| Join a listed room or enter the host's IPv4. | Preview the host's track, car and weapons before you ready up. |

## Install and play

1. Start with a compatible PC copy of **Mashed: Fully Loaded** and the Microsoft Visual C++ v14 Redistributable **x86**. Setup already includes the MFL-recomp runtime.
2. Run `MashedNetplaySetup.exe` and select the folder containing `MFL.exe`. All players should use the same Netplay release.
3. Open `MFLng.netplay.exe` and choose **Multiplayer → Online Multiplayer**. Select **Host Room** or pick a room under **Available Rooms**. A locked room prompts for its password.
4. Each guest picks a colour and selects **Set Ready**. The host can start with at least two connected drivers. The race opens in everyone's current game window.

Use **Join Room** to type the host's IPv4 on your shared LAN, Hamachi or Radmin VPN network. **Join Local Host** connects to another game window on the same PC. Choose **Local Multiplayer** for the original local modes. [Player guide](docs/RELEASE_NOTES.md) · [Connection guide](docs/INTERNET_CONNECTIVITY.md)

## Compatibility and testing

Version 0.1.3 fixes the guest camera on the Point Winner screen. Automated two-, three- and four-driver tests verified matching framing, including when guests in slots 2, 3 and 4 won. [Camera test results](docs/TEST_RESULTS.md#point-winner-camera)

Two-, three- and four-driver automated races, local Hamachi and Radmin adapter paths, and 26 installer checks passed on one Windows PC. Testing across independent internet connections and on a clean Windows machine is still open. [Test results](docs/TEST_RESULTS.md#first-release-candidate)

## Build and contribute

The host game simulates the race and MashedServer forwards validated room traffic over QUIC. Guest games apply the host's snapshots and render locally. When reporting a problem, include the build, track, player count and connection type. [Build guide](docs/RELEASE.md#build-the-windows-installer) · [Architecture](docs/NETPLAY_ARCHITECTURE.md) · [Issues](https://github.com/Zaferius/mashed-netplay/issues)

## Credits

Special thanks to **SciLor and the MFL-recomp contributors** for reconstructing and maintaining the PC engine and Windows runtime that Mashed Netplay builds on, and for supporting the fork and its Windows release. **Zafer (Zaferius)** maintains the online rooms, synchronized races and Windows setup. [SciLor](https://github.com/SciLor) · [MFL-recomp upstream](https://github.com/mashed-reverse-engineering/MFL-recomp) · [Full credits](CREDITS.md)
