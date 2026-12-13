# Mashed Netplay 0.1.0 Preview release guide

This preview installs one game build for private rooms with two to four drivers. All players need the current setup. A room can start when at least two people are connected and each connected guest selects **Set Ready**.

The Windows preview uses game wire 25. GitHub Releases provides the installer, source and SHA-256 checksums. The package contents and verification are recorded in the [release audit](RELEASE_AUDIT.md). [GitHub release](https://github.com/Zaferius/mashed-netplay/releases/tag/netplay-v0.1.0-windows-preview) · [Player release notes](RELEASE_NOTES.md)

Use this development preview with a legally obtained, compatible Mashed: Fully Loaded PC installation. The installer checks the installed MFL.exe hash and the presence of the original asset directories. It adds portable community files alongside the original installation. It never overwrites a file with different contents. The standalone installer uninstall action removes its own unchanged files and keeps modified or preexisting files. Saves, settings and per-user netplay profiles stay in place.

Run `MashedNetplaySetup.exe`, select the game folder and use **Install** or **Uninstall**. The original 0.1.0 Windows preview uses **Yes** to install and **No** to uninstall. Close all Netplay game windows and the room tool before removal. If the installer reports a file in use, close its application and select Retry. Earlier previews with path-only receipts may require the setup program that originally installed them.

New installations record the SHA-256 of each added file. A newer setup can use those records to remove an earlier installation while preserving files changed after installation. Path-only records from older previews still require their original setup if the packaged files differ. An incomplete removal reports the retained files and keeps the installation record until they are resolved.

Setup requests Windows administrator approval when a protected folder denies access. Open MFLng.netplay.exe and choose Multiplayer → Online Multiplayer to host or join. Multiplayer → Local Multiplayer opens the original local play menu. MashedRooms.exe can also manage a room. The management window uses the built-in .NET Framework on supported Windows 10/11 systems. The game uses the same x86 Visual C++ Redistributable prerequisite as the upstream MFLng build.

The host selects **Start Race** after each connected guest selects **Set Ready**. The race starts in each participant's open game window. On one PC, open two windows from the same installation and select **Join Local Host** in the second window. Press Escape during loading or the first countdown to cancel back to the room. The room shows the selected track, car model and weapon set. The host changes them under **Race Options** and guests can view the same settings. Select your seat or **Choose Colour** to pick an available icon. The room keeps that colour when you reconnect and uses it in the race.

**Available Rooms** appears when you open Online Multiplayer. Choose **Host Room** and create the room. It accepts local connections automatically, including supported virtual LANs such as Hamachi and Radmin VPN. A guest can select an open listing to join immediately. A locked listing requests the password without an IPv4 field. For a room that is missing from the list, choose **Join Room** and enter the host's IPv4 address from the shared LAN or VPN. **Join Local Host** connects to a room on the same computer. Press Enter once to open a highlighted text field and again to save it. Escape cancels editing.

Share room passwords privately. The standalone server documents [operator-managed Internet hosting](INTERNET_CONNECTIVITY.md) separately.

## Fork and release refs

The publishing repository is [Zaferius/mashed-netplay](https://github.com/Zaferius/mashed-netplay), a GitHub fork of [MFL-recomp](https://github.com/mashed-reverse-engineering/MFL-recomp). This checkout uses `origin` for MFL-recomp and `github` for the fork. Keep `master` on the fork as the upstream reference. Keep multiplayer changes on `netplay` and use the local `release/netplay-0.1.0-preview` branch for the candidate. The candidate branch carries the release source on top of the existing public preview, so the fork can advance from its current public commit. The development branch retains the detailed history and local lab handoff. The public tag is `netplay-v0.1.0-windows-preview`.

The MFL-recomp maintainer granted Mashed Netplay permission to modify, compile and publicly redistribute MFL-recomp through GitHub Releases, including the modified executables, required runtime DLLs and the custom Windows installer. The permission covers future releases while Mashed Netplay credits MFL-recomp, remains a GitHub fork and excludes original copyrighted game files. [Upstream request](https://github.com/mashed-reverse-engineering/MFL-recomp/issues/4)

## Build the Windows installer

Use the Windows x86 MSVC build tools and MSYS2 MINGW32 packages listed in [build instructions](BUILD_INSTRUCTIONS.md). Install Windows Python 3 and the stable Rust toolchain with the `x86_64-pc-windows-msvc` target. Keep the checkout path free of spaces. Set `MFL_MSYS2` to the MSYS2 installation root if it is outside the default sibling `tools/msys64` directory.

Extract `MFLng-r20261130-0428-624e525.zip` from the pinned upstream release into a folder named `mflng-runtime` beside this checkout. The packager verifies the runtime DLLs against the hashes in `tools/netplay/package_netplay.py`. [Pinned MFLng release](https://github.com/mashed-reverse-engineering/MFL-recomp/releases/tag/r20261130-0428-624e525)

Run in PowerShell from the checkout. The installer uses the flexible-room game build and its matching bridge.

```powershell
$env:MFL_RW_DLL = (Resolve-Path ../mflng-runtime/mflrw.dll).Path
.\tools\build_baseline_windows.cmd netplay-group
.\tools\netplay\build-room.ps1 -OutputDirectory ../build-baseline/airstrike-server
.\tools\netplay\build-room-ui.ps1 -OutputDirectory ../build-baseline/airstrike-ui
.\tools\netplay\build-netplay-installer.ps1 -GroupGameBuild ../build-baseline/netplay-group -ServerBuild ../build-baseline/airstrike-server -UiBuild ../build-baseline/airstrike-ui -Runtime ../mflng-runtime -OutputDirectory ../build-baseline/release-netplay-0.1.0-preview/windows
```

The build writes `MashedNetplaySetup.exe`, the payload ZIP and a payload checksum list to `../build-baseline/release-netplay-0.1.0-preview/windows`. Its explicit allowlist covers the game build, matching bridge, room tools, the pinned runtime DLLs, credits, release notes and license notices. The game reads the original assets and executable from your compatible installation.

The setup built from this branch displays an optional local setup-wallpaper.jpg placed beside its executable. The release build embeds the README cover and the MFL-recomp application icon. Keep local wallpapers out of release assets.

Test installation and removal on disposable compatible copies. Pass the installer, generated payload ZIP, a pristine compatible fixture, a new lab directory and a fresh JSON path to `tools/netplay/check_netplay_installer.py`. Supply the earlier two-version setup with `--alternate-installer` to verify removal of both earlier versions. The installer CLI takes `--install` or `--uninstall` followed by the game directory. Close the game and server before uninstalling. The Windows build is unsigned. For new builds, follow the [release checklist](#release-checklist).

## Release checklist

1. Verify that the candidate descends from upstream `624e5259adab7444f14e87f1c4bd0eafb92bc8fb`. Check the source delta for original game files, profiles and lab folders.
2. Verify that setup embeds the audited ZIP and that its runtime hashes match the allowlist. Keep the installer test results with the exact setup hash.
3. Place the matching fork source, FFmpeg 7.1 source and build files, locked MPL-2.0 `attohttpc 0.30.1` crate source and SHA-256 checksums in `Third-Party-Source.zip`. Identify the exact matching fork commit in the public notes. [Contents and licenses](RELEASE_AUDIT.md)
4. Record the coverage of the [VPN playtest](INTERNET_CONNECTIVITY.md#hamachi-and-radmin-vpn-playtest) and clean Windows installation and removal. Independent-network and clean Windows acceptance are open for 0.1.0 Preview and are identified in the release notes.
5. Use the existing GitHub fork, preserve upstream credit and exclude original copyrighted game files. Keep the [player release notes](RELEASE_NOTES.md) and asset checksums with the build.

[MFL-recomp runtime source and release information](https://github.com/mashed-reverse-engineering/MFL-recomp) · [Binary redistribution request](https://github.com/mashed-reverse-engineering/MFL-recomp/issues/4)
