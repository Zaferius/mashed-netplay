"""Compare two concurrent MFL game processes fed the same inputs at each engine tick."""

import argparse
from contextlib import ExitStack
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import time

from probe_title import image_addresses, open_read_process

SYMBOLS = ("g_mfl_race_trace", "g_mfl_race_trace_count", "g_mfl_race_trace_words",
           "g_mfl_race_trace_finished", "g_app_state", "g_race_phase", "g_menu_current",
           "g_course_counts_data", "game_mode", "player_count")
BASE = ("step", "tick", "dt", "frame_ticks", "phase_before", "phase_after", "clock_before",
        "clock_after", "phase_timer_before", "fpu", "rng_before", "rng_after",
        "triangles_before", "triangles_after", "controller0", "controller1",
        "input0", "input1", "previous0", "previous1", "fire0", "fire1", "previous_fire0",
        "previous_fire1")
CAR = ("active", "vehicle", "mode", "contacts", "turbo", "armed",
       "px", "py", "pz", "fx", "fy", "fz", "ux", "uy", "uz", "vx", "vy", "vz", "speed")
FIELDS = BASE + tuple(f"{when}{slot}_{field}" for when in ("before", "after")
                      for slot in range(2) for field in CAR)
ROW = struct.Struct("<" + "I" * len(FIELDS))
CAPACITY = 900
TRACE_END = {1: "left racing", -1: "sample limit", -2: "invalid controller assignments"}
RNG_MODES = {1: "native RNG", 2: "seeded at countdown"}
RW_DLL_SHA256 = "34cae587ff8ed671afce43f844ee67648624d5a18d66cfb10c3c90bb7413bfc8"
INPUTS = ("controller0", "controller1", "input0", "input1", "previous0", "previous1",
          "fire0", "fire1", "previous_fire0", "previous_fire1")
TIMING = ("dt", "frame_ticks", "phase_before", "phase_after", "clock_before",
          "clock_after", "phase_timer_before", "fpu")
STEP_TIMING = tuple(name for name in TIMING if name != "frame_ticks")
RNG = ("rng_before", "rng_after")
DYNAMICS = tuple(f"{when}{slot}_{field}" for when in ("before", "after")
                 for slot in range(2) for field in CAR)
COLLISION = ("triangles_before", "triangles_after", "before0_contacts",
             "before1_contacts", "after0_contacts", "after1_contacts")


def u32(raw):
    return struct.unpack("<I", raw)[0]


def float_word(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


def snapshot(read, addresses):
    state = {name: u32(read(address, 4)) for name, address in addresses.items()
             if name != "g_mfl_race_trace"}
    if state["g_mfl_race_trace_finished"] >= 0x80000000:
        state["g_mfl_race_trace_finished"] -= 0x100000000
    return state


def first_difference(rows_a, rows_b, keys):
    for index, (a, b) in enumerate(zip(rows_a, rows_b)):
        different = {key: [a[key], b[key]] for key in keys if a[key] != b[key]}
        if different:
            for key, values in list(different.items()):
                if key in DYNAMICS and key.split("_", 1)[1] in CAR[6:]:
                    decoded = [float_word(value) for value in values]
                    different[key] = [number if math.isfinite(number) else hex(raw)
                                      for number, raw in zip(decoded, values)]
            return {"step": index, "phase": [a["phase_before"], b["phase_before"]],
                    "race_clock": [a["clock_after"], b["clock_after"]], "fields": different}
    return None


def motion_difference(rows_a, rows_b, slot):
    first_position_delta = None
    max_position_delta = max_speed_delta = 0.0
    for a, b in zip(rows_a, rows_b):
        if a["phase_before"] != 6 or b["phase_before"] != 6:
            continue
        prefix = f"after{slot}_"
        positions = [tuple(float_word(row[prefix + coord]) for coord in ("px", "py", "pz"))
                     for row in (a, b)]
        position_delta = math.dist(*positions)
        speed_delta = abs(float_word(a[prefix + "speed"]) - float_word(b[prefix + "speed"]))
        if not math.isfinite(position_delta) or not math.isfinite(speed_delta):
            return {"nonfinite_motion_step": a["step"]}
        if position_delta >= 0.01 and first_position_delta is None:
            first_position_delta = {"step": a["step"], "race_clock": [a["clock_after"], b["clock_after"]],
                                    "position_delta": position_delta}
        max_position_delta = max(max_position_delta, position_delta)
        max_speed_delta = max(max_speed_delta, speed_delta)
    return {"first_position_delta_at_least_0_01": first_position_delta,
            "max_position_delta": max_position_delta, "max_speed_delta": max_speed_delta}


def environment(exe, mode):
    profile = exe.parent / "trace-profile"
    profile.mkdir(exist_ok=True)
    env = dict(os.environ, LOCALAPPDATA=str(profile), MFL_QUICK_BATTLE_SMOKE="1",
               MFL_MULTIPLAYER_SMOKE="1", MFL_RACE_TRACE=str(mode))
    env.pop("MFL_PLAYER2_UDP_PORT", None)
    return env


def run(executables, modes, timeout, evidence):
    states = []
    logs = []
    deadline = time.monotonic() + timeout
    with ExitStack() as stack:
        clients = []
        try:
            for exe, mode in zip(executables, modes):
                addresses = image_addresses(exe, SYMBOLS)
                game = subprocess.Popen([str(exe)], cwd=exe.parent, env=environment(exe, mode))
                clients.append([game, exe, addresses, None])
                clients[-1][-1] = stack.enter_context(open_read_process(game.pid, exe))

            while time.monotonic() < deadline:
                if any(game.poll() is not None for game, *_ in clients):
                    break
                states = [snapshot(read, addresses) for _, _, addresses, read in clients]
                if all(state["g_mfl_race_trace_finished"] in (1, -1) for state in states):
                    break
                if any(state["g_mfl_race_trace_finished"] == -2 for state in states):
                    break
                time.sleep(0.1)

            for (_, _, addresses, read), state in zip(clients, states):
                count = state["g_mfl_race_trace_count"]
                if state["g_mfl_race_trace_words"] != len(FIELDS) or count > CAPACITY:
                    raise RuntimeError(f"Unexpected trace layout: {state}")
                data = read(addresses["g_mfl_race_trace"], ROW.size * count) if count else b""
                logs.append([dict(zip(FIELDS, values)) for values in ROW.iter_unpack(data)])
        finally:
            for game, *_ in clients:
                if game.poll() is None:
                    game.terminate()
            for game, *_ in clients:
                game.wait(timeout=8)

    report = {"rng_modes": [RNG_MODES[mode] for mode in modes],
              "states": states, "executable_sha256": hashlib.sha256(executables[0].read_bytes()).hexdigest(),
              "completed": len(states) == 2 and all(s["g_mfl_race_trace_finished"] in (1, -1) for s in states),
              "trace_end": [TRACE_END.get(s["g_mfl_race_trace_finished"], "incomplete") for s in states],
              "counts": [len(rows) for rows in logs]}
    if len(logs) == 2:
        a, b = logs
        first_input_difference = first_difference(a, b, INPUTS)
        prefix = first_input_difference["step"] if first_input_difference else min(len(a), len(b))
        race_config = [(state["g_course_counts_data"], state["game_mode"], state["player_count"])
                       for state in states]
        initial_cars = [(rows[0]["before0_vehicle"], rows[0]["before1_vehicle"])
                        for rows in logs if rows]
        matching_race = (race_config[0] == race_config[1] and len(initial_cars) == 2
                         and initial_cars[0] == initial_cars[1])
        rng_available = all(rows and all(row["rng_before"] and row["rng_after"] for row in rows)
                            for rows in logs)
        live = sum(row_a["phase_before"] == row_b["phase_before"] == 6
                   for row_a, row_b in zip(a[:prefix], b[:prefix]))
        report.update(matching_race_setup=matching_race, initial_vehicle_ids=initial_cars,
                      comparable_input_ticks=prefix, comparable_racing_ticks=live,
                      first_input_difference=first_input_difference,
                      first_timing_difference=first_difference(a, b, TIMING),
                      first_step_timing_difference=first_difference(a, b, STEP_TIMING),
                      simulation_deltas=[sorted({row["dt"] for row in run_rows}) for run_rows in logs],
                      render_frame_deltas=[sorted({row["frame_ticks"] for row in run_rows})
                                           for run_rows in logs],
                      rng_probe_available=rng_available,
                      first_rng_difference=first_difference(a, b, RNG) if rng_available else None,
                      first_collision_difference=first_difference(a[:prefix], b[:prefix], COLLISION),
                      first_simulation_difference=first_difference(a[:prefix], b[:prefix], DYNAMICS),
                      motion_difference=[motion_difference(a[:prefix], b[:prefix], slot)
                                         for slot in range(2)])
    bundle = {"report": report, "runs": logs}
    evidence.parent.mkdir(parents=True, exist_ok=True)
    with evidence.open("w", encoding="utf-8") as output:
        json.dump(bundle, output, allow_nan=False, indent=2)
        output.write("\n")
    print(json.dumps(report, indent=2))
    passed = (report["completed"] and report.get("matching_race_setup")
              and report.get("rng_probe_available") and report.get("comparable_racing_ticks", 0))
    return 0 if passed else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client_a", type=Path)
    parser.add_argument("client_b", type=Path)
    parser.add_argument("evidence", type=Path)
    seed_mode = parser.add_mutually_exclusive_group()
    seed_mode.add_argument("--seeded", action="store_true", help="seed both games at countdown")
    seed_mode.add_argument("--seeded-second", action="store_true", help="seed only the second game")
    parser.add_argument("--timeout", type=int, default=100)
    args = parser.parse_args()
    exe_a, exe_b = args.client_a.resolve(strict=True), args.client_b.resolve(strict=True)
    if exe_a.parent == exe_b.parent:
        parser.error("Use separate game directories for the two processes.")
    for exe in (exe_a, exe_b):
        dll = exe.parent / "mflrw.dll"
        if not dll.is_file() or hashlib.sha256(dll.read_bytes()).hexdigest() != RW_DLL_SHA256:
            parser.error(f"The RNG layout requires the pinned mflrw.dll in {exe.parent}.")
    for filename in (exe_a.name, "MFL.exe", "contcfg0.bin", "contcfg1.bin",
                     "videocfg.bin", "mflng_settings.cfg"):
        left = exe_a if filename == exe_a.name else exe_a.parent / filename
        right = exe_b if filename == exe_a.name else exe_b.parent / filename
        if not left.is_file() or not right.is_file() or left.read_bytes() != right.read_bytes():
            parser.error(f"Both game copies must have matching {filename}.")
    modes = (2 if args.seeded else 1, 2 if args.seeded or args.seeded_second else 1)
    return run((exe_a, exe_b), modes, args.timeout, args.evidence)


if __name__ == "__main__":
    raise SystemExit(main())
