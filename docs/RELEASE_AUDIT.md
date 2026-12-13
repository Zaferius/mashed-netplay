# Mashed Netplay 0.1.0 Preview audit

The first release candidate uses game wire 25 and the game and bridge from gameplay commit `a8df1ac`. It is staged locally at `../build-baseline/release-netplay-0.1.0-preview` from the checkout. The Windows setup is unsigned. The maintainer approved redistribution of the setup and its required MFL-recomp components under the [recorded terms](RELEASE.md#fork-and-release-refs). [Release checklist](RELEASE.md#release-checklist)

## Files and provenance

| Local artifact | SHA-256 |
| --- | --- |
| `windows/MashedNetplaySetup.exe` | `b97897603c3c50cd6d0159a523b28acb5ac84c79568c355564c732bbe3263a0c` |
| `windows/netplay-payload.zip` | `cfa391d2a2b0b7f4428be8e049e716ef4aedd7e10828dcc0555fe32aeea1086e` |
| `corresponding-source/ffmpeg-7.1.tar.xz` | `40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6` |
| `corresponding-source/attohttpc-0.30.1.crate` | `16e2cdb6d5ed835199484bb92bb8b3edd526effe995c61732580439c1a67e2e9` |

- Setup's single `MashedNetplayPayload` resource matched the audited ZIP byte for byte. The 21 entries are the reconstructed game, matching race bridge, two Netplay room tools, seven pinned MFL-recomp runtime DLLs, the player guide, credits and eight notice files.
- Every runtime DLL matched the SHA-256 allowlist and the actual downloaded `MFLng-r20261130-0428-624e525.zip` release asset. [Pinned MFL-recomp release](https://github.com/mashed-reverse-engineering/MFL-recomp/releases/tag/r20261130-0428-624e525)
- The stock `MFL.exe` and original `TOASTART` and `toastaudio` directories are absent. Of the 211 distinct SHA-256 hashes in the isolated stock fixture, zero appeared in the payload. The installer references the player's compatible installation and preserves its original files. The audit also checked the fork's change paths for game archives, executables, asset folders and development binaries.
- The test passed all 26 checks, including removal from both earlier hashed receipts and preservation of a stock copy's first-launch video settings. The first attempt used an older path-only setup and identified the need to account for first-launch settings. Its results are retained alongside the passing run. [Test matrix](TEST_RESULTS.md#first-release-candidate)

## Third-party source and notices

- FFmpeg 7.1 is loaded as shared DLLs. The shipped FFmpeg notice covers the LGPL 2.1-or-later configuration and identifies the exact unmodified tarball and build options. Its verified source archive, `build_ffmpeg.sh` and the build notes are staged next to the Windows candidate for release as separate files. [FFmpeg licensing guidance](https://ffmpeg.org/legal.html) · [Pinned build recipe](../tools/video/SOURCES)
- MashedServer notices cover 110 locked packages from the Windows release target's normal and build dependency graph. The packager includes each discovered license text and a version-specific source URL. The notice includes ring's supplemental notices and the MPL 2.0 license for `attohttpc`, a dependency of `igd-next`. The exact crate archive is staged and its hash matches `server/Cargo.lock`. [Mozilla Public License 2.0, section 3.2](https://www.mozilla.org/en-US/MPL/2.0/#distribution-of-executable-form)
- The payload also carries the notices for libpng, Lua 4.0, miniaudio, Qhull, winpthreads and zlib. Windows prerequisites and VPN applications are supplied separately. [Third-party notices](../third_party/LICENSES)

Use the staged `SHA256SUMS.txt` for the Windows setup and corresponding-source files. Keep the payload ZIP and raw evidence with the internal build. The public release notes should identify the exact matching fork commit and give recipients access to the staged corresponding-source files.
