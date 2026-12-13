"""Test the private line protocol used by the in-game room interface."""

import argparse
from contextlib import ExitStack
import json
from pathlib import Path
import queue
import subprocess
import threading

from room_process import Process


def check(exe, result):
    lines = queue.Queue()

    def invoke(stack, mode, settings, *options):
        child = subprocess.Popen([str(exe), mode, "--pipe", "--native-pipe", *options],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                 stderr=subprocess.DEVNULL, text=True, encoding="utf-8")

        def close():
            child.stdin.close()
            child.wait(timeout=10)
            child.stdout.close()

        stack.callback(close)
        return child, settings

    def write(child, message):
        child.stdin.write(message + "\n")
        child.stdin.flush()

    def read(prefix):
        line = lines.get(timeout=12)
        if not line.startswith(prefix):
            raise ValueError("Unexpected response to a native room command")
        return line.rstrip()

    checks = result["checks"]
    with ExitStack() as stack:
        host, init = invoke(stack, "host", {"name": "Local owner", "password": "Private phrase"},
                            "--lobby", "--drivers", "4", "--bind", "127.0.0.1:0")
        thread = threading.Thread(target=lambda: [lines.put(line) for line in host.stdout], daemon=True)
        thread.start()
        write(host, json.dumps(init))
        checks["managed_four_driver_room"] = read("listening ") == "listening 4"
        write(host, "configure 8 1 0 0 1 2")
        read("configured")
        write(host, "invite")
        code = read("invite MFL1.").split(" ", 1)[1]
        rejected = stack.enter_context(Process(exe, "join",
            {"name": "Wrong build", "password": "Private phrase", "invite": code}, "--game-wire", "18"))
        checks["wrong_game_build_rejected"] = rejected.read("error")["reason"] == "version"
        guests = []
        for slot in range(2, 5):
            guest = stack.enter_context(Process(exe, "join",
                {"name": f"Driver {slot}", "password": "Private phrase", "invite": code}, "--game-wire", "25"))
            checks[f"seat_{slot}"] = guest.read("joined")["slot"] == slot
            guests.append(guest)
            guest.command(f"vehicle {slot - 1}", "status")
            if slot != 4:
                guest.command("ready", "status")
        write(host, "begin")
        checks["all_drivers_must_ready"] = read("error ") == "error driver_not_ready"
        guests[-1].command("ready", "status")
        write(host, "begin")
        checks["match_configured"] = read("armed ") == "armed 1"
        write(host, "status")
        checks["room_status"] = read("room ") == "room 4 4 1 0 Private race"
        checks["race_presentation_starts_clear"] = read("race_state ") == "race_state 1 0"
        checks["host_race_options_on_pipe"] = read("options ") == "options 8 1 0 0 1 2"
        checks["host_colour_on_pipe"] = read("colour 1 ") == "colour 1 0"
        rows = [read("player 1 ")]
        for slot in range(2, 5):
            rows.append(read(f"player {slot} "))
            checks[f"guest_colour_{slot}_on_pipe"] = read(f"colour {slot} ") == f"colour {slot} {slot - 1}"
        checks["names_ready_and_vehicle"] = rows[0] == "player 1 1 1 1 Local owner" and all(
            row == f"player {i} 1 1 {i - 1} Driver {i}" for i, row in enumerate(rows[1:], 2)
        )
        read("end_room")
        write(host, "finish")
        read("lobby_ready")
        write(host, "status")
        checks["kept_room_after_finish"] = read("room ") == "room 4 4 0 0 Private race"
        checks["race_presentation_cleared_after_finish"] = read("race_state ") == "race_state 0 0"
        read("options ")
        read("colour 1 ")
        read("player 1 ")
        reset = []
        for slot in range(2, 5):
            reset.append(read(f"player {slot} ").startswith(f"player {slot} 1 0 "))
            read(f"colour {slot} ")
        checks["ready_reset"] = all(reset)
        read("end_room")
        for guest in guests:
            guest.command("leave", "left")
        write(host, "stop")
        read("stopped")
        checks["closed_cleanly"] = host.wait(timeout=10) == 0
    result["passed"] = all(checks.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    result = {"passed": False, "checks": {}}
    with args.evidence.open("x", encoding="utf-8") as file:
        try:
            check(args.server.resolve(strict=True), result)
        finally:
            json.dump(result, file, indent=2)
            print(result)
    raise SystemExit(0 if result["passed"] else 1)
