# Mashed Netplay 0.1.3 for Windows

A Windows multiplayer release from the Mashed Netplay fork of MFL-recomp. It supports private races for two to four drivers using gameplay wire 25. Use the same build on every PC.

## What changed in 0.1.3

The Point Winner camera now frames the winning car the same way on guest and host screens, including at different window sizes. The camera checks passed in automated two-, three- and four-driver matches on one PC, including guest wins in slots 2, 3 and 4. [Camera test results](TEST_RESULTS.md#point-winner-camera)

## Install

1. Start with a compatible PC installation of **Mashed: Fully Loaded** and the Microsoft Visual C++ 2015–2022 Redistributable **x86**. The setup uses the existing game executable and assets from your installation.
2. Close any Netplay game and room tool windows. If an earlier patch is installed, use its setup or the current setup to uninstall it first. Very early path-only receipts can require their original setup.
3. Launch `MashedNetplaySetup.exe` and select the game folder. Choose **Install** or **Uninstall** in the same window.
4. Run `MFLng.netplay.exe`. Choose **Multiplayer → Online Multiplayer** for private rooms or **Multiplayer → Local Multiplayer** for local play.

## Play over LAN or VPN

1. For LAN, connect both PCs to the same local network. Over the internet, join the same private Hamachi or Radmin VPN network first.
2. The host chooses **Host Room**, sets a room name and optionally a password, then selects **Create Room**.
3. The guest selects the room from **Available Rooms**. Open rooms join immediately. Locked rooms prompt for the password without asking for an address. If the room is missing from the list, choose **Join Room** and enter the host's IPv4 shown by the shared LAN or VPN. **Join Local Host** is for a second game window on the same PC.
4. Pick an available colour icon and confirm the track, car and weapons in **Race Options**. Every connected guest selects **Set Ready**. The host can use **Start Race** with at least two drivers. The race uses each player's current window.

Use arrow keys and Enter to open a text field. Press Enter again to save or Escape to cancel. In three- and four-driver races, eliminated drivers can use the original airstrike controls when **Airstrike markers** are on.

## Verification and feedback

This release has automated Windows coverage for local room discovery, direct IPv4 through both VPN adapters, password, readiness, repeated races, and host and guest airstrikes. Separate-network matches over each VPN and direct Internet hosting still need acceptance testing. Report the build, connection route, player count, course and steps to reproduce. Keep passwords and private network details out of public reports.

## Credits and licenses

Mashed Netplay builds on MFL-recomp and requires your own game files. See the installed `mflng/netplay-credits.md` and the licenses under `mflng/netplay-notices`. The FFmpeg libraries are dynamically linked. The notices identify their exact version, source and build configuration. [Mashed Netplay source and issue tracker](https://github.com/Zaferius/mashed-netplay) · [MFL-recomp](https://github.com/mashed-reverse-engineering/MFL-recomp)
