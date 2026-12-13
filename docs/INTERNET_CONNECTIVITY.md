# Internet connectivity

Private rooms use direct UDP QUIC. The default binding is loopback. An owner can use an approved LAN address with `--network --bind IP:35783` or a global IPv6 address with the same flag and brackets. Guests use `--network` when joining an invitation with a non-loopback address. Neither mode requires a public room directory, relay or account.

Opt in to endpoint discovery with `--stun IP:port`, using a literal address of the same family. Run the observation on the QUIC UDP socket before listening. It validates sender, transaction, length and the XOR mapped address. It measures an outbound path to the selected STUN server. It cannot establish reachability from a new Internet peer. A manually provisioned endpoint can be specified with `--advertise IP:port`.

On IPv4, `--map auto --gateway LAN-GATEWAY-IP` tries PCP, NAT-PMP and then UPnP IGD. To test a method in isolation, choose `pcp`, `nat-pmp` or `upnp`. Supply the actual local gateway for the chosen adapter. Each lease maps a single UDP port to this server. The program requests 120 seconds, renews while the room is up, and asks the gateway to remove the active lease on stop, EOF or Ctrl+C. Check the returned mapping cleanup status. An abrupt process exit or unreachable gateway can require waiting for expiry. The server manages its socket and router lease. Windows firewall configuration is left to the operator. For an enabled firewall, any temporary exception should be restricted to the approved application, local address, UDP port and relevant profile, then removed after the session.

Run `diagnostics` before exporting an `external-invite`. Check listening address, STUN observation, gateway WAN scope, assigned external port, and candidate source. A WAN address in 100.64.0.0/10 with a different public STUN address is consistent with CGNAT. An RFC 1918 WAN address indicates a possible second NAT. When the gateway WAN is unknown, a translated STUN address alone cannot distinguish these cases. An external candidate always requires an independent peer check. An authenticated QUIC session and completed race from a different connection are the external acceptance gate. A LAN client, a hairpin or an outbound probe cannot satisfy it.

## Local room discovery

The native list sends bounded IPv4 UDP broadcast queries on port 35784 to LAN and supported virtual LAN interfaces, including Hamachi and Radmin VPN. **Join Room** sends a unicast lookup to the entered host IP on the same port. The response identifies the room and its separate QUIC endpoint, and carries the certificate for the local connection. Selecting a listed room uses these details automatically. Open rooms connect directly and locked rooms prompt for the password. The host checks both the receiving interface and the peer subnet before accepting a QUIC connection. The room password still applies. Broadcast listings omit full rooms and races in progress. Console hosts can opt in with `--discover` on an eligible interface, and console invitations remain available for separately configured Internet rooms.

The current preview joined and started a native race through the IPv4 of each VPN adapter with two game processes on one PC. An older preview completed a two-PC LAN playtest reported by the project owner. Discovery and racing through VPN peers on independent connections are still acceptance items. [Playtest instructions](MANUAL_TESTING.md#native-online-entry)

## Hamachi and Radmin VPN playtest

1. Have both PCs join the same private network in Hamachi or Radmin VPN. Use the current Mashed Netplay build on each PC.
2. Create a room on the host and look for it on the guest under **Multiplayer → Online Multiplayer**. Try an open room, then a locked room that asks for its password without an address field.
3. Choose **Join Room** and paste the host IPv4 as shown by the VPN app. Test this route even if discovery worked.
4. Set Ready, start a race, finish a round and repeat it. Have the guest reconnect between races. Record the VPN provider, whether list and manual IPv4 both worked, and whether the two PCs were on independent internet connections.
5. If discovery succeeds but play does not, record the connection error and the host network profile. Discovery uses UDP 35784 and the room uses a separate UDP QUIC endpoint. Keep any firewall adjustment scoped to an approved setup.

## Development checks

With two disposable game copies, `tools/netplay/check_lan_browser.py` accepts `--adapter-ip HOST_IPV4` for a manual join check and `--race-via HOST_IPV4` to use the typed address for the race. Run one `--race-via` check per adapter. On one machine this verifies the local address path and native race start. Use the separate-PC playtest above to verify VPN transport between peers.

Build the server with `tools/netplay/build-room.ps1 -OutputDirectory ../build-baseline/phase7`. Run the fixture from the repo root. It binds only loopback sockets. Use a fresh evidence file.

```powershell
$server = '../build-baseline/phase7/MashedServer.exe'
python tools/netplay/check_internet_local.py $server ../evidence/internet-local.json
```

After obtaining host approval for the selected adapter and port, run the real IPv4 probe using the local LAN address and its default gateway. The probe tests each method in turn and waits for cleanup before reusing the port. By default it uses Cloudflare STUN on UDP 3478. It verifies admission with a second process on the same PC and records separate-network verification as pending.

```powershell
python tools/netplay/check_internet.py $server ../evidence/internet-real.json --bind LOCAL_IP --gateway GATEWAY_IP
```

[STUN](https://www.rfc-editor.org/rfc/rfc8489), [PCP](https://www.rfc-editor.org/rfc/rfc6887), [NAT-PMP](https://www.rfc-editor.org/rfc/rfc6886), [shared IPv4 address space](https://www.rfc-editor.org/rfc/rfc6598), [UPnP client API](https://docs.rs/igd-next/0.18.0/igd_next/struct.Gateway.html), [Cloudflare STUN endpoint](https://developers.cloudflare.com/realtime/turn/).
