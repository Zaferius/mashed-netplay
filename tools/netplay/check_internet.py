"""Check a Phase 7 server using the selected IPv4 adapter and its own gateway."""

import argparse
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path
import secrets
import socket
import time

from room_process import Process


def diagnostics(owner):
    for _ in range(60):
        state = owner.command("diagnostics", "diagnostics")
        mapping = state["mapping"]
        if mapping is None or mapping["status"] != "pending":
            return state
        time.sleep(0.2)
    return state


def real(args, report):
    address = f"{args.bind}:{args.port}"
    stun = socket.getaddrinfo(args.stun_host, args.stun_port, socket.AF_INET, socket.SOCK_DGRAM)[0][4]
    for method in ("pcp", "nat-pmp", "upnp"):
        password = secrets.token_urlsafe(20)
        result = report["methods"][method] = {}
        with ExitStack() as stack:
            owner = stack.enter_context(Process(
                args.server, "host", {"name": "Host", "password": password},
                "--network", "--bind", address, "--stun", f"{stun[0]}:{stun[1]}",
                "--map", method, "--gateway", args.gateway,
            ))
            result["listener"] = owner.read("listening")
            try:
                result["diagnostics"] = diagnostics(owner)
                if method == "pcp":
                    invite = owner.command("invite", "invite")["code"]
                    bad = stack.enter_context(Process(args.server, "join", {
                        "name": "Rejected", "invite": invite, "password": "Invalid credential"
                    }, "--network"))
                    result["bad_credential"] = bad.read("error")["reason"]
                    if result["bad_credential"] != "credentials":
                        raise ValueError("Wrong password was not rejected as expected")
                    peer = stack.enter_context(Process(args.server, "join", {
                        "name": "Guest", "invite": invite, "password": password
                    }, "--network"))
                    result["valid_credential_slot"] = peer.read("joined")["slot"]
                    if result["valid_credential_slot"] != 2:
                        raise ValueError("Authenticated guest did not get slot 2")
                    peer.command("leave", "left")
            finally:
                owner.send("stop")
                stopped = owner.read("stopped", timeout=35)
                result["cleanup"] = stopped["mapping_cleanup"]
                if owner.proc.wait(timeout=5) != 0:
                    raise ValueError("Server shut down with an error")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as released:
            released.bind((args.bind, args.port))
        result["socket_released"] = True
        if result["cleanup"]["status"] == "removal_unconfirmed":
            raise ValueError("Gateway did not confirm deletion")
    report["external_peer_verified"] = False
    report["complete"] = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--bind", required=True)
    parser.add_argument("--gateway", required=True)
    parser.add_argument("--port", type=int, default=35783)
    parser.add_argument("--stun-host", default="stun.cloudflare.com")
    parser.add_argument("--stun-port", type=int, default=3478)
    args = parser.parse_args()
    args.server = args.server.resolve(strict=True)
    report = {
        "complete": False,
        "external_peer_verified": False,
        "server_sha256": hashlib.sha256(args.server.read_bytes()).hexdigest(),
        "stun_provider": args.stun_host,
        "methods": {},
    }
    with args.evidence.open("x", encoding="utf-8") as file:
        try:
            real(args, report)
        finally:
            json.dump(report, file, indent=2)
            print(json.dumps({
                "complete": report["complete"],
                "external_peer_verified": report["external_peer_verified"],
                "methods": {
                    method: {
                        "stun": rows.get("diagnostics", {}).get("stun_state"),
                        "wan": rows.get("diagnostics", {}).get("gateway_wan_scope"),
                        "topology": rows.get("diagnostics", {}).get("topology"),
                        "mapping": rows.get("diagnostics", {}).get("mapping"),
                        "cleanup": rows.get("cleanup", {}).get("status"),
                        "socket_released": rows.get("socket_released"),
                    }
                    for method, rows in report["methods"].items()
                },
            }, indent=2))


if __name__ == "__main__":
    main()
