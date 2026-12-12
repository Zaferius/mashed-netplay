# Mashed Netplay patch preview

This preview includes v18 for two drivers and v19 for three or four drivers. Everyone in a race needs the same version. Both versions use the same MashedServer.exe.

GitHub Releases provides a source archive. Use the build steps below to produce a Windows installer for your own game copy.

Use this development preview with a legally obtained, compatible Mashed: Fully Loaded PC installation. The installer checks the installed MFL.exe hash and the presence of the original asset directories. It adds portable community files alongside the original installation. It never overwrites a file with different contents. The standalone installer uninstall action removes its own unchanged files and keeps modified or preexisting files. Saves, settings and per-user netplay profiles stay in place.

Run MashedNetplaySetup.exe, choose Install, select v18 or v19 and select the game folder. The selected game and its matching race-link DLL use the same filenames in both versions. Use separate compatible game folders to keep both installed. To switch versions in one folder, uninstall the installed version first. For an older preview, uninstall with its original setup program.

Setup requests Windows administrator approval when a protected folder denies access. Open MFLng.netplay.exe and choose Online Multiplayer to host or join. For v18, MashedRooms.exe is also available to manage a two-driver room. The management window uses the built-in .NET Framework on supported Windows 10/11 systems. The game uses the same x86 Visual C++ Redistributable prerequisite as the upstream MFLng build.

Keep invitations and passwords private. Use loopback for multiple games on one PC, or use your approved LAN or Internet interface. Read the networking diagnostics before sharing an external invitation. An external candidate needs a verified connection from an independent network.

## Build the Windows installer

Use the Windows x86 MSVC build tools and MSYS2 MINGW32 packages listed in [build instructions](BUILD_INSTRUCTIONS.md). Install Windows Python 3 and the stable Rust toolchain with the `x86_64-pc-windows-msvc` target. Keep the checkout path free of spaces. Set `MFL_MSYS2` to the MSYS2 installation root if it is outside the default sibling `tools/msys64` directory.

Extract `MFLng-r20261130-0428-624e525.zip` from the pinned upstream release into a folder named `mflng-runtime` beside this checkout. The packager verifies the runtime DLLs against the hashes in `tools/netplay/package_netplay.py`. [Pinned MFLng release](https://github.com/mashed-reverse-engineering/MFL-recomp/releases/tag/r20261130-0428-624e525)

Run in PowerShell from the checkout. Each game build has its own bridge. Both versions share the room server and Windows room manager.

```powershell
$env:MFL_RW_DLL = (Resolve-Path ../mflng-runtime/mflrw.dll).Path
.\tools\build_baseline_windows.cmd netplay
.\tools\build_baseline_windows.cmd netplay-group
.\tools\netplay\build-room.ps1 -OutputDirectory ../build-baseline/native-lobby-server
.\tools\netplay\build-room-ui.ps1 -OutputDirectory ../build-baseline/phase9
.\tools\netplay\build-netplay-installer.ps1 -GameBuild ../build-baseline/netplay -GroupGameBuild ../build-baseline/netplay-group -ServerBuild ../build-baseline/native-lobby-server -UiBuild ../build-baseline/phase9 -Runtime ../mflng-runtime -OutputDirectory ../build-baseline/installer-lobby-preview
```

The build writes `MashedNetplaySetup.exe` and a payload checksum list to `../build-baseline/installer-lobby-preview`. Its explicit allowlist covers the two community game builds, matching bridges, room tools, runtime DLLs and notices. The game reads the original assets and executable from your compatible installation.

Test installation and removal separately for each version on disposable compatible copies. Pass the installer, generated payload ZIP, a pristine compatible fixture, a new lab directory and a fresh JSON path to `tools/netplay/check_netplay_installer.py`, with `--variant v18` or `--variant v19`. The installer CLI takes `--install-v18`, `--install-v19` or `--uninstall` followed by the game directory. Close the game and server before uninstalling. The local build is unsigned. Before distributing the binary, verify redistribution rights and corresponding source obligations, test on a clean Windows host, and complete the human and Internet acceptance matrix.

[MFL-recomp runtime source and release information](https://github.com/mashed-reverse-engineering/MFL-recomp).
