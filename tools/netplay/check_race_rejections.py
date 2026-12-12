"""Reject bad course references before load and bad path references after load."""

import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import time

from check_race_link import CAR_MATRICES, CAR_MATRIX_CURRENT, CAR_STRIDE, MATRIX, selected_setup
from probe_title import image_addresses, open_read_process

WORDS = ("g_mfl_netplay_setup_stage", "g_mfl_netplay_status", "g_race_652f58",
         "g_course_counts_data", "g_race_phase")
HEADER = struct.Struct("!4sIII")


def check_course_paths(read, addresses, host, target, report, sequence):
    """Build a valid countdown from local records, then vary only the path fields."""
    def word(name):
        return struct.unpack("<I", read(addresses[name], 4))[0]

    count = word("g_powerup_count")
    if not 0 < count <= 25:
        raise ValueError("Unexpected pickup table")
    packet = bytearray(540 + count * 24)
    struct.pack_into("!6Iif", packet, 16, 3, 100, 5, 3, 1, 0, 0, 3.0)
    for i in range(2):
        car = addresses["player_car"] + CAR_STRIDE * i
        index = struct.unpack("<I", read(car + CAR_MATRIX_CURRENT, 4))[0] & 1
        matrix = MATRIX.unpack(read(car + CAR_MATRICES + 64 * index, MATRIX.size))
        struct.pack_into("!III12f", packet, 48 + 76 * i, 1, 0, 0,
                         *(v for j, v in enumerate(matrix) if j % 4 != 3))
    struct.pack_into("!I", packet, 536, count)
    for i in range(count):
        item = read(addresses["g_powerups"] + i * 80, 80)
        timer, state, icon, special = struct.unpack_from("<fIII", item, 0x1c)
        struct.pack_into("!4B5f", packet, 540 + 24 * i, state, icon, special, 0, timer,
                         struct.unpack_from("<f", item, 4)[0], *struct.unpack_from("<3f", item, 0x38))
    base = addresses["g_course_8c8860"]
    before = read(base, 8 * 80)
    active = []
    for i in range(8):
        clump, path = struct.unpack_from("<I64xI", before, i * 80)
        if clump and path:
            active.append(i)
            struct.pack_into("!If", packet, 328 + i * 8, 151, 0.05)
    if not active:
        raise ValueError("No course paths to test")

    def send(frame):
        nonlocal sequence
        for _ in range(5):
            sequence += 1
            HEADER.pack_into(frame, 0, b"MFSI", 411, sequence, ctypes.windll.kernel32.GetTickCount() & 0xffffffff)
            host.sendto(frame, target)
            time.sleep(0.04)

    for turn, cursor in [(0, 0.0), (151, 86400.0)]:
        bad = packet.copy()
        struct.pack_into("!If", bad, 328 + active[-1] * 8, turn, cursor)
        send(bad)
        if (word("g_mfl_netplay_setup_stage") != 2 or word("g_mfl_netplay_received") or
                read(base, len(before)) != before):
            raise RuntimeError("Invalid course path changed native state")
    send(packet)
    if word("g_mfl_netplay_setup_stage") != 3 or not word("g_mfl_netplay_received"):
        raise RuntimeError("Corrected course paths were not accepted")
    report["paths"] = dict(active=active, refused=["missing", "past_duration"], corrected=True)


def exercise(read, addresses, host, target, report):
    def word(name):
        return struct.unpack("<i", read(addresses[name], 4))[0]

    def observe():
        row = {key: word(key) for key in WORDS}
        report["observed"].append(row)
        return row

    sequence = 0

    def offer(index, course):
        nonlocal sequence
        sequence += 1
        payload = bytes([2, 0, index, course, 1, 2, 1, 0, 2, 0, 3, 2])
        stamp = ctypes.windll.kernel32.GetTickCount() & 0xffffffff
        host.sendto(HEADER.pack(b"MFPI", 411, sequence, stamp) + payload, target)
        return payload

    deadline = time.monotonic() + 50
    while word("g_mfl_netplay_setup_stage") != 1:
        if time.monotonic() >= deadline:
            raise TimeoutError("Client did not reach the pre-load wait")
        time.sleep(0.05)
    report["initial"] = selected_setup(read, addresses["g_mfl_netplay_local_setup"])
    for index, course in [(44, 3), (1, 30)]:
        for _ in range(8):
            offer(index, course)
            time.sleep(0.04)
        row = observe()
        if (row["g_mfl_netplay_status"] != -4 or row["g_mfl_netplay_setup_stage"] != 1
                or row["g_race_phase"] != 0 or row["g_race_652f58"] != report["initial"]["index"]
                or any(read(addresses["g_mfl_netplay_setup"], 40))):
            raise RuntimeError(f"Invalid course reference {index}/{course} changed the setup or entered the race")

    deadline = time.monotonic() + 35
    while time.monotonic() < deadline:
        expected = offer(1, 3)
        try:
            reply, peer = host.recvfrom(128)
        except socket.timeout:
            continue
        if peer != target or reply[:4] != b"MFAI" or reply[HEADER.size:] != expected:
            raise RuntimeError("Unexpected loaded acknowledgement")
        row = observe()
        if (row["g_course_counts_data"] != 3 or row["g_race_652f58"] != 1
                or row["g_race_phase"] != 5 or row["g_mfl_netplay_setup_stage"] != 2):
            raise RuntimeError("Client acknowledged without loading the selected course at countdown")
        check_course_paths(read, addresses, host, target, report, sequence)
        report["passed"] = True
        return
    raise TimeoutError("No loaded acknowledgement after valid offer")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    exe = args.client.resolve(strict=True)
    addresses = image_addresses(exe, WORDS + ("g_mfl_netplay_local_setup", "g_mfl_netplay_setup",
                                "g_powerups", "g_powerup_count", "player_car", "g_course_8c8860",
                                "g_mfl_netplay_received"))
    report = {"executable_sha256": hashlib.sha256(exe.read_bytes()).hexdigest(), "passed": False, "observed": []}
    profile = exe.parent / "netplay-profile"
    profile.mkdir(exist_ok=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as host:
        host.bind(("127.0.0.1", 0))
        host.settimeout(0.1)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.bind(("127.0.0.1", 0))
            target = probe.getsockname()
        env = {k: v for k, v in os.environ.items() if not k.startswith("MFL_NETPLAY_")}
        env.update(LOCALAPPDATA=str(profile), MFL_MULTIPLAYER_SMOKE="1", MFL_QUICK_BATTLE_SMOKE="1",
                   MFL_NETPLAY_ROLE="C", MFL_NETPLAY_TEST_INPUT="1", MFL_NETPLAY_HOST_PORT=str(host.getsockname()[1]),
                   MFL_NETPLAY_CLIENT_PORT=str(target[1]))
        with subprocess.Popen([str(exe)], cwd=exe.parent, env=env) as game:
            try:
                with open_read_process(game.pid, exe) as read:
                    exercise(read, addresses, host, target, report)
            finally:
                if game.poll() is None:
                    game.terminate()
                args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
                print(report)


if __name__ == "__main__":
    main()
