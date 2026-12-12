"""Exercise private room admission, isolation, capacity, liveness and cleanup."""

import argparse
import base64
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path
import secrets
import socket
import time

from room_process import Process


def change(code, **wrong):
    data = json.loads(base64.urlsafe_b64decode(code[5:] + "==="))
    data.update(wrong)
    return "MFL1." + base64.urlsafe_b64encode(json.dumps(data).encode()).decode().rstrip("=")


def check(exe, report, ipv6=False):
    address = "[::1]:0" if ipv6 else "127.0.0.1:0"
    password = secrets.token_urlsafe(24)
    procs = []
    passed = report["checks"] = {}

    def require(name, condition):
        passed[name] = bool(condition)
        if not condition:
            raise ValueError(name)

    with ExitStack() as stack:
        def start(mode, config, *args):
            p = stack.enter_context(Process(exe, mode, config, *args))
            procs.append(p)
            return p

        owner = start("host", {"name": "Host", "room": "Test", "password": password}, "--bind", address)
        info = owner.read("listening")
        require("owner_occupies_first_slot", info["slot"] == 1 and info["capacity"] == 4 and info["locked"])
        code = owner.command("invite", "invite")["code"]
        invite = json.loads(base64.urlsafe_b64decode(code[5:] + "==="))
        require("invitation_omits_password", password not in str(invite) and len(invite["token"]) == 43)
        base = {"invite": code, "password": password, "name": "Guest"}

        def reject(label, expected, **values):
            p = start("join", dict(base, **values))
            require(label, p.read("error")["reason"] == expected and p.proc.wait(timeout=4) != 0)

        reject("wrong_password", "credentials", password=secrets.token_urlsafe())
        reject("wrong_room", "credentials", invite=change(code, room=secrets.token_urlsafe(16)))
        reject("wrong_token", "credentials", invite=change(code, token=secrets.token_urlsafe(32)))
        reject("wrong_protocol", "version", version=2)
        reject("wrong_wire", "version", wire=17)
        reject("malformed_invitation", "invalid_invite", invite="MFL1.not-a-real-invitation")
        reject("invalid_address", "invalid_invite", invite=change(code, address="0.0.0.0:0"))
        require("refusals_allocate_no_seats", owner.command("status", "status")["players"] == [])
        time.sleep(1)
        guests = []
        for slot in range(2, 5):
            p = start("join", dict(base, name=f"Player{slot}"))
            guests.append(p)
            require(f"slot_{slot}", p.read("joined")["slot"] == slot)
        reject("full", "capacity")
        player = guests[0]
        player.command("vehicle 3", "status")
        state = player.command("ready", "status")
        require("four_connected", len(state["players"]) == 3 and all(x["online"] for x in state["players"]))
        require("player_preference", state["players"][0]["vehicle"] == 3 and state["players"][0]["ready"])
        player.command("disconnect", "suspended")
        time.sleep(0.3)
        state = owner.command("status", "status")
        require("temporary_reservation", not state["players"][0]["online"] and not state["players"][0]["ready"])
        reject("reserved_seat_protected", "capacity")
        time.sleep(0.5)
        require("resume_same_slot", player.command("reconnect", "resumed")["slot"] == 2)
        guests[1].command("leave", "left")
        guests[1].proc.wait(timeout=5)
        time.sleep(0.4)
        replace = start("join", dict(base, name="New Guest"))
        require("replace_after_leave", replace.read("joined")["slot"] == 3)
        for _ in range(16):
            player.send("players")
        time.sleep(0.5)
        status = owner.command("status", "status")
        require("lobby_rate_limit", status["rate_limited"] > 0)
        require("refusals_logged", status["refused"] >= 7)
        report["status"] = status
        owner.command("stop", "stopped")
        require("owner_stopped", owner.proc.wait(timeout=5) == 0)
        require("shutdown_propagated", all(p.proc.wait(timeout=5) == 0 for p in (guests[2], replace)))
        again = start("host", {"name": "Host"}, "--bind", info["address"], "--capacity", "2")
        fresh = again.read("listening")
        other_code = again.command("invite", "invite")["code"]
        require("port_reused_and_credentials_rotated", not fresh["locked"] and code != other_code)
        reject("old_invite_rejected", "connection_or_configuration")
        open_guest = start("join", {"name": "New", "invite": other_code})
        require("no_password", open_guest.read("joined")["slot"] == 2)
        again.command("stop", "stopped")
        again.proc.wait(timeout=5)
        require("unlocked_shutdown", open_guest.proc.wait(timeout=5) == 0)
    logs = [line for p in procs for line in p.logs]
    require("structured_redacted_logs", len(logs) >= 10 and all(
        set(row) == {"time_ms", "event", "slot", "protocol"} for row in logs)
        and all(value not in str(logs) for value in (code, password, invite["token"], other_code)))
    report["logs"] = logs
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", info["bridge"]))
        require("bridge_released", probe.getsockname()[1] == info["bridge"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--ipv6", action="store_true")
    args = parser.parse_args()
    report = {"server_sha256": hashlib.sha256(args.server.read_bytes()).hexdigest(), "passed": False,
              "loopback": "::1" if args.ipv6 else "127.0.0.1"}
    if args.evidence.exists():
        parser.error("Use a new evidence file.")
    try:
        check(args.server.resolve(strict=True), report, args.ipv6)
        report["passed"] = True
    finally:
        args.evidence.parent.mkdir(parents=True, exist_ok=True)
        args.evidence.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(report["checks"], indent=2))


if __name__ == "__main__":
    main()
