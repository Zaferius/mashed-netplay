"""Drive a two-player development race and verify the actual game's UDP input path."""

import argparse
import json
import math
import os
from pathlib import Path
import socket
import struct
import subprocess
import time

from probe_title import image_addresses, read_state
from quick_battle_smoke import SMOKE_SYMBOLS
from send_input import encode

SYMBOLS = SMOKE_SYMBOLS + ("g_mfl_player2_status", "g_player_slots", "g_player_inputs",
                          "g_menu_records", "player_color_id", "player_car")


def test_addresses(exe):
    addresses = image_addresses(exe, SYMBOLS)
    slots = addresses.pop("g_player_slots")
    inputs = addresses.pop("g_player_inputs")
    cars = addresses.pop("player_car")
    addresses.update(player1=slots, player2=slots + 0x10,
                     player1_controls=inputs + 4, player2_controls=inputs + 0x4C + 4,
                     player2_steering=inputs + 0x4C, player2_speed=cars + 0xD04 + 0x9E4)
    colors = addresses.pop("player_color_id")
    addresses.update(player1_color=colors, player2_color=colors + 12)
    return addresses


def as_float(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


def run(exe, seconds, report):
    addresses = test_addresses(exe)
    menu = addresses.pop("g_menu_records")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as port_probe:
        port_probe.bind(("127.0.0.1", 0))
        port = port_probe.getsockname()[1]
    environment = dict(os.environ, MFL_QUICK_BATTLE_SMOKE="1", MFL_MULTIPLAYER_SMOKE="1",
                       MFL_PLAYER2_UDP_PORT=str(port),
                       LOCALAPPDATA=str(exe.parent / "multiplayer-smoke-profile"))
    Path(environment["LOCALAPPDATA"]).mkdir(exist_ok=True)
    began = time.monotonic()
    deadline = began + seconds
    first_send = None
    sequence = 0
    initial_speed = None
    previous = None

    with (subprocess.Popen([str(exe)], cwd=exe.parent, env=environment) as game,
          socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer):
        try:
            while game.poll() is None and time.monotonic() < deadline:
                now = time.monotonic()
                fields = read_state(game.pid, exe, addresses)
                state = {name: item["value"] for name, item in fields.items()}
                depth = state["g_menu_current"]
                if depth < 14:
                    page = read_state(game.pid, exe, {"page": menu + depth * 0x40 + 4})
                    state["page"] = page["page"]["value"]
                phase = state["g_race_phase"]
                backend = state["g_mfl_player2_status"]
                mapped = (state["player1"], state["player2"]) == (0, 1)
                speed = as_float(state.pop("player2_speed"))
                player1_throttle = state["player1_controls"] & 0xff
                player2_throttle = state["player2_controls"] & 0xff
                state.update(player1_throttle=player1_throttle, player2_throttle=player2_throttle,
                             player2_speed=speed if math.isfinite(speed) else None)
                marker = (depth, state.get("page"), phase, backend, player2_throttle,
                          state["player1_color"], state["player2_color"])
                if marker != previous:
                    report["observations"].append({"seconds": round(now - began, 2), **state})
                    previous = marker

                if phase == 6 and mapped and backend in (1, 2):
                    if first_send is None:
                        first_send = now
                        initial_speed = speed
                    if now - first_send < 1.25:
                        packet = encode(1, sequence, 96, 180, 0, 0)
                        peer.sendto(packet, ("127.0.0.1", port))
                        sequence += 1
                    report["player2_input_observed"] |= (backend == 2 and player1_throttle == 255
                        and player2_throttle == 180 and (state["player2_steering"] >> 8) & 0xff == 96)
                    report["player2_motion_observed"] |= (report["player2_input_observed"] and
                        math.isfinite(speed) and speed > initial_speed + 0.05)
                    report["neutral_after_timeout"] |= (report["player2_input_observed"] and
                        now - first_send > 1.45 and backend == 1 and
                        player1_throttle == 255 and player2_throttle == 0)
                if phase == 7 and backend == 0 and report["neutral_after_timeout"]:
                    report["standings_observed"] = True
                    break
                time.sleep(0.05)
            report["packets_sent"] = sequence
            report["exit_code_before_cleanup"] = game.poll()
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--timeout", type=int, default=85)
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    checks = ("player2_input_observed", "player2_motion_observed",
              "neutral_after_timeout", "standings_observed")
    report = {key: False for key in checks}
    report.update(executable=str(exe), observations=[])
    try:
        run(exe, args.timeout, report)
    finally:
        report["passed"] = all(report[key] for key in checks)
        args.evidence.parent.mkdir(parents=True, exist_ok=True)
        args.evidence.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({k: v for k, v in report.items() if k != "observations"}, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
