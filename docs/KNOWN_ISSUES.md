# Known issues

The stock game rendered its intro and title after unlock, then faulted with 0xc0000005 when advancing from the title. The fault RVA is 0x001cdb2c, within the stock RenderWare Audio DirectSound reverb routine at VA 0x005cdb10 in the upstream function map. Windows Error Reporting and REA analysis are saved in the lab as evidence/original-start-crash.json and evidence/mfl-stock-audio-startup.json. The faulting routine is identified. The underlying audio-device or initialization condition remains unverified. The rebuilt fixes executable showed the title in exclusive fullscreen. In the windowed attempt capture returned a white surface, and activation timed out in the borderless retest. The manual gameplay comparison is still open.

The installed MSVC toolset is newer than upstream CI's 14.44 release toolset. The fixes executable links with the CI lane's forced-multiple-definition policy and reports 85 LNK4006 warnings. The PE checks verify structure and imports. Compare gameplay before calling the build a baseline.

The input prototype binds only to 127.0.0.1. Its sender timestamp uses the same Windows machine clock. Authentication and replay protection across real Internet sessions will require a separate protocol.

## Two-player loopback scope

The current build targets a single Standard Play event with two individual human slots and a same-course rematch. It requires both players to enter the local menus. A missing peer can leave the other game waiting for setup or the countdown. Closing the two lab windows cancels that test. The client skips detailed scrolling statistics. Only sampled courses, effects and the local event history have been exercised. More than 16 simultaneous effects may evict an older visual event. Physics and results are computed by the host.

The keyboard shortcut assumes matching bindings in the same slot order. Tests use mapped controls and a simulated focus transition. Physical two-person play, controller hardware behavior, other modes, arbitrary track changes between matches and external networks remain unverified. The client shows the most recent authoritative pose. A long update gap can freeze the view or cause visible jumps. No Internet latency or authentication guarantees are implied.

## Private room limitations

The room accepts four members, but v18 carries two cars. Membership and a successful title launch prove neither human gameplay nor Internet access. The keyboard driver can stall before standings. Keep timeout evidence. The reconnect window is limited and does not reconstruct a new game mid-race. Phase 6 has no coordinated course change after a match. The original stock audio fault remains open.

The sibling directories p5-lab-2-host, p5-lab-2-client, p5-lab-3-host and p5-lab-3-client are retained isolated test copies. Keep them, netplay-*-game, netplay-profile, evidence, build-baseline and all other lab materials outside distribution. No cleanup workaround is required.

## Direct access and release checks

Shared gateway WAN space and a different STUN observation were recorded on the current connection. A separate player on an independently routed network remains necessary to verify real Internet reachability. PCP and NAT-PMP passed simulations on this host. No real lease was available through those protocols here.

The Windows management interface uses the system .NET Framework. Test the preview on a clean Windows 10 and Windows 11 installation. Release publication requires the dependency and distribution audit. Keep all lab folders and locally modified installer fixtures outside the payload.

The native lobby handles connection and room controls directly in the game. It opens an independent race window and keeps its own lobby window alive. The [installer preview](RELEASE.md) supplies the corresponding game and bridge for the chosen version. Use separate compatible folders to keep both versions installed. Group play has loopback coverage with automated inputs. Test human controllers and separate computers before publication.
