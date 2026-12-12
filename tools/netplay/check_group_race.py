"""Run native Standard Play in three or four independent game processes."""

import argparse
from contextlib import ExitStack
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import time

from probe_title import image_addresses, open_read_process
from room_process import Process


SYMBOLS = (
    "g_mfl_netplay_frame", "g_mfl_netplay_drawn_tick", "g_mfl_netplay_setup_stage",
    "g_mfl_netplay_native_steps", "g_mfl_netplay_status", "g_mfl_group_throttles",
    "g_mfl_group_inputs", "g_race_phase", "player_count", "player_points",
    "g_mfl_netplay_result_acked", "g_race_setup", "g_player_slots",
)


def allocate_ports(count):
    with ExitStack() as stack:
        sockets = [stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) for _ in range(count)]
        for peer in sockets:
            peer.bind(("127.0.0.1", 0))
        return [peer.getsockname()[1] for peer in sockets]


class Game:
    def __init__(self, stack, exe, env):
        self.child = subprocess.Popen([str(exe)], cwd=exe.parent, env=env)
        stack.callback(self.close)
        self.addresses = image_addresses(exe, SYMBOLS)
        self.read = stack.enter_context(open_read_process(self.child.pid, exe))

    def close(self):
        if self.child.poll() is None:
            self.child.terminate()
        self.child.wait(timeout=8)

    def state(self, drivers):
        def ints(symbol, count=1):
            return struct.unpack("<" + "i" * count, self.read(self.addresses[symbol], 4 * count))

        address = self.addresses["g_mfl_netplay_frame"]
        # Checked against the x86 v19 offsetof probe. Read together with the
        # car records so the shared camera is compared for the same snapshot.
        frame = self.read(address, 9304)
        camera = struct.unpack_from("<13I", frame, 9252)
        tick, clock, phase, course, round_no = struct.unpack_from("<5I", frame)
        result, winner, alive, *points = struct.unpack_from("<7I", frame, 336)
        points = tuple(points[:drivers])
        cars = [struct.unpack_from("<19I", frame, 32 + slot * 76) for slot in range(drivers)]
        setup_pointer = ints("g_race_setup")[0]
        slots = self.read(self.addresses["g_player_slots"], 16 * drivers)
        return {
            "tick": tick, "phase": phase, "course": course, "round": round_no,
            "clock": clock, "result": result, "winner": winner, "alive": alive, "points": points,
            "pos": [struct.unpack("<3f", struct.pack("<3I", *car[12:15])) for car in cars],
            "frame": (clock, course, tuple(cars), camera),
            "drawn": ints("g_mfl_netplay_drawn_tick")[0],
            "setup": ints("g_mfl_netplay_setup_stage")[0],
            "status": ints("g_mfl_netplay_status")[0],
            "phase_native": ints("g_race_phase")[0],
            "count": ints("player_count")[0],
            "slot_types": struct.unpack("<4i", self.read(setup_pointer + 0xB8, 16)) if setup_pointer else (),
            "controllers": [struct.unpack_from("<i", slots, i * 16)[0] for i in range(drivers)],
            "native_steps": ints("g_mfl_netplay_native_steps")[0],
            "native_points": ints("player_points", drivers),
            "ack": ints("g_mfl_netplay_result_acked")[0],
            "throttles": ints("g_mfl_group_throttles", drivers),
            "inputs": ints("g_mfl_group_inputs", drivers),
        }


def run(args, report):
    count = len(args.games)
    ports = allocate_ports(count)
    report.update(pids=[], controls={}, checks={}, ports=ports, samples=[])
    report["sha256"] = hashlib.sha256(args.games[0].read_bytes()).hexdigest()
    if any(hashlib.sha256(g.read_bytes()).hexdigest() != report["sha256"] for g in args.games):
        raise ValueError("Game builds must be identical")
    with ExitStack() as stack:
        host = stack.enter_context(Process(args.server,
            "host", {"name": "Owner"}, "--bind", "127.0.0.1:0", "--drivers", str(count),
            "--capacity", str(count), "--host-port", str(ports[0])))
        owner = host.read("listening")
        invite = host.command("invite", "invite")["code"]
        bad = stack.enter_context(Process(args.server, "join", {"name": "Old client", "invite": invite, "wire": 18}))
        report["checks"]["v18_rejected_by_group_room"] = bad.read("error")["reason"] == "version"
        host.command("configure 0 0 0 1 1", "configured")
        clients = []
        bridges = [owner["bridge"]]
        for slot in range(1, count):
            peer = stack.enter_context(Process(args.server,
                "join", {"name": f"Player {slot + 1}", "invite": invite},
                "--client-port", str(ports[slot])))
            joined = peer.read("joined")
            if (joined["slot"], joined["drivers"]) != (slot + 1, count):
                raise ValueError("Group room assigned the wrong native slot")
            bridges.append(joined["bridge"])
            clients.append(peer)
            peer.command(f"vehicle {slot % 4}", "status")
            if slot < count - 1:
                peer.command("ready", "status")
        report["checks"]["requires_every_driver"] = host.command("begin", "lobby_error")["reason"] == "driver_not_ready"
        clients[-1].command("ready", "status")
        plan = host.command("begin", "armed")
        report["driver_count"] = count
        report["plan"] = plan["match"]
        games = []
        for slot, exe in enumerate(args.games):
            profile = exe.parent / "netplay-profile"
            profile.mkdir(exist_ok=True)
            env = {key: value for key, value in os.environ.items() if not key.upper().startswith("MFL_")}
            env.update(
                LOCALAPPDATA=str(profile), MFL_QUICK_BATTLE_SMOKE="1", MFL_MULTIPLAYER_SMOKE="1",
                MFL_NETPLAY_ROLE="H" if slot == 0 else "C", MFL_NETPLAY_SLOT=str(slot + 1),
                MFL_NETPLAY_DRIVERS=str(count), MFL_NETPLAY_TEST_INPUT="1",
                MFL_NETPLAY_HOST_PORT=str(ports[0]), MFL_NETPLAY_CLIENT_PORT=str(ports[slot or 1]),
                MFL_NETPLAY_BRIDGE_PORT=str(bridges[slot]),
            )
            if slot == 0:
                env["MFL_NETPLAY_ROOM_RACE"] = plan["environment"]
                if args.rounds == 2:
                    env["MFL_NETPLAY_TEST_ADVANCE"] = "1"
            game = Game(stack, exe, env)
            report["pids"].append(game.child.pid)
            games.append(game)

        before = time.monotonic()
        frames = [{} for _ in games]
        suspended = None
        resume = False
        recovered = False
        inputs = False
        phases = set()
        positions = None
        motion = [0.0] * count
        expected = tuple(177 - i * 36 for i in range(count - 1))
        last_time = 0.0
        last = []
        outcomes = {}
        while time.monotonic() - before < args.timeout and all(g.child.poll() is None for g in games):
            now = time.monotonic()
            last = [game.state(count) for game in games]
            authority = last[0]
            tick = authority["tick"]
            phases.add(tuple((s["phase_native"], s["setup"], s["status"], s["count"]) for s in last))
            if now - last_time >= 2:
                report["samples"].append([{k: v for k, v in s.items() if k != "frame"} for s in last])
                last_time = now
            for i, state in enumerate(last):
                if state["phase"] == 6 and state["setup"] == 3 and (i == 0 or state["drawn"] == state["tick"]):
                    frames[i][(state["round"], state["tick"])] = state["frame"]
            if all(s["phase"] == 6 and s["count"] == count for s in last):
                if positions is None:
                    positions = authority["pos"]
                for slot, point in enumerate(authority["pos"]):
                    motion[slot] = max(motion[slot], sum((x - y) ** 2 for x, y in zip(point, positions[slot])) ** 0.5)
                rate = authority["throttles"][1:]
                if rate == expected and min(authority["inputs"][1:]) > 15:
                    inputs = True
                    if tick >= 205 and suspended is None:
                        clients[-1].command("disconnect", "suspended")
                        suspended = now
                        report["controls"]["disconnect_tick"] = tick
                    if resume:
                        recovered = True
                if suspended is not None and not resume and rate == (*expected[:-1], 0):
                    report["controls"]["neutral_ms"] = round((now - suspended) * 1000)
                    report["controls"]["returned_slot"] = clients[-1].command("reconnect", "resumed")["slot"]
                    resume = True
            if authority["phase"] in (7, 11) and authority["result"] and (
                all(s["phase"] == authority["phase"] and s["result"] == authority["result"] for s in last)
                and authority["ack"] == authority["result"]
            ):
                outcomes[authority["round"]] = [s["native_points"] for s in last]
                if len(outcomes) >= args.rounds or authority["phase"] == 11:
                    break
            time.sleep(0.018)

        if not last:
            raise ValueError("The game exited before the native load")
        common = set.intersection(*(set(group) for group in frames))
        different = sorted(k for k in common if any(group[k] != frames[0][k] for group in frames[1:]))
        status = host.command("status", "status")
        native = [s["native_points"] for s in last]
        report.update(common_steps=len(common), different=different, motion=motion, scores=native,
                      rounds=outcomes, final=[{k: v for k, v in a.items() if k != "frame"} for a in last],
                      phases=sorted(phases), server=status, exits=[g.child.poll() for g in games])
        checks = report["checks"]
        checks["independent_native_slots"] = all(s["count"] == count and s["setup"] == 3 and
            s["slot_types"] == (1,) * count + (0,) * (4 - count) and len(set(s["controllers"])) == count for s in last)
        checks["distinct_inputs"] = inputs and min(motion) >= 0.5
        checks["host_only_authority"] = last[0]["native_steps"] > 50 and all(s["native_steps"] == 0 for s in last[1:])
        checks["same_slot_resume"] = recovered and report["controls"].get("returned_slot") == count
        checks["synchronized_snapshots"] = len(common) > 20 and not different
        checks["moving_shared_camera"] = len({frames[0][key][3] for key in common}) >= 5
        checks["native_standings"] = last[0]["phase"] in (7, 11) and last[0]["result"] > 0 and all(
            s["phase"] == last[0]["phase"] and s["result"] == last[0]["result"] and
            s["native_points"] == native[0] for s in last)
        checks["requested_rounds_finished"] = len(outcomes) == args.rounds and all(
            all(points == round_points[0] for points in round_points) for round_points in outcomes.values())
        checks["all_drivers_acked"] = last[0]["ack"] != 0 and last[0]["ack"] == last[0]["result"]
        checks["no_game_crash"] = all(code is None for code in report["exits"])
        for peer in clients:
            peer.command("leave", "left")
        host.command("stop", "stopped")
        checks["clean_shutdown"] = all(p.proc.wait(timeout=5) == 0 for p in (host, *clients))
        report["passed"] = all(checks.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("games", type=Path, nargs="+")
    parser.add_argument("--timeout", type=int, default=135)
    parser.add_argument("--rounds", type=int, choices=(1, 2), default=1)
    args = parser.parse_args()
    args.server = args.server.resolve(strict=True)
    args.games = [game.resolve(strict=True) for game in args.games]
    if len(args.games) not in (3, 4) or len({p.parent for p in args.games}) != len(args.games):
        parser.error("Supply three or four separate game directories")
    report = {"passed": False}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            run(args, report)
        finally:
            json.dump(report, output, indent=2)
            print(json.dumps({k: v for k, v in report.items() if k not in ("samples", "phases", "final")}, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
