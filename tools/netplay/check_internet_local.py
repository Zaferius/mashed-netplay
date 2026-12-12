"""Exercise endpoint discovery and short leases against a loopback gateway."""

import argparse
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path
import socket
import struct
import threading

from check_internet import diagnostics
from room_process import Process

LOCAL = "127.0.0.1"
GATEWAY = "127.0.0.2"
COOKIE = bytes.fromhex("2112a442")
WAN = bytes([100, 64, 12, 7])
PUBLIC = bytes([198, 32, 10, 4])


def udp(stack, ip, port=0):
    peer = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
    peer.bind((ip, port))
    peer.settimeout(15)
    return peer


def check(exe, results, method):
    requests = []
    errors = []
    with ExitStack() as stack:
        stun_socket = udp(stack, LOCAL)
        gateway = udp(stack, GATEWAY, 5351)

        def stun_exchange():
            req, origin = stun_socket.recvfrom(200)
            if len(req) != 20 or req[:8] != b"\x00\x01\x00\x00" + COOKIE:
                raise ValueError("STUN request fields")
            requests.append(("stun", origin[1]))
            encoded_ip = bytes(left ^ right for left, right in zip(PUBLIC, COOKIE, strict=True))
            body = b"\x00\x20\x00\x08\x00\x01" + struct.pack(">H", 34055 ^ 0x2112) + encoded_ip
            prefix = b"\x01\x01" + struct.pack(">H", len(body)) + COOKIE
            stun_socket.sendto(prefix + bytes(12) + body, origin)
            stun_socket.sendto(prefix + req[8:] + body, origin)

        def map_exchange():
            msg, origin = gateway.recvfrom(200)
            if method == "auto":
                if len(msg) != 60 or msg[:2] != b"\x02\x01":
                    raise ValueError("Expected PCP first when using auto")
                requests.append(("unsupported_pcp", 0))
                gateway.sendto(b"\x02\x81\x00\x01" + bytes(20), origin)
                msg, origin = gateway.recvfrom(200)
            if method in ("nat-pmp", "auto"):
                if msg != bytes(2):
                    raise ValueError("Expected NAT-PMP public address request")
                gateway.sendto(b"\x00\x80" + bytes(6) + WAN, origin)
            nonce = None
            for seconds in (120, 0):
                if seconds == 0 or method != "pcp":
                    msg, origin = gateway.recvfrom(200)
                if method == "pcp":
                    if len(msg) != 60 or msg[:2] != b"\x02\x01" or msg[36] != 17:
                        raise ValueError("PCP MAP request fields")
                    local_port = struct.unpack_from(">H", msg, 40)[0]
                    if (struct.unpack_from(">I", msg, 4)[0] != seconds
                            or (nonce is not None and nonce != msg[24:36])):
                        raise ValueError("PCP request lifetime or cleanup nonce mismatch")
                    nonce = msg[24:36]
                    response = (b"\x02\x81\x00\x00" + struct.pack(">I", seconds)
                                + bytes(16) + msg[24:42] + struct.pack(">H", 34056)
                                + bytes(10) + b"\xff\xff" + WAN)
                else:
                    if len(msg) != 12 or msg[:2] != b"\x00\x01":
                        raise ValueError("NAT-PMP mapping request fields")
                    local_port, suggested, lifetime = struct.unpack_from(">HHI", msg, 4)
                    if lifetime != seconds or suggested != (local_port if seconds else 0):
                        raise ValueError("NAT-PMP lifetime or suggested port")
                    response = b"\x00\x81" + bytes(6) + struct.pack(">HHI", local_port, 34056, seconds)
                requests.append(("add" if seconds else "delete", local_port))
                gateway.sendto(response, origin)

        def guarded(action):
            try:
                action()
            except (OSError, ValueError) as error:
                errors.append(str(error))

        threads = [threading.Thread(target=guarded, args=(action,), daemon=True)
                   for action in (stun_exchange, map_exchange)]
        for thread in threads:
            thread.start()
        with Process(exe, "host", {"name": "Owner"}, "--network", "--bind", f"{LOCAL}:0",
                     "--stun", f"{LOCAL}:{stun_socket.getsockname()[1]}", "--gateway", GATEWAY,
                     "--map", method) as owner:
            listen = owner.read("listening")["address"]
            data = diagnostics(owner)
            cleanup = owner.command("stop", "stopped")["mapping_cleanup"]
        for thread in threads:
            thread.join(timeout=3)
        port = int(listen.rsplit(":", 1)[1])
        expected = [("stun", port), ("add", port), ("delete", port)]
        if method == "auto":
            expected.insert(1, ("unsupported_pcp", 0))
        if errors or requests != expected:
            raise ValueError(f"Unexpected exchanges {requests} or gateway error {errors}")
        if (data["stun"] != "198.32.10.4:34055" or data["topology"] != "shared_address_space"
                or data["mapping"]["endpoint"] != "100.64.12.7:34056"
                or data["external_candidate"] != data["stun"] or cleanup["status"] != "removed"):
            raise ValueError(f"Unexpected diagnostics or cleanup in {method}")
        results[method] = {"requests": requests, "diagnostics": data, "cleanup": cleanup}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    exe = args.server.resolve(strict=True)
    report = {"passed": False, "sha256": hashlib.sha256(exe.read_bytes()).hexdigest(), "methods": {}}
    with args.evidence.open("x", encoding="utf-8") as file:
        try:
            for method in ("pcp", "nat-pmp", "auto"):
                check(exe, report["methods"], method)
            report["passed"] = True
        finally:
            json.dump(report, file, indent=2)
            print(json.dumps({"passed": report["passed"], "methods": list(report["methods"])}))


if __name__ == "__main__":
    main()
