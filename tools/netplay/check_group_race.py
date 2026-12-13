"""Run native Standard Play in two to four independent game processes."""

import argparse
from contextlib import ExitStack
import hashlib
import json
import os
from pathlib import Path
import socket
from statistics import median
import struct
import subprocess
import time

from probe_title import image_addresses, open_read_process
from room_process import Process


SYMBOLS = (
    "g_mfl_netplay_frame", "g_mfl_netplay_drawn_tick", "g_mfl_netplay_setup_stage",
    "g_mfl_netplay_native_steps", "g_mfl_netplay_status", "g_mfl_group_throttles",
    "g_mfl_group_inputs", "g_race_phase", "player_count", "player_points",
    "g_mfl_netplay_result_acked", "g_race_setup", "g_player_slots", "g_mfl_netplay_setup",
)
WEAPON_SYMBOLS = (
    "g_mfl_flames_drawn", "g_mfl_lasers_drawn", "g_mfl_gun_turns_drawn", "g_mfl_fx_counts",
    "g_mfl_mortar_draw_mask", "g_mfl_rocket_draw_mask", "g_mfl_prop_drawn",
)
WEAPON_FIXTURES = {"firearms": "1", "projectiles": "2", "depth-charge": "3"}
SCENE_SYMBOLS = (
    "g_mfl_point_labels", "g_mfl_warning_masks", "g_mfl_fx_counts",
    "g_mfl_test_barrel_label", "g_mfl_render_barrel_label", "g_mfl_world_moved",
    "g_mfl_render_samples", "g_mfl_render_blends", "g_mfl_render_view_y", "g_mfl_render_elapsed",
    "g_particles_653168",
    "g_aux_camera", "g_vehicle_table", "g_mfl_netplay_cup_winner", "g_mfl_cup_view_window",
)
AIRSTRIKE_SYMBOLS = ("g_hudpanel_658538", "g_hudpanel_658450", "g_load_6582c0", "g_mfl_airstrike_impacts")
WRECK_SYMBOLS = ("g_mfl_wreck_flames", "g_mfl_wreck_flame_position", "g_mfl_wreck_part_flames")


def allocate_ports(count):
    with ExitStack() as stack:
        sockets = [stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) for _ in range(count)]
        for peer in sockets:
            peer.bind(("127.0.0.1", 0))
        return [peer.getsockname()[1] for peer in sockets]


class Game:
    def __init__(self, stack, exe, env, weapon_presentation=False, scene_presentation=False, wreck_fire=False, airstrike=False):
        self.child = subprocess.Popen([str(exe)], cwd=exe.parent, env=env)
        stack.callback(self.close)
        extra = (WEAPON_SYMBOLS if weapon_presentation else ()) + (SCENE_SYMBOLS if scene_presentation else ())
        if wreck_fire:
            extra += WRECK_SYMBOLS
        if airstrike:
            extra += AIRSTRIKE_SYMBOLS
        self.addresses = image_addresses(exe, SYMBOLS + extra)
        self.read = stack.enter_context(open_read_process(self.child.pid, exe))

    def close(self):
        if self.child.poll() is None:
            self.child.terminate()
        self.child.wait(timeout=8)

    def weapon_visuals(self):
        return [struct.unpack("<I", self.read(self.addresses[symbol] + offset, 4))[0]
                for symbol, offset in (
                    ("g_mfl_flames_drawn", 0), ("g_mfl_lasers_drawn", 0),
                    ("g_mfl_gun_turns_drawn", 0), ("g_mfl_fx_counts", 5 * 4),
                    ("g_mfl_fx_counts", 8 * 4), ("g_mfl_fx_counts", 9 * 4), ("g_mfl_fx_counts", 11 * 4),
                )]

    def projectile_visuals(self):
        def word(symbol):
            return struct.unpack("<I", self.read(self.addresses[symbol], 4))[0]

        mine, drum = struct.unpack("<2I", self.read(self.addresses["g_mfl_prop_drawn"], 8))
        oil = any(struct.unpack("<2I", self.read(self.addresses["g_mfl_netplay_frame"] + 1700, 8)))
        return [word("g_mfl_mortar_draw_mask"), word("g_mfl_rocket_draw_mask"), mine, oil, drum]

    def scene_visuals(self):
        def word(symbol, offset=0):
            return struct.unpack("<I", self.read(self.addresses[symbol] + offset, 4))[0]

        def value(symbol, offset=0):
            return struct.unpack("<f", self.read(self.addresses[symbol] + offset, 4))[0]

        return {
            "point_winner_labels": word("g_mfl_point_labels"),
            "warning_mask": word("g_mfl_warning_masks"),
            "warning_fade": max(value("g_particles_653168", 60 * slot) for slot in range(4)),
            "tyre_smoke": word("g_mfl_fx_counts", 12 * 4),
            "host_barrel": word("g_mfl_test_barrel_label"),
            "guest_barrel": word("g_mfl_render_barrel_label"),
            "moving_props": word("g_mfl_world_moved"),
            "render_samples": word("g_mfl_render_samples"),
            "interpolated_samples": word("g_mfl_render_blends"),
            "view_y": value("g_mfl_render_view_y"),
            "standings_time": value("g_mfl_render_elapsed"),
        }

    def wreck_fire(self):
        count = struct.unpack("<I", self.read(self.addresses[WRECK_SYMBOLS[0]], 4))[0]
        position = struct.unpack("<3f", self.read(self.addresses[WRECK_SYMBOLS[1]], 12))
        parts = struct.unpack("<I", self.read(self.addresses[WRECK_SYMBOLS[2]], 4))[0]
        return count, position, parts

    def cup_framing(self, winner):
        if not 1 <= winner <= 4:
            return None
        camera = struct.unpack("<I", self.read(self.addresses["g_aux_camera"], 4))[0]
        if not camera:
            return None
        frame = struct.unpack("<I", self.read(camera + 4, 4))[0]
        if not frame:
            return None
        drawn = struct.unpack("<I", self.read(self.addresses["g_mfl_netplay_cup_winner"], 4))[0]
        if drawn != winner:
            return None
        # The HUD resets the viewport after the cup, so use the view
        # window recorded in the actual car draw, not the idle camera.
        view_x, view_y = struct.unpack("<2f", self.read(self.addresses["g_mfl_cup_view_window"], 8))
        pose = struct.unpack("<16f", self.read(frame + 0x10, 64))
        centre = self.addresses["g_vehicle_table"] + (winner - 1) * 0x2ac + 0x258
        origin = struct.unpack("<3f", self.read(centre, 12))
        delta = [origin[i] - pose[12 + i] for i in range(3)]
        depth = sum(delta[i] * pose[8 + i] for i in range(3))
        if depth <= 0 or view_x <= 0 or view_y <= 0:
            return None
        return {
            "x": sum(delta[i] * pose[i] for i in range(3)) / (depth * view_x),
            "y": sum(delta[i] * pose[4 + i] for i in range(3)) / (depth * view_y),
            "depth": depth, "view_x": view_x, "view_y": view_y, "winner_drawn": drawn,
        }

    def airstrike(self, slot):
        cursor = self.addresses[AIRSTRIKE_SYMBOLS[0]] + 0x6c * slot
        x, y = struct.unpack("<2f", self.read(cursor, 8))
        state = struct.unpack("<I", self.read(cursor + 0x34, 4))[0]
        locked = struct.unpack("<I", self.read(cursor + 0x60, 4))[0]
        # A visible overlay needs at least one part and an attached cursor.
        overlays = self.read(self.addresses[AIRSTRIKE_SYMBOLS[1]], 0xa8)
        visible = any(struct.unpack_from("<I", overlays, i + 0x50)[0] == cursor
                      and struct.unpack_from("<I", overlays, i)[0] for i in (0, 0x54))
        missile = self.addresses[AIRSTRIKE_SYMBOLS[2]] + 0x64 * slot
        flight = struct.unpack("<I", self.read(missile + 0x44, 4))[0] == 1
        return {"x": x, "y": y, "cursor": state == 2, "visible": visible, "lock": bool(locked), "flight": flight}

    def state(self, drivers):
        def ints(symbol, count=1):
            return struct.unpack("<" + "i" * count, self.read(self.addresses[symbol], 4 * count))

        address = self.addresses["g_mfl_netplay_frame"]
        # Checked against the x86 v19 offsetof probe. Read together with the
        # car records so the shared camera is compared for the same snapshot.
        frame = self.read(address, 9304)
        # The host builds the next packet in this buffer. Confirm the read
        # before adding it to the cross-process comparison.
        frame_stable = frame == self.read(address, len(frame))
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
            "frame_stable": frame_stable,
            "drawn": ints("g_mfl_netplay_drawn_tick")[0],
            "setup": ints("g_mfl_netplay_setup_stage")[0],
            "model_group": ints("g_mfl_netplay_setup", 3)[2],
            "status": ints("g_mfl_netplay_status")[0],
            "phase_native": ints("g_race_phase")[0],
            "count": ints("player_count")[0],
            "slot_types": struct.unpack("<4i", self.read(setup_pointer + 0xB8, 16)) if setup_pointer else (),
            "controllers": [struct.unpack_from("<i", slots, i * 16)[0] for i in range(drivers)],
            "colours": [struct.unpack_from("<i", slots, i * 16 + 8)[0] for i in range(drivers)],
            "native_steps": ints("g_mfl_netplay_native_steps")[0],
            "native_points": ints("player_points", drivers),
            "ack": ints("g_mfl_netplay_result_acked")[0],
            "throttles": ints("g_mfl_group_throttles", drivers),
            "inputs": ints("g_mfl_group_inputs", drivers),
        }


def run(args, report):
    count = len(args.games)
    ports = allocate_ports(count)
    flexible = args.flexible_room
    report.update(pids=[], controls={}, checks={}, ports=ports, samples=[], sample_ms=18)
    report["sha256"] = hashlib.sha256(args.games[0].read_bytes()).hexdigest()
    if any(hashlib.sha256(g.read_bytes()).hexdigest() != report["sha256"] for g in args.games):
        raise ValueError("Game builds must be identical")
    with ExitStack() as stack:
        room_options = ["--flexible", "--capacity", "4"] if flexible else [
            "--drivers", str(count), "--capacity", str(count)]
        host = stack.enter_context(Process(args.server,
            "host", {"name": "Owner"}, "--bind", "127.0.0.1:0",
            *room_options, "--host-port", str(ports[0])))
        owner = host.read("listening")
        invite = host.command("invite", "invite")["code"]
        bad = stack.enter_context(Process(args.server, "join", {"name": "Old client", "invite": invite, "wire": 18}))
        report["checks"]["v18_rejected_by_group_room"] = bad.read("error")["reason"] == "version"
        if flexible:
            old_flexible = stack.enter_context(Process(args.server, "join",
                {"name": "Previous preview", "invite": invite, "wire": 24}))
            report["checks"]["previous_flexible_build_rejected"] = old_flexible.read("error")["reason"] == "version"
        custom = args.lobby_previews
        colours = (4, 5, 0, 1)[:count] if custom else tuple(range(count))
        track = args.track if args.track is not None else 0
        host.command(f"configure {track} 0 0 1 1" + (" 2" if custom else ""), "configured")
        if custom:
            host.command(f"colour {colours[0]}", "status")
        if flexible:
            report["checks"]["host_alone_cannot_start"] = (
                host.command("begin", "lobby_error")["reason"] == "need_two_drivers"
            )
        gap = flexible and count == 2 and not (args.scene_presentation or args.wreck_fire)
        if gap:
            departed = stack.enter_context(Process(args.server, "join", {"name": "Temporary", "invite": invite}))
            if departed.read("joined")["slot"] != 2:
                raise ValueError("Temporary player did not take the first free seat")
        clients = []
        bridges = [owner["bridge"]]
        for slot in range(1, count):
            peer = stack.enter_context(Process(args.server,
                "join", {"name": f"Player {slot + 1}", "invite": invite},
                "--client-port", str(ports[slot])))
            joined = peer.read("joined")
            if (joined["slot"], joined["drivers"]) != (slot + 1 + gap, 4 if flexible else count):
                raise ValueError("Group room assigned the wrong native slot")
            bridges.append(joined["bridge"])
            clients.append(peer)
            peer.command(f"vehicle {slot % 4}", "status")
            if custom:
                rejected_colour = peer.command(f"colour {colours[0]}", "lobby_error")
                report["checks"][f"colour_collision_slot_{slot + 1}"] = rejected_colour["reason"] == "colour_taken"
                peer.command(f"colour {colours[slot]}", "status")
            if not flexible and slot < count - 1:
                peer.command("ready", "status")
        if flexible:
            if gap:
                departed.command("leave", "left")
                deadline = time.monotonic() + 2
                while any(member["slot"] == 2 for member in host.command("status", "status")["players"]):
                    if time.monotonic() >= deadline:
                        raise ValueError("Departed room seat did not clear")
                    time.sleep(0.10)
            seats = [1, *range(2 + gap, count + 1 + gap)]
            report["checks"]["connected_guest_must_be_ready"] = (
                host.command("begin", "lobby_error")["reason"] == "driver_not_ready"
            )
            for peer in clients:
                peer.command("ready", "status")
            # The test sends the full configuration without the delay of a human lobby.
            time.sleep(0.35)
            plan = host.command("begin", "armed")
            report["checks"]["arms_ready_connected_roster"] = (
                plan["match"]["roster"] == seats + [0] * (4 - count)
                and all(member["ready"] for member in host.command("status", "status")["players"])
            )
            late = stack.enter_context(Process(args.server, "join", {"name": "Late guest", "invite": invite}))
            report["checks"]["race_roster_rejects_late_join"] = late.read("error")["reason"] == "busy"
            for peer in clients:
                peer.command("players", "status")
        else:
            report["checks"]["requires_every_driver"] = (
                host.command("begin", "lobby_error")["reason"] == "driver_not_ready"
            )
            clients[-1].command("ready", "status")
            plan = host.command("begin", "armed")
        report["driver_count"] = count
        report["plan"] = plan["match"]
        if custom:
            rejected_colour = host.command("colour 2", "lobby_error")
            report["checks"]["race_colours_locked_after_arm"] = rejected_colour["reason"] == "match_armed"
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
            if flexible:
                env.pop("MFL_QUICK_BATTLE_SMOKE")
                env.pop("MFL_MULTIPLAYER_SMOKE")
                env["MFL_NETPLAY_ROOM_START"] = "1"
            if slot == 0:
                env["MFL_NETPLAY_ROOM_RACE"] = plan["environment"]
                if custom:
                    env["MFL_NETPLAY_ROOM_COLOURS"] = "".join(map(str, plan["match"]["colours"][:count]))
                    env["MFL_NETPLAY_ROOM_MODEL"] = str(plan["match"]["options"]["model_group"])
                if args.rounds == 2:
                    env["MFL_NETPLAY_TEST_ADVANCE"] = "1"
            if args.weapon_presentation:
                env["MFL_NETPLAY_TEST_WEAPON_FX"] = WEAPON_FIXTURES[args.weapon_presentation]
            if args.scene_presentation:
                env["MFL_NETPLAY_TEST_SCENE"] = "1"
            if args.wreck_fire:
                env["MFL_NETPLAY_TEST_WRECK_FIRE"] = "1"
            if args.airstrike_shooter:
                env["MFL_NETPLAY_TEST_AIRSTRIKE"] = str(args.airstrike_shooter)
            game = Game(stack, exe, env, args.weapon_presentation, args.scene_presentation, args.wreck_fire,
                        bool(args.airstrike_shooter))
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
        visible_projectiles = [set() for _ in games[1:]]
        scene_samples = [[] for _ in games]
        cup_samples = [[] for _ in games]
        airstrike_samples = [[] for _ in games]
        scene_image_saved = False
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
                if state["phase"] == 6 and state["setup"] == 3 and state["frame_stable"] and (
                    i == 0 or state["drawn"] == state["tick"]
                ):
                    frames[i][(state["round"], state["tick"])] = state["frame"]
                if i and args.weapon_presentation in ("projectiles", "depth-charge") and state["phase"] == 6:
                    visible_projectiles[i - 1].update(k for k, value in enumerate(games[i].projectile_visuals()) if value)
                if args.airstrike_shooter and state["phase"] == 6 and state["tick"] >= 205:
                    airstrike_samples[i].append(games[i].airstrike(args.airstrike_shooter - 1) | {"tick": state["tick"]})
                if args.scene_presentation and state["phase"] in (6, 7):
                    scene_samples[i].append(games[i].scene_visuals() | {"phase": state["phase"], "round": state["round"]})
                    if state["phase"] == 7:
                        framing = games[i].cup_framing(state["winner"])
                        if framing:
                            cup_samples[i].append(framing | {"tick": state["tick"], "round": state["round"]})
                    if args.scene_image and i == 1 and not scene_image_saved:
                        scene = scene_samples[i][-1]
                        if (state["phase"] == 7 and framing and scene["point_winner_labels"]
                                and all(sum(row["round"] == state["round"] for row in samples) >= 5
                                        for samples in cup_samples)):
                            from ctypes import byref
                            from check_online_controls import Menu, USER, game_window, win
                            window = object.__new__(Menu)
                            window.hwnd = game_window(games[i].child.pid)
                            previous = USER.GetForegroundWindow()
                            cursor = win.POINT()
                            USER.GetCursorPos(byref(cursor))
                            try:
                                window.capture(args.scene_image)
                                scene_image_saved = True
                            except (OSError, TimeoutError) as error:
                                report["scene_image_error"] = str(error)
                                scene_image_saved = True
                            finally:
                                if previous:
                                    USER.SetForegroundWindow(previous)
                                USER.SetCursorPos(cursor.x, cursor.y)
            if all(s["phase"] == 6 and s["count"] == count for s in last):
                if positions is None:
                    positions = authority["pos"]
                for slot, point in enumerate(authority["pos"]):
                    motion[slot] = max(motion[slot], sum((x - y) ** 2 for x, y in zip(point, positions[slot])) ** 0.5)
                rate = authority["throttles"][1:]
                if rate == expected and min(authority["inputs"][1:]) > 15:
                    inputs = True
                    if tick >= (130 if args.wreck_fire or args.airstrike_shooter else 205) and suspended is None:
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
                scene_visible = not args.scene_presentation or (
                    all(samples and samples[-1]["point_winner_labels"] for samples in scene_samples) and
                    all(samples[-1]["standings_time"] >= 2.20 for samples in scene_samples[1:]))
                if (len(outcomes) >= args.rounds and scene_visible) or authority["phase"] == 11:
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
        if custom:
            checks["chosen_colours_loaded_on_every_driver"] = all(tuple(s["colours"]) == colours for s in last)
            checks["chosen_model_loaded_on_every_peer"] = all(s["model_group"] == 2 for s in last)
        checks["distinct_inputs"] = inputs and min(motion) >= 0.5
        checks["host_only_authority"] = last[0]["native_steps"] > 50 and all(s["native_steps"] == 0 for s in last[1:])
        checks["same_slot_resume"] = recovered and report["controls"].get("returned_slot") == count + gap
        if flexible:
            host.command("finish", "lobby_ready")
            if gap:
                next_peer = stack.enter_context(Process(args.server, "join",
                    {"name": "Next race", "invite": invite}))
                checks["adding_a_player_in_same_room"] = next_peer.read("joined")["slot"] == 2
                for peer in (*clients, next_peer):
                    peer.command("ready", "status")
                next_race = host.command("begin", "armed")["match"]
                checks["same_room_can_grow_to_three"] = next_race["roster"] == [1, 2, 3, 0]
                next_peer.command("leave", "left")
        checks["synchronized_snapshots"] = len(common) > 20 and not different
        checks["moving_shared_camera"] = len({frames[0][key][3] for key in common}) >= 5
        checks["native_standings"] = last[0]["phase"] in (7, 11) and last[0]["result"] > 0 and all(
            s["phase"] == last[0]["phase"] and s["result"] == last[0]["result"] and
            s["native_points"] == native[0] for s in last)
        checks["requested_rounds_finished"] = len(outcomes) == args.rounds and all(
            all(points == round_points[0] for points in round_points) for round_points in outcomes.values())
        checks["all_drivers_acked"] = last[0]["ack"] != 0 and last[0]["ack"] == last[0]["result"]
        checks["no_game_crash"] = all(code is None for code in report["exits"])
        if args.wreck_fire:
            report["wreck_fire"] = [game.wreck_fire() for game in games]
            host_fire = report["wreck_fire"][0]
            checks["wreck_flame_seen_at_same_position"] = bool(host_fire[0]) and all(
                visual[:2] == host_fire[:2] for visual in report["wreck_fire"][1:])
            checks["wreck_flame_follows_each_car"] = bool(host_fire[2]) and all(
                visual[2] == host_fire[2] for visual in report["wreck_fire"][1:])
        if args.airstrike_shooter:
            evidence = []
            for game, lane in zip(games, airstrike_samples):
                motion_y = [row["y"] for row in lane if row["cursor"] and row["tick"] < 248]
                impacts = struct.unpack("<I", game.read(game.addresses[AIRSTRIKE_SYMBOLS[3]], 4))[0]
                evidence.append({
                    "cursor_samples": sum(row["cursor"] for row in lane),
                    "visible_samples": sum(row["visible"] for row in lane),
                    "locked_samples": sum(row["lock"] for row in lane),
                    "flight_samples": sum(row["flight"] for row in lane),
                    "vertical_motion": max(motion_y) - min(motion_y) if motion_y else 0,
                    "native_impacts": impacts,
                    "first_flight": next((row["tick"] for row in lane if row["flight"]), None),
                    "last_aim": next((row for row in reversed(lane) if row["cursor"] and row["tick"] < 325), {}),
                })
            report["airstrike"] = evidence
            report["airstrike_shooter"] = args.airstrike_shooter
            checks["airstrike_crosshair_visible_and_moves_on_every_peer"] = all(
                row["visible_samples"] and row["vertical_motion"] >= 0.08 for row in evidence)
            checks["airstrike_locks_and_launches_on_every_peer"] = all(
                row["locked_samples"] and row["flight_samples"] for row in evidence)
            checks["airstrike_detonates_once_on_authority_only"] = (
                evidence[0]["native_impacts"] == 1 and all(not row["native_impacts"] for row in evidence[1:]))
        if args.scene_presentation:
            # Match each round separately. Horizontal view depends on the
            # display aspect, while vertical view and framing should agree.
            framing = []
            for lane in cup_samples:
                summaries = {}
                for round_no in outcomes:
                    samples = [row for row in lane if row["round"] == round_no]
                    if len(samples) >= 5:
                        summaries[round_no] = {
                            key: median(row[key] for row in samples) for key in ("x", "y", "depth", "view_x", "view_y")
                        } | {"samples": len(samples), "winner": samples[-1]["winner_drawn"]}
                framing.append(summaries)
            report["cup_framing"] = framing
            checks["point_winner_camera_matches_host"] = bool(outcomes) and all(
                round_no in framing[0] and round_no in peer
                and peer[round_no]["winner"] == framing[0][round_no]["winner"]
                and abs(peer[round_no]["view_y"] - framing[0][round_no]["view_y"]) <= 0.001
                and abs(peer[round_no]["x"] - framing[0][round_no]["x"]) <= 0.05
                and abs(peer[round_no]["y"] - framing[0][round_no]["y"]) <= 0.05
                for peer in framing[1:] for round_no in outcomes)
            peers = scene_samples[1:]
            report["scene_visuals"] = [
                {key: max(sample[key] for sample in lane) for key in lane[0]} if lane else {}
                for lane in scene_samples]
            checks["point_winner_replayed"] = all(any(row["point_winner_labels"] for row in lane) for lane in peers)
            checks["tyre_smoke_replayed"] = all(any(row["tyre_smoke"] for row in lane) for lane in peers)
            checks["warning_icon_fades_in"] = all(any(row["warning_mask"] and row["warning_fade"] > 0.1
                                                    for row in lane) for lane in peers)
            checks["camera_blended_during_race"] = all(any(row["interpolated_samples"] >= 20 and
                                                       row["view_y"] > 0 for row in lane) for lane in peers)
            checks["camera_does_not_jump_between_zoom_levels"] = all(
                not any(abs(b["view_y"] - a["view_y"]) >= 0.2 for a, b in zip(lane, lane[1:])
                        if a["phase"] == b["phase"] == 6 and a["round"] == b["round"])
                for lane in peers)
            checks["standings_time_never_reverses"] = all(
                sum(row["phase"] == 7 for row in lane) >= 20 and all(
                    b["standings_time"] >= a["standings_time"]
                    for a, b in zip(lane, lane[1:])
                    if a["phase"] == b["phase"] == 7 and a["round"] == b["round"])
                for lane in peers)
            barrel = max((row["host_barrel"] for row in scene_samples[0]), default=0)
            checks["native_barrel_moves_on_every_guest"] = bool(barrel) and all(
                any(row["guest_barrel"] == barrel for row in lane) for lane in peers)
        if args.weapon_presentation == "firearms":
            report["weapon_visuals"] = [game.weapon_visuals() for game in games]
            for index, effect in enumerate(("flamethrower_particles", "weapon_laser", "rotating_barrel",
                                            "gunfire_sparks", "shell_ejection", "shotgun_flash", "flashbang")):
                checks[effect] = all(peer[index] > 0 for peer in report["weapon_visuals"][1:])
        if args.weapon_presentation in ("projectiles", "depth-charge"):
            effects = ("mortar", "missile", "mine", "oil", "depth_charge")
            kinds = range(4) if args.weapon_presentation == "projectiles" else (4,)
            for index in kinds:
                checks[effects[index]] = all(index in observed for observed in visible_projectiles)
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
    parser.add_argument("--lobby-previews", action="store_true", help="race with custom colours and car model")
    parser.add_argument("--flexible-room", action="store_true", help="start with the current occupancy of a four-seat room")
    parser.add_argument("--weapon-presentation", choices=WEAPON_FIXTURES, nargs="?", const="firearms",
                        help="exercise native weapon visuals on every guest")
    parser.add_argument("--scene-presentation", action="store_true", help="audit the guest race render and result overlays")
    parser.add_argument("--scene-image", type=Path, help="capture the guest's Point Winner screen")
    parser.add_argument("--wreck-fire", action="store_true", help="damage a car and compare the native wreck flame")
    parser.add_argument("--airstrike-shooter", type=int, choices=(1, 2, 3, 4),
                        help="eliminate this driver and exercise the native airstrike on every peer")
    parser.add_argument("--track", type=int, help="configure a specific native Standard Play track")
    args = parser.parse_args()
    args.server = args.server.resolve(strict=True)
    args.games = [game.resolve(strict=True) for game in args.games]
    allowed = (2, 3, 4) if args.flexible_room else (3, 4)
    if len(args.games) not in allowed or len({p.parent for p in args.games}) != len(args.games):
        parser.error(f"Supply {allowed} separate game directories")
    if args.weapon_presentation and len(args.games) != 4:
        parser.error("Weapon presentation needs four drivers")
    if args.airstrike_shooter and (len(args.games) < 3 or args.airstrike_shooter > len(args.games)):
        parser.error("The airstrike fixture needs an occupied shooter seat in a three- or four-driver race")
    if args.scene_image and not args.scene_presentation:
        parser.error("A scene image requires the scene presentation audit")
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
