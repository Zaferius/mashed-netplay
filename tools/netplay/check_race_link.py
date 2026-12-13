"""Verify native host/client loopback with two separately rendering game processes."""

import argparse
from contextlib import ExitStack
import ctypes
from ctypes import wintypes as win
import hashlib
import json
import math
import os
from pathlib import Path
import socket
import struct
import subprocess
import time

from probe_title import image_addresses, open_read_process

COUNTERS = {
    "keyboard_reads": "g_mfl_keyboard_reads", "keyboard_writes": "g_mfl_keyboard_writes",
    "status": "g_mfl_netplay_status", "sent": "g_mfl_netplay_sent",
    "received": "g_mfl_netplay_received", "drawn_tick": "g_mfl_netplay_drawn_tick",
    "native_steps": "g_mfl_netplay_native_steps", "remote_throttle": "g_mfl_netplay_remote_throttle",
    "local_tick": "g_tick_number", "local_phase": "g_race_phase", "app_state": "g_app_state",
    "menu": "g_menu_current",
    "result_acked": "g_mfl_netplay_result_acked", "result_dropped": "g_mfl_netplay_result_dropped",
    "score_rows_drawn": "g_mfl_netplay_score_rows_drawn", "cup_winner": "g_mfl_netplay_cup_winner",
    "banner_id": "g_intro_banner_text_id",
    "countdown_waits": "g_mfl_netplay_countdown_waits",
    "match_banner_slot": "g_mfl_netplay_match_banner_slot", "match_banner_text": "g_mfl_netplay_match_banner_text",
    "winner_camera_slot": "g_camera_records_8c7480",
    "match_exit_acked": "g_mfl_netplay_match_exit_acked", "match_exit_dropped": "g_mfl_netplay_match_exit_dropped",
    "results_panel": "g_menu_panel_state_69c998", "menu_next_page": "g_menu_next_page",
    "rematches": "g_mfl_netplay_rematches", "results_stage": "g_menu_69cc48",
    "frontend": "g_frontend_state", "dialog": "g_message_state", "dialog_code": "g_message_code",
    "stats_lines": "g_tutorial_line_count",
    "setup_stage": "g_mfl_netplay_setup_stage", "setup_sends": "g_mfl_netplay_setup_sends",
    "setup_dropped": "g_mfl_netplay_setup_dropped",
}
POSES = struct.Struct("<6Iif" + "III16f" * 2)
RESULT = struct.Struct("<III2I2iII3f")
BODY = struct.Struct("<4I2f4I")
PICKUP = struct.Struct("<4B5f")
PICKUP_OFFSET = POSES.size + RESULT.size + 2 * BODY.size
PATH_OFFSET = PICKUP_OFFSET + 4 + 25 * PICKUP.size
PATH = struct.Struct("<If")
HAZARD_OFFSET = PATH_OFFSET + 8 * PATH.size
HAZARDS = struct.Struct("<3f49f")
INVENTORY_OFFSET = HAZARD_OFFSET + HAZARDS.size
INVENTORY = struct.Struct("<3If12f")
OIL_OFFSET = INVENTORY_OFFSET + 2 * INVENTORY.size
OIL_HEADER = struct.Struct("<9I")
OIL_SLICK = struct.Struct("<14f")
MORTAR_OFFSET = OIL_OFFSET + OIL_HEADER.size + 64 * OIL_SLICK.size
MORTAR_HEADER = struct.Struct("<5I")
MORTAR = struct.Struct("<If15f")
MORTAR_IMPACT = struct.Struct("<2I17fI")
ROCKET_OFFSET = MORTAR_OFFSET + MORTAR_HEADER.size + 32 * MORTAR.size + 8 + 16 * MORTAR_IMPACT.size
ROCKET_HEADER = struct.Struct("<4I")
ROCKET = struct.Struct("<If15fI")
MOTION_OFFSET = ROCKET_OFFSET + ROCKET_HEADER.size + 5 * ROCKET.size
MOTION = struct.Struct("<4fI4fI13f")
PROPS_OFFSET = MOTION_OFFSET + MOTION.size
PROP_HEADER = struct.Struct("<8I")
PROP = struct.Struct("<I13f")
MATRIX = struct.Struct("<3fI3fI3fI3fI")
CAR_STRIDE, CAR_MATRICES, CAR_MATRIX_CURRENT = 0xD04, 0x928, 0x9A8
KC_ENTRY_STRIDE, RW_FRAME_MODELLING = 0x114, 0x10
STANDINGS_BANNER = 0x40
WINNER_LABEL_BASE = 0x7C
MATCH_END_PHASE = 11
MATCH_EXIT_PHASE = 9
RESULTS_MENU_PAGE = 5
SETUP_WORDS = ("g_event_type", "g_team_mode", "game_mode", "player_count", "g_menu_powerup_set",
               "g_menu_markers_enabled", "g_menu_bot_skill_a", "g_menu_multiplayer_kind", "max_points_b",
               "g_menu_race_length_choice", "g_menu_event_course_index", "g_race_652f58")
SYMBOLS = tuple(COUNTERS.values()) + ("g_app_770f68", "g_mfl_netplay_frame", "g_player_inputs", "g_player_slots", "player_car",
                                      "player_points", "g_mfl_netplay_displayed_points", "g_kc_659340",
                                      "g_hudpanel_659aa8", "g_player_8d8b50",
                                      "g_results_screen_69d1f8", "g_course_counts_data",
                                      "g_mfl_netplay_local_setup", "g_mfl_netplay_setup", "g_vehicle_table",
                                      "g_player_status", "car_damage", "g_event_log_head", "g_event_log_type",
                                      "g_event_log_param", "g_event_log_args", "g_powerups", "g_powerup_count",
                                      "g_mfl_pickup_draws", "g_mfl_pickup_render_passes", "g_mfl_pickup_drops",
                                      "g_course_8c8860", "g_mfl_path_turns", "g_mfl_path_draws",
                                      "g_mfl_path_passes", "g_course_spline_8c5500", "g_course_8c53e0",
                                      "g_mfl_hazard_sample", "g_mfl_hazard_drops", "g_mfl_inventory_draws",
                                      "g_mfl_inventory_drops", "g_mfl_inventory_drawn_tick", "g_weapon_6a7c78",
                                      "player_weapon_slots", "g_weapon_6a7d28", "g_weapon_6a6238",
                                      "g_weapon_6a7ce8", "g_weapon_6a7c38", "g_ptank_plugin_offset",
                                      "g_mfl_oil_draw_tick", "g_mfl_oil_draw_passes", "g_mfl_oil_drops",
                                      "g_weapon_6a2a28", "g_mfl_mortar_draw_tick", "g_mfl_mortar_draw_mask",
                                      "g_mfl_mortar_draw_passes", "g_mfl_mortar_launch_sounds",
                                      "g_mfl_mortar_drops", "g_mfl_impact_captured", "g_mfl_impact_played",
                                      "g_mfl_impact_play_tick", "g_mfl_impact_drops", "g_mfl_last_impact",
                                      "g_explosion_queue", "g_explosion_queue_6a5a38",
                                      "g_effects_update_6c4210", "g_particles_6c40c0",
                                      "g_gfx_6c51a8", "g_gfx_6c51b0", "g_gfx_6c57b0", "g_gfx_6c57f8",
                                      "g_weapon_6a5dd0", "g_sfx_table", "g_voices", "g_mfl_rocket_drops",
                                      "g_mfl_rocket_draw_tick", "g_mfl_rocket_draw_mask",
                                      "g_mfl_rocket_launch_audio", "g_mfl_rocket_loop_start",
                                      "g_mfl_rocket_loop_stop", "g_car_8c7460", "g_mfl_spawns",
                                      "g_mfl_spawn_drops", "g_mfl_fx_counts", "g_mfl_exhaust_hash",
                                      "g_mfl_last_sparks", "g_mfl_spark_play_tick", "g_mfl_spark_drops",
                                      "g_particles_745c48", "g_particles_72dfd8", "g_weapon_6a7d38",
                                      "g_weapon_6a5a40", "g_mfl_prop_drawn", "g_mfl_prop_draw_tick",
                                      "g_mfl_prop_sounds", "g_mfl_prop_drops") + SETUP_WORDS


def allocate_ports():
    with (socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as host,
          socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client):
        for peer in (host, client):
            peer.bind(("127.0.0.1", 0))
        return host.getsockname()[1], client.getsockname()[1]


def environment(exe, role, ports, options):
    profile = exe.parent / "netplay-profile"
    profile.mkdir(exist_ok=True)
    return dict(os.environ, LOCALAPPDATA=str(profile), MFL_QUICK_BATTLE_SMOKE="1",
                MFL_MULTIPLAYER_SMOKE="1", MFL_NETPLAY_ROLE=role, MFL_NETPLAY_TEST_INPUT="1",
                MFL_NETPLAY_SHARED_KEYBOARD="1" if options.check_keyboard else "0",
                MFL_NETPLAY_TEST_SETUP=(
                    options.hazard_course[0].upper() if role == "H" and options.hazard_course else
                    "1" if options.alternate_setup == ("host" if role == "H" else "client") else "0"),
                MFL_NETPLAY_TEST_HAZARD_STEER="1" if options.check_hazards and options.hazard_course == "rouabout" else "0",
                MFL_NETPLAY_TEST_DROP_HAZARDS="1" if options.drop_hazards else "0",
                MFL_NETPLAY_TEST_INVENTORY="1" if options.check_inventory else "0",
                MFL_NETPLAY_TEST_DROP_INVENTORY="1" if options.drop_inventory else "0",
                MFL_NETPLAY_TEST_DROP_OIL="1" if options.drop_oil else "0",
                MFL_NETPLAY_TEST_OIL_EXPIRY="1" if options.check_oil_expiry else "0",
                MFL_NETPLAY_TEST_MORTAR="1" if options.check_mortar else "0",
                MFL_NETPLAY_TEST_DROP_MORTAR="1" if options.drop_mortar else "0",
                MFL_NETPLAY_TEST_DROP_IMPACT="1" if options.drop_mortar_impact else "0",
                MFL_NETPLAY_TEST_ROCKET="1" if options.check_rocket else "0",
                MFL_NETPLAY_TEST_FOLLOW="1" if options.check_follow else "0",
                MFL_NETPLAY_TEST_RESPAWN="1" if options.check_respawn else "0",
                MFL_NETPLAY_TEST_PROP={"mine": "M", "drum": "D"}.get(options.check_prop, "0"),
                MFL_NETPLAY_TEST_DROP_ROCKET="1" if options.drop_rocket else "0",
                MFL_NETPLAY_TEST_DROP_SETUP="1" if options.drop_setup else "0",
                MFL_NETPLAY_TEST_DROP_PICKUPS="1" if options.drop_pickups else "0",
                MFL_NETPLAY_TEST_DROP_RESULTS="1" if options.drop_results else "0",
                MFL_NETPLAY_TEST_ADVANCE="M" if options.full_match else "1" if options.rounds == 2 else "0",
                MFL_NETPLAY_TEST_DELAY_READY="1" if options.rounds == 2 or options.full_match else "0",
                MFL_NETPLAY_TEST_MATCH_EXIT="1" if options.post_match else "0",
                MFL_NETPLAY_TEST_REMATCH="1" if options.rematch else "0",
                MFL_NETPLAY_TEST_DROP_MATCH_EXIT="1" if options.drop_match_exit else "0",
                MFL_NETPLAY_HOST_PORT=str(ports[0]), MFL_NETPLAY_CLIENT_PORT=str(ports[1]))


def score_bars(read, entries):
    widths = [None, None]
    table = read(entries, 4 * KC_ENTRY_STRIDE)
    for row in range(4):
        base = row * KC_ENTRY_STRIDE
        slot, _, active = struct.unpack_from("<iII", table, base + 0x108)
        if not active or not 0 <= slot < 2:
            continue
        for part in (2, 5):
            if struct.unpack_from("<I", table, base + 4 * part)[0]:
                clump = struct.unpack_from("<I", table, base + 0x80 + 4 * part)[0]
                frame = struct.unpack("<I", read(clump + 4, 4))[0]
                widths[slot] = struct.unpack("<f", read(frame + RW_FRAME_MODELLING, 4))[0]
                break
    return widths


def native_body(read, addresses, slot):
    vehicle = read(addresses["g_vehicle_table"] + slot * 0x2AC, 0x2AC)
    flags, variant = struct.unpack_from("<II", vehicle, 0x294)
    status = struct.unpack("<I", read(addresses["g_player_status"] + 4 * slot, 4))[0]
    car = addresses["player_car"] + CAR_STRIDE * slot
    disabled = struct.unpack("<I", read(car + 0x10, 4))[0]
    damage = struct.unpack("<ff", read(addresses["car_damage"] + 40 * slot, 8))
    parts = [0] * 4
    for part, pointer in enumerate(struct.unpack_from("<128I", vehicle)):
        if pointer and read(pointer + 2, 1)[0] & 4:
            parts[part // 32] |= 1 << (part % 32)
    return (flags & 0x3438, variant, status, disabled, *damage, *parts)


def snapshot(read, addresses, client, inspect_body=False):
    def word(address):
        return struct.unpack("<i", read(address, 4))[0]

    base = addresses["g_mfl_netplay_frame"]
    # Read through the last mask in one operation so a single sample cannot mix two ticks.
    raw = read(base, PROPS_OFFSET + PROP_HEADER.size)
    values = POSES.unpack_from(raw)
    finish = RESULT.unpack_from(raw, POSES.size)
    poses = [values[11:23], values[30:42]]
    bodies = [BODY.unpack_from(raw, POSES.size + RESULT.size + slot * BODY.size) for slot in range(2)]
    result = {key: word(addresses[symbol]) for key, symbol in COUNTERS.items()}
    count = struct.unpack_from("<I", raw, PICKUP_OFFSET)[0]
    if count > 25:
        raise ValueError("Invalid snapshot pickup count")
    result["pickups"] = [PICKUP.unpack_from(raw, PICKUP_OFFSET + 4 + i * PICKUP.size) for i in range(count)]
    result["paths"] = [PATH.unpack_from(raw, PATH_OFFSET + i * PATH.size) for i in range(8)]
    if values[3] in (2, 6):
        result["hazards"] = HAZARDS.unpack_from(raw, HAZARD_OFFSET)
    result["inventory"] = [INVENTORY.unpack_from(raw, INVENTORY_OFFSET + i * INVENTORY.size) for i in range(2)]
    oil = OIL_HEADER.unpack_from(raw, OIL_OFFSET)
    result["oil_active"] = oil[0] | oil[1] << 32
    result["oil_visible"] = oil[2] | oil[3] << 32
    result["oil_bank_ticks"] = oil[4:8]
    mortar = MORTAR_HEADER.unpack_from(raw, MORTAR_OFFSET)
    result["mortar_active"], result["mortar_visible"] = mortar[:2]
    result["mortar_bank_ticks"] = mortar[2:4]
    rocket = ROCKET_HEADER.unpack_from(raw, ROCKET_OFFSET)
    motion = MOTION.unpack_from(raw, MOTION_OFFSET)
    result["prop_active"] = PROP_HEADER.unpack_from(raw, PROPS_OFFSET)[:2]
    result.update(angular=[motion[0:4], motion[5:9]], spawns=(motion[4], motion[9]),
                  camera=motion[10:22], fov=motion[22])
    result["rocket_active"], result["rocket_visible"], result["rocket_page_tick"] = rocket[:3]
    result.update(tick=values[0], clock=values[1], phase=values[2], course=values[3],
                  round=values[4], phase_timer=values[5], restart_grid=values[6],
                  countdown_seconds=values[7],
                  poses=poses, positions=[pose[9:] for pose in poses], bodies=bodies,
                  modes=[values[8:11], values[27:30]],
                  velocities=[values[23:26], values[42:45]], speeds=[values[26], values[45]])
    result["native_countdown_seconds"] = struct.unpack("<f", read(addresses["g_hudpanel_659aa8"], 4))[0]
    result["native_points"] = struct.unpack("<2i", read(addresses["player_points"], 8))
    result["native_wins"] = struct.unpack("<2i", read(addresses["g_player_8d8b50"], 8))
    result["results_order"] = struct.unpack("<2i", read(addresses["g_results_screen_69d1f8"], 8))
    if finish[0]:
        result["standings"] = {"id": finish[0], "winner": finish[1], "active": finish[2],
                               "points": finish[3:5], "changes": finish[5:7]}
        if values[2] in (MATCH_END_PHASE, MATCH_EXIT_PHASE):
            result["standings"]["winner_team"] = finish[8]
            result["winner_banner_x"] = finish[11]
        result["displayed_points"] = struct.unpack("<2I", read(addresses["g_mfl_netplay_displayed_points"], 8))
        if result["score_rows_drawn"] == 3 and result["local_phase"] in (7, MATCH_END_PHASE):
            result["score_target"] = word(addresses["max_points_b"])
            result["score_bars"] = score_bars(read, addresses["g_kc_659340"])
    result["pose_applied"] = False
    if client and values[0]:
        records = []
        for slot in range(2):
            car = addresses["player_car"] + slot * CAR_STRIDE
            matrix_index = word(car + CAR_MATRIX_CURRENT) & 1
            matrix = MATRIX.unpack(read(car + CAR_MATRICES + 64 * matrix_index, MATRIX.size))
            records.append(tuple(matrix[index] for index in (0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14)))
        result["pose_applied"] = raw == read(base, len(raw)) and records == poses
    if inspect_body and values[0] and values[2] in (5, 6, 7) and result["local_phase"] == values[2]:
        native = [native_body(read, addresses, slot) for slot in range(2)]
        physics = []
        for slot in range(2):
            car = addresses["player_car"] + slot * CAR_STRIDE
            physics.append((word(car + 4), *struct.unpack("<II", read(car + 0x9F0, 8))))
        result["body_applied"] = (native == bodies and physics == result["modes"] and raw == read(base, len(raw)))
    if not client:
        slots = addresses["g_player_slots"]
        controllers = [word(slots + slot * 16) for slot in range(2)]
        result["throttles"] = [read(addresses["g_player_inputs"] + 0x4C * controller + 4, 1)[0]
                               if 0 <= controller < 4 else None for controller in controllers]
    return result


def selected_setup(read, address):
    values = struct.unpack("<10I", read(address, 40))
    return dict(index=values[0], course=values[1], model_group=values[2], powerups=values[3],
                length=values[4], markers=values[5], vehicles=list(values[6:8]), colours=list(values[8:10]))


def local_setup(read, addresses):
    def word(address):
        return struct.unpack("<i", read(address, 4))[0]

    # Car.vehicle_id and PlayerSlot.team are both at offset 8. Controllers are local.
    return dict(course=word(addresses["g_course_counts_data"]),
                vehicles=[word(addresses["player_car"] + CAR_STRIDE * i + 8) for i in range(2)],
                colours=[word(addresses["g_player_slots"] + 16 * i + 8) for i in range(2)],
                **{key: word(addresses[key]) for key in SETUP_WORDS})


def setup_checks(report, options):
    choices = report["choices"]
    original = choices["host"]["local"]
    actual = report["round_setups"][1]["client"]
    checks = {
        "host_setup_accepted": original == choices["host"]["selected"] == choices["client"]["selected"],
        "native_setup_loaded": (
            actual["course"] == original["course"] and actual["g_race_652f58"] == original["index"]
            and actual["g_event_type"] == 6 + original["index"] // 15
            and actual["g_menu_event_course_index"] == original["model_group"]
            and actual["g_menu_powerup_set"] == original["powerups"]
            and actual["g_menu_race_length_choice"] == original["length"]
            and actual["g_menu_markers_enabled"] == original["markers"]
            and actual["vehicles"] == original["vehicles"] and actual["colours"] == original["colours"]),
    }
    if options.alternate_setup:
        checks["started_with_different_choices"] = all(
            original[key] != choices["client"]["local"][key]
            for key in ("index", "course", "model_group", "vehicles", "colours", "powerups", "length"))
        checks["alternate_peer_verified"] = choices[options.alternate_setup]["local"]["course"] == 3
    if options.hazard_course:
        checks["hazard_course_loaded"] = actual["course"] == {"rouabout": 2, "tierra": 6}[options.hazard_course]
    return checks


def frame_state(sample):
    return tuple(sample.get(key) for key in ("clock", "course", "poses", "velocities", "speeds", "modes",
                                             "bodies", "pickups", "paths", "hazards", "inventory", "oil_active",
                                             "mortar_active", "rocket_active", "prop_active", "angular", "spawns", "camera", "fov"))


class PropAudit:
    def __init__(self, kind):
        self.mine = kind == "mine"
        self.samples = [{}, {}]
        self.first = [None, None]
        self.removed = [False, False]
        self.released = [0, 0]
        self.second_grid = [{}, {}]
        self.drops = self.sounds = 0
        self.simulated = False

    def observe(self, client, read, a, row):
        tick = row["tick"]
        if not tick or row["local_phase"] != row["phase"] or row["phase"] not in (5, 6):
            return

        def word(address):
            return struct.unpack("<I", read(address, 4))[0]

        base = a["g_mfl_netplay_frame"]
        header = PROP_HEADER.unpack(read(base + PROPS_OFFSET, PROP_HEADER.size))
        group = 0 if self.mine else 1
        active, visible = header[group], header[group + 2]
        if client:
            self.sounds = word(a["g_mfl_prop_sounds"])
            if word(a["g_mfl_prop_draw_tick"]) != tick or word(a["g_mfl_prop_drawn"] + group*4) != visible:
                return
        else:
            self.drops = word(a["g_mfl_prop_drops"])
        grid = row["round"] == 2 and row["phase"] == 5
        if row["round"] != 1 and not grid:
            return
        if not grid and self.released[client] and not (active | visible) & self.released[client] and word(base) == tick:
            self.removed[client] = True
        verified = 0
        for i in range(32 if self.mine else 8):
            if not visible & (1 << i):
                continue
            slot = group * 32 + i
            entry = PROP.unpack(read(base + PROPS_OFFSET + PROP_HEADER.size + slot*PROP.size, PROP.size))
            if self.mine:
                p = a["g_weapon_6a7d38"] + 0x6c*i
                state, model = word(p + 0x60), word(p + 0x58)
            else:
                p = a["g_weapon_6a5a40"] + 0x44*i
                state, model = word(p + 0x2c), word(p + 0x30)
            if client and state in (2, 3):
                self.simulated = True
            if not model or (not client and state != entry[0]):
                continue
            frame = word(model + 4)
            pose = tuple(v for j, v in enumerate(MATRIX.unpack(read(frame + (16 if client else 80), 64)))
                         if j % 4 != 3)
            if word(base) != tick or pose != entry[2:]:
                continue
            if grid:
                if header[4 + slot//16] == tick:
                    verified |= 1 << i
                continue
            if entry[0] == 2 and self.first[client] is None:
                self.first[client] = tick
                self.released[client] = 1 << i
            if header[4 + slot//16] == tick:
                self.samples[client][tick, slot] = entry
        if grid and active == visible == verified and word(base) == tick:
            self.second_grid[client][tick] = active

    def finish(self, report, rounds):
        h, c = self.samples
        pairs = h.keys() & c.keys()
        matched = [k for k in pairs if h[k] == c[k]]
        states = {state: sum(h[k][0] == state for k in matched) for state in (1, 2, 3)}
        moving = [h[k][-3:] for k in sorted(matched) if h[k][0] == 2]
        travel = max((math.dist(moving[0], p) for p in moving), default=0)
        gh, gc = self.second_grid
        grids = sorted(gh.keys() & gc.keys())
        report["prop_audit"] = dict(first=self.first, drops=self.drops, sounds=self.sounds, states=states,
                                    matched=len(matched), common=len(pairs), travel=travel, removed=self.removed,
                                    simulated=self.simulated, grid_samples=len(grids),
                                    grid_masks=sorted({gh[t] for t in grids}))
        checks = report["checks"]
        checks["prop_native_pose"] = len(matched) == len(pairs) and states[2] >= 3 and not self.simulated
        checks["prop_loss_and_sound"] = (self.drops == 3 and all(self.first) and
                                         3 <= self.first[1] - self.first[0] <= 10 and self.sounds == 1)
        checks["prop_lifecycle"] = (states[3] >= 5 if self.mine else
                                    states[1] >= 5 and travel > 0.1 and all(self.removed))
        if rounds == 2:
            # The native reset removes only armed mines near the new starting position.
            checks["prop_grid_matches_host"] = len(grids) >= 3 and all(
                gh[t] == gc[t] and (self.mine or not gh[t]) for t in grids)


class MotionAudit:
    """Read the actual RenderWare frame and both car records independently of packet decoding."""

    def __init__(self):
        self.samples = [{}, {}]
        self.spawn = {}
        self.before = None
        self.drops = 0
        self.rebased = False
        self.drawn_mismatches = set()

    def observe(self, client, read, addresses, row):
        def word(address):
            return struct.unpack("<I", read(address, 4))[0]

        def matrix(address):
            return tuple(v for i, v in enumerate(MATRIX.unpack(read(address, 64))) if i % 4 != 3)

        if row["phase"] != 6 or row["local_phase"] != 6 or row["round"] != 1:
            return
        if client and (not row["pose_applied"] or row["drawn_tick"] != row["tick"]):
            return
        record = addresses["g_car_8c7460"]
        camera = word(record + 0x84)
        frame = word(camera + 4) if camera else 0
        if not frame:
            return
        pose = matrix(frame + RW_FRAME_MODELLING)
        fov = struct.unpack("<f", read(record + 0x58, 4))[0]
        angular = []
        for slot in range(2):
            car = addresses["player_car"] + CAR_STRIDE * slot
            angular.append(struct.unpack("<3f", read(car + 0x9BC, 12)) +
                           struct.unpack("<f", read(car + 0x9E8, 4)))
        spawns = struct.unpack("<2I", read(addresses["g_mfl_spawns"], 8))
        if not client:
            self.drops = word(addresses["g_mfl_spawn_drops"])
        tick = row["tick"]
        if tick != word(addresses["g_mfl_netplay_frame"]):
            return
        if (pose, fov, angular, spawns) != (row["camera"], row["fov"], row["angular"], row["spawns"]):
            if client and tick not in self.samples[client]:
                self.drawn_mismatches.add(tick)
            return
        if client:
            self.drawn_mismatches.discard(tick)
        self.samples[client][tick] = (pose, fov, angular, spawns)
        if not client and not spawns[1]:
            self.before = row["positions"][1]
        if spawns == (0, 1):
            key = "client" if client else "host"
            self.spawn.setdefault(key, dict(tick=tick, position=row["positions"][1]))
            if client:
                previous = 1 - (word(car + CAR_MATRIX_CURRENT) & 1)
                self.rebased |= matrix(car + CAR_MATRICES + 64 * previous) == row["poses"][1]

    def finish(self, report, respawn):
        host, client = self.samples
        common = sorted(host.keys() & client.keys())
        matched = [i for i in common if host[i] == client[i]]
        peaks = [max((math.dist(host[i][2][s][:3], (0, 0, 0)) for i in matched), default=0) for s in range(2)]
        travel = max((math.dist(host[i][0][9:], host[matched[0]][0][9:]) for i in matched), default=0)
        report["motion_audit"] = dict(host=len(host), drawn=len(client), common=len(common), matched=len(matched),
                                      camera_travel=travel, angular_peaks=peaks, spawn=self.spawn,
                                      dropped=self.drops, rebased=self.rebased,
                                      mismatched_draws=sorted(self.drawn_mismatches))
        checks = report["checks"]
        checks["shared_camera_and_spin"] = len(common) == len(matched) >= 40 and travel > 1 and min(peaks) > 0
        checks["native_motion_consistent"] = 100 * len(self.drawn_mismatches) <= len(client)
        if respawn:
            first, applied = self.spawn.get("host"), self.spawn.get("client")
            checks["mid_race_spawn"] = bool(first and applied and self.before and self.rebased
                and math.dist(first["position"], self.before) > 1 and self.drops == 3
                and 3 <= applied["tick"] - first["tick"] <= 12
                and sum(host[i][3] == (0, 1) for i in matched) >= 8)


def path_sample(read, addresses, row):
    """Read actual local modelling matrices, excluding RenderWare flags and padding."""
    base = addresses["g_course_8c8860"]
    raw = read(base, 8 * 0x50)
    turns = struct.unpack("<8I", read(addresses["g_mfl_path_turns"], 32))
    models = {}
    for i, (turn, cursor) in enumerate(row["paths"]):
        clump, child_a, child_b, x, y, z, time_on_path, path = struct.unpack_from("<I4x2I36x4fI", raw, i * 0x50)
        if bool(clump and path) != bool(turn):
            return None
        if not turn:
            continue
        if time_on_path != cursor or turns[i] + 1 != turn:
            return None
        models[i] = []
        for model in (clump, child_a, child_b):
            frame = struct.unpack("<I", read(model + 4, 4))[0]
            matrix = MATRIX.unpack(read(frame + RW_FRAME_MODELLING, MATRIX.size))
            models[i].append(tuple(value for j, value in enumerate(matrix) if j % 4 != 3))
        if models[i][0][-3:] != (x, y, z):
            return None
    draws = struct.unpack("<8I", read(addresses["g_mfl_path_draws"], 32))
    passes = struct.unpack("<I", read(addresses["g_mfl_path_passes"], 4))[0]
    if (not models or raw != read(base, len(raw)) or
            struct.unpack("<I", read(addresses["g_mfl_netplay_frame"], 4))[0] != row["tick"]):
        return None
    return models, draws, passes


class PathAudit:
    def __init__(self):
        self.pending = {}
        self.samples = {}
        self.compared = set()
        self.first_difference = None

    def observe(self, role, read, addresses, row):
        key = number, tick = row["round"], row["tick"]
        phase = row["phase"]
        if phase not in (5, 6, 7) or row["local_phase"] != phase or not tick:
            return
        sample = path_sample(read, addresses, row)
        if sample is None:
            return
        models, draws, passes = sample
        stats = self.samples.setdefault(number, dict(slots=list(models), matched=0, draws={}, moved=[], rotated=[]))
        counters = stats["draws"].setdefault(role, dict(start=draws, first_pass=passes))
        counters.update(last=draws, last_pass=passes)
        # Camera visibility may differ between the countdown, race and standings.
        # Only compare live racing matrices. Count actual draws in any round phase.
        if phase != 6 or key in self.compared:
            return
        pair = self.pending.setdefault(key, {})
        pair[role] = row["paths"], models
        if len(pair) != 2:
            return
        self.compared.add(key)
        del self.pending[key]
        if pair["host"] != pair["client"]:
            if self.first_difference is None:
                self.first_difference = dict(round=number, tick=tick, **pair)
            return
        stats["matched"] += 1
        first = stats.setdefault("first", models)
        for slot, poses in models.items():
            if slot not in stats["moved"] and math.dist(first[slot][0][-3:], poses[0][-3:]) > 0.01:
                stats["moved"].append(slot)
            if slot not in stats["rotated"] and all(math.dist(first[slot][j][:9], poses[j][:9]) > 0.1 for j in (1, 2)):
                stats["rotated"].append(slot)

    def update(self, report, rounds):
        report["path_audit"] = self.samples
        if self.first_difference is not None:
            report["first_path_difference"] = self.first_difference
        checks = report["checks"]
        checks["path_poses_match"] = bool(len(self.samples) == rounds and self.first_difference is None
            and all(s["matched"] >= 30 and set(s["slots"]) == set(s["moved"]) == set(s["rotated"])
                    for s in self.samples.values()))
        for role in ("host", "client"):
            checks[role + "_paths_drawn"] = all(
                role in s["draws"] and any(s["draws"][role]["last"][i] > s["draws"][role]["start"][i]
                                            for i in s["slots"]) for s in self.samples.values())


def pickup_sample(read, addresses, row):
    """Compare native slots and the first icon's local RenderWare frame to a stable snapshot."""
    def word(name):
        return struct.unpack("<I", read(addresses[name], 4))[0]

    count = word("g_powerup_count")
    if not count or count != len(row["pickups"]):
        return None
    raw = read(addresses["g_powerups"], count * 0x50)
    for i, expected in enumerate(row["pickups"]):
        offset = i * 0x50
        angle = struct.unpack_from("<f", raw, offset + 4)[0]
        remaining, state, icon, special = struct.unpack_from("<fIII", raw, offset + 0x1C)
        pos = struct.unpack_from("<3f", raw, offset + 0x38)
        if (state, icon, special, 0, remaining, angle, *pos) != expected:
            return None
    clump = struct.unpack_from("<I", raw)[0]
    frame = struct.unpack("<I", read(clump + 4, 4))[0]
    transform = read(frame + 0x10, MATRIX.size)
    matrix = MATRIX.unpack(transform)
    draws = word("g_mfl_pickup_draws")
    passes = word("g_mfl_pickup_render_passes")
    # The game updates the model and native slots before publishing the next
    # tick. A tick check alone cannot exclude a read spanning those writes.
    if (raw != read(addresses["g_powerups"], len(raw)) or transform != read(frame + 0x10, MATRIX.size)
            or word("g_mfl_netplay_frame") != row["tick"] or matrix[12:15] != row["pickups"][0][6:9]):
        return None
    return dict(tick=row["tick"], draws=draws, passes=passes, remaining=row["pickups"][0][4],
                angle=row["pickups"][0][5], basis=matrix[:3])


class PickupAudit:
    """Course 30 naturally takes slot zero and returns it five seconds later."""

    def __init__(self):
        self.events = {role: {} for role in ("host", "client")}
        self.frames = {}
        self.matched = set()
        self.mismatched = set()
        self.first_difference = None
        self.cycles = {}

    def observe(self, role, read, addresses, row):
        if row["round"] != 1 or row["local_phase"] != 6 or row["phase"] != 6:
            return
        sample = pickup_sample(read, addresses, row)
        if sample is None:
            return
        tick = row["tick"]
        state = row["pickups"][0][0]
        events = self.events[role]
        if state == 1 and "taken" not in events:
            events.setdefault("available", sample)
            events["before"] = sample
        elif state == 2:
            events.setdefault("taken", sample)
            events["hidden"] = sample
        elif state == 1 and "taken" in events:
            events.setdefault("returned", sample)
            if (sample["draws"] > events["returned"]["draws"]
                    and sample["angle"] > events["taken"]["angle"]):
                events.setdefault("redrawn", sample)
        pair = self.frames.setdefault(tick, {})
        pair[role] = (row["pickups"], sample["basis"])
        if len(pair) == 2 and tick not in self.matched:
            if pair["host"] == pair["client"]:
                self.matched.add(tick)
                for index, item in enumerate(row["pickups"]):
                    state, icon, special = item[:3]
                    if not special:
                        continue
                    cycle = self.cycles.setdefault(index, {})
                    if state == 1 and "taken" not in cycle:
                        cycle.setdefault("initial", (tick, icon))
                    elif state == 2 and "initial" in cycle:
                        cycle.setdefault("taken", (tick, icon))
                    elif state == 1 and "taken" in cycle:
                        cycle.setdefault("returned", (tick, icon))
            else:
                self.mismatched.add(tick)
                if self.first_difference is None:
                    self.first_difference = dict(tick=tick, host=pair["host"], client=pair["client"])

    def update(self, report, read, addresses, drop, random_icons):
        drops = struct.unpack("<2I", read(addresses["g_mfl_pickup_drops"], 8))
        if self.first_difference is not None:
            report["first_pickup_difference"] = self.first_difference
        if random_icons:
            # The two cars can collect different slots on the same lap. Follow
            # the same slot through all three states using only matched ticks.
            complete = {i: v for i, v in self.cycles.items() if "returned" in v}
            report["random_pickup_audit"] = dict(matched=len(self.matched), cycles=complete,
                                                  mismatches=sorted(self.mismatched))
            report["checks"]["random_pickups_match"] = bool(complete and len(self.matched) >= 30
                                                           and not self.mismatched)
            return
        # Require independent native matches in all three parts of the cycle.
        stages = [0, 0, 0]
        if "returned" in self.events["host"]:
            taken = self.events["host"]["taken"]["tick"]
            returned = self.events["host"]["returned"]["tick"]
            for tick in self.matched:
                stages[0 if tick < taken else 1 if tick < returned else 2] += 1
        report["pickup_audit"] = dict(events=self.events, matched=len(self.matched), stages=stages,
                                      mismatches=sorted(self.mismatched), drops=drops)
        checks = report["checks"]
        checks["native_pickups_match"] = min(stages) >= 10 and not self.mismatched
        if drop:
            checks["pickup_changes_dropped"] = drops == (3, 3)
        for role, events in self.events.items():
            checks[role + "_pickup_cycle"] = bool("redrawn" in events and "before" in events
                and events["available"]["draws"] < events["before"]["draws"]
                and events["hidden"]["passes"] - events["taken"]["passes"] >= 120
                and events["taken"]["draws"] == events["hidden"]["draws"]
                and events["taken"]["remaining"] > 4.5 and events["hidden"]["remaining"] < 0.5
                and events["redrawn"]["angle"] > events["taken"]["angle"])


class ImpactAudit:
    """Correlate newly logged host contacts with the client's actual vehicle records."""

    def __init__(self):
        self.cursor = None
        self.contacts = {}
        self.verified = {}
        self.wreck = None
        self.restart = None

    def observe(self, read, addresses, h, c):
        head = struct.unpack("<I", read(addresses["g_event_log_head"], 4))[0] & 255
        if self.cursor is not None and h["local_phase"] == h["phase"] == 6:
            for n in range((head - self.cursor) & 255):
                i = (self.cursor + n) & 255
                kind = struct.unpack("<I", read(addresses["g_event_log_type"] + 4 * i, 4))[0]
                if kind not in (3, 4):
                    continue
                slot = struct.unpack("<I", read(addresses["g_event_log_param"] + 4 * i, 4))[0] - 0xFF00
                pair = struct.unpack("<II", read(addresses["g_event_log_args"] + 32 * i, 8))
                if slot in (0, 1) and (kind == 3 or set(pair) == {0, 1}):
                    self.contacts.setdefault(kind, (h["round"], h["tick"]))
        self.cursor = head
        if not (h.get("body_applied") and c.get("body_applied") and c["pose_applied"]
                and h["round"] == c["round"] and h["tick"] == c["tick"] and frame_state(h) == frame_state(c)):
            return
        if h["phase"] == 6:
            for kind, (round_no, tick) in self.contacts.items():
                if h["round"] == round_no and 0 <= h["tick"] - tick <= 30 and c["drawn_tick"] == c["tick"]:
                    self.verified.setdefault(kind, h["tick"])
        for slot, (mode, body) in enumerate(zip(h["modes"], h["bodies"])):
            flags, variant, status, disabled, front, rear, *parts = body
            if (h["round"] == 1 and not mode[0] and disabled and status in (2, 3)
                    and flags & 0x38 == 0x38 and all(50 <= n <= 50.000003814697266 for n in (front, rear))
                    and any(parts)):
                if self.wreck is None:
                    self.wreck = dict(slot=slot, tick=h["tick"], body=body)
            if (self.wreck and self.wreck["slot"] == slot and h["round"] == 2 and h["phase"] == 5
                    and mode[0] and not mode[1] and not disabled and status == 1 and flags & 0x3038 == 8
                    and front == rear == 0 and any(parts) and parts != list(self.wreck["body"][6:])):
                self.restart = dict(slot=slot, tick=h["tick"], body=body)

    def update(self, report):
        report["impact_audit"] = dict(contacts=self.contacts, verified=self.verified,
                                      wreck=self.wreck, restart=self.restart)
        report["checks"].update(world_contact_drawn=3 in self.verified, car_contact_drawn=4 in self.verified,
                                damaged_body_preserved=bool(self.wreck), body_reset_on_grid=bool(self.restart))


def hazard_sample(read, addresses, expected):
    def matrix(base):
        return tuple(v for i, v in enumerate(MATRIX.unpack(read(base, MATRIX.size))) if i % 4 != 3)

    def model(object_ptr):
        frame = struct.unpack("<I", read(object_ptr + 4, 4))[0]
        return matrix(frame + RW_FRAME_MODELLING)

    cursors = struct.unpack("<3f", read(addresses["g_mfl_hazard_sample"], 12))
    if cursors != expected[:3]:
        return None
    base = addresses["g_course_8c53e0"]
    frame_a, frame_b = struct.unpack("<2I", read(base, 8))
    rotating = [model(frame_a), model(frame_b), matrix(base + 0x34), matrix(base + 0xa8)]
    length, second_length = struct.unpack("<f8xf", read(base + 0x108, 16))
    if length != second_length or tuple(v for pose in rotating for v in pose) + (length,) != expected[3:]:
        return None
    spline = addresses["g_course_spline_8c5500"]
    clumps = [struct.unpack("<I", read(spline + i * 0x58 + 4, 4))[0] for i in range(3)]
    poses = tuple(model(clump) for clump in clumps)
    if struct.unpack("<3f", read(addresses["g_mfl_hazard_sample"], 12)) != cursors:
        return None
    return poses


class HazardAudit:
    """Compare the host's native poses with the passive client's local frames."""

    def __init__(self):
        self.contacts = {}
        self.event_head = None
        self.first_difference = None
        self.pending = {}
        self.rounds = {}
        self.compared = set()

    def observe(self, role, read, addresses, row):
        number, tick = row["round"], row["tick"]
        racing = row["phase"] == row["local_phase"] == 6 and "hazards" in row
        if role == "host":
            head = struct.unpack("<I", read(addresses["g_event_log_head"], 4))[0] & 255
            if self.event_head is not None and racing:
                for n in range((head - self.event_head) & 255):
                    entry = (self.event_head + n) & 255
                    kind = struct.unpack("<I", read(addresses["g_event_log_type"] + 4 * entry, 4))[0]
                    source = struct.unpack("<I", read(addresses["g_event_log_param"] + 4 * entry, 4))[0]
                    if kind == 11 and source in (0xff00, 0xff01):
                        self.contacts.setdefault(number, dict(tick=tick, car=source - 0xff00))
            self.event_head = head
        key = number, tick
        if not racing or key in self.compared:
            return
        native = hazard_sample(read, addresses, row["hazards"])
        if native is None:
            return
        frame = addresses["g_mfl_netplay_frame"]
        if (struct.unpack("<I", read(frame, 4))[0] != tick or
                HAZARDS.unpack(read(frame + HAZARD_OFFSET, HAZARDS.size)) != row["hazards"]):
            return
        pair = self.pending.setdefault(key, {})
        pair[role] = row["hazards"], native
        if len(pair) != 2:
            return
        del self.pending[key]
        self.compared.add(key)
        if pair["host"] != pair["client"]:
            if self.first_difference is None:
                self.first_difference = dict(round=number, tick=tick, **pair)
            return
        values, poses = pair["host"]
        stats = self.rounds.setdefault(number, dict(first_tick=tick, first=values,
            first_poses=poses, matched=0, main_delta=0.0, tilt_delta=0.0, spline_distance=[0.0] * 3))
        stats["matched"] += 1
        stats["last_tick"] = tick
        stats["main_delta"] = max(stats["main_delta"], math.dist(values[3:12], stats["first"][3:12]))
        stats["tilt_delta"] = max(stats["tilt_delta"], math.dist(values[15:24], stats["first"][15:24]))
        for i, pose in enumerate(poses):
            stats["spline_distance"][i] = max(stats["spline_distance"][i],
                                               math.dist(pose[-3:], stats["first_poses"][i][-3:]))

    def update(self, report, read, addresses, options):
        drops = struct.unpack("<I", read(addresses["g_mfl_hazard_drops"], 4))[0]
        report["hazard_audit"] = dict(rounds=self.rounds, contacts=self.contacts, drops=drops,
                                       first_difference=self.first_difference)
        report["checks"]["hazard_frames_match"] = (
            len(self.rounds) == options.rounds and self.first_difference is None
            and all(s["matched"] >= 30 and s["main_delta"] > 0.1 and s["tilt_delta"] > 0.05
                    for s in self.rounds.values()))
        if options.require_hazard_contact:
            report["checks"]["contact_moves_spline_hazard"] = (
                1 in self.contacts and 1 in self.rounds
                and self.rounds[1]["first_tick"] <= self.contacts[1]["tick"] < self.rounds[1]["last_tick"]
                and max(self.rounds[1]["spline_distance"]) > 0.1)
        if options.rounds == 2:
            report["checks"]["hazards_reset_on_grid"] = (
                1 in self.rounds and 2 in self.rounds
                and self.rounds[1]["first"][:3] == self.rounds[2]["first"][:3]
                and self.rounds[1]["first_poses"] == self.rounds[2]["first_poses"])
        if options.drop_hazards:
            report["checks"]["hazard_snapshot_loss_recovered"] = (
                drops == 3 and 1 in self.rounds and self.rounds[1]["first_tick"] < 200
                and self.rounds[1]["last_tick"] > 210)


def equipped_model_state(read, clump):
    """Read the model's modelling matrix and RenderWare atomic render bits."""
    parent, link = struct.unpack("<2I", read(clump + 4, 8))
    native_matrix = MATRIX.unpack(read(parent + RW_FRAME_MODELLING, MATRIX.size))
    pose = tuple(v for i, v in enumerate(native_matrix) if i % 4 != 3)
    sentinel = clump + 8
    mask, index = 0, 0
    while link != sentinel and index < 32:
        flags = read(link - 0x40 + 2, 1)[0]
        if flags & 4:
            mask |= 1 << index
        link = struct.unpack("<I", read(link, 4))[0]
        index += 1
    return pose, mask


class InventoryAudit:
    """Verify Player 2's native oil pickup, use, drop and mounted render state."""

    def __init__(self):
        self.stages = {role: {} for role in ("host", "client")}
        self.samples = {"host": {}, "client": {}}
        self.second_grid = set()

    def observe(self, role, read, addresses, row):
        def word(addr):
            return struct.unpack("<I", read(addr, 4))[0]

        if row["round"] == 2 and row["phase"] == row["local_phase"] == 5 and row["tick"]:
            if all(not item[0] for item in row["inventory"]):
                self.second_grid.add(role)
            return
        if row["round"] != 1 or row["phase"] != 6 or row["local_phase"] != 6:
            return
        tick = row["tick"]
        item = row["inventory"][1]
        kind, shown, visible, charge = item[:4]
        descriptor = word(addresses["player_weapon_slots"] + 0xb4 + 0xa8)
        local = addresses["g_weapon_6a7c78"] + 0x10
        native_charge, active, owner, clump = struct.unpack("<f3I", read(local, 16))
        native_type = word(descriptor) if descriptor else 0
        draws = word(addresses["g_mfl_inventory_draws"] + 4)
        if role == "host":
            if kind != native_type or (kind == 19 and (not active or not owner or native_charge != charge)):
                return
        elif native_type or active or owner:
            return
        if kind == 19:
            if not shown or (role == "client" and word(addresses["g_mfl_inventory_drawn_tick"] + 4) != tick):
                return
            pose, mask = equipped_model_state(read, clump)
            if pose != item[4:] or mask != visible:
                return
        elif kind:
            return
        if (word(addresses["g_mfl_netplay_frame"]) != tick or
                INVENTORY.unpack(read(addresses["g_mfl_netplay_frame"] + INVENTORY_OFFSET + INVENTORY.size,
                                      INVENTORY.size)) != item):
            return

        stages = self.stages[role]
        info = dict(tick=tick, id=kind, charge=charge, draws=draws)
        if kind == 19:
            stage = "equipped" if charge == 1.0 else "used"
            stages.setdefault(stage, info)
            self.samples[role][tick] = item
        elif "used" in stages:
            stages.setdefault("dropped", info)
            stages["after_drop"] = info
        else:
            stages.setdefault("empty", info)

    def update(self, report, read, addresses, options):
        host, client = self.stages["host"], self.stages["client"]
        common = set(self.samples["host"]).intersection(self.samples["client"])
        matched = [tick for tick in common if self.samples["host"][tick] == self.samples["client"][tick]]
        full = sum(self.samples["host"][tick][3] == 1.0 for tick in matched)
        used = len(matched) - full
        drops = struct.unpack("<2I", read(addresses["g_mfl_inventory_drops"], 8))
        report["inventory_audit"] = dict(stages=self.stages, matched_full=full, matched_used=used,
                                          drops=drops, second_grid=sorted(self.second_grid))
        checks = report["checks"]
        checks["inventory_pickup_use_drop"] = (
            all(set(("empty", "equipped", "used", "dropped")) <= set(s) for s in (host, client))
            and full >= 5 and used >= 5 and len(matched) == len(common))
        checks["inventory_render_removed"] = (
            "after_drop" in client and client["dropped"]["draws"] > client["equipped"]["draws"]
            and client["after_drop"]["tick"] - client["dropped"]["tick"] >= 60
            and client["after_drop"]["draws"] == client["dropped"]["draws"])
        if options.drop_inventory:
            checks["inventory_snapshot_loss_recovered"] = bool(drops == (3, 3)
                and "dropped" in host and "dropped" in client
                and client["equipped"]["tick"] - host["equipped"]["tick"] >= 3
                and client["dropped"]["tick"] - host["dropped"]["tick"] >= 3)
        if options.rounds == 2:
            checks["inventory_empty_on_grid"] = self.second_grid == {"host", "client"}


def read_oil_particles(read, addresses, pool):
    plugin_offset = struct.unpack("<I", read(addresses["g_ptank_plugin_offset"], 4))[0]
    header = struct.unpack("<8I", read(addresses[pool], 32))
    if not header[1] or not header[7]:
        return None
    extension = struct.unpack("<I", read(header[1] + plugin_offset, 4))[0]
    count = struct.unpack("<I", read(extension + 4, 4))[0]
    if count > 64:
        raise ValueError("Invalid native oil particle count")
    matrices = read(header[7], MATRIX.size * count) if count else b""
    return tuple(tuple(v for j, v in enumerate(MATRIX.unpack_from(matrices, i * MATRIX.size))
                       if j % 4 != 3) for i in range(count))


class OilAudit:
    """Compare oil wire state, the host's physical record and both native render pools."""

    def __init__(self):
        self.samples = {"host": {}, "client": {}}
        self.born = {}
        self.cleared = set()
        self.missing = set()
        self.held = set()
        self.expired = {}
        self.expiry_life = {}

    def observe(self, role, read, addresses, row, watch_expiry=False):
        phase = row["phase"]
        if phase not in (5, 6, 7) or row["local_phase"] != phase or not row["tick"]:
            return
        tick = row["tick"]
        base = addresses["g_mfl_netplay_frame"]
        head = read(base + OIL_OFFSET, OIL_HEADER.size)
        native = struct.unpack("<Q", read(addresses["g_weapon_6a7d28"], 8))[0]
        active, visible = row["oil_active"], row["oil_visible"]
        if role == "host" and active != native:
            return
        if watch_expiry and row["round"] == 1 and role in self.born:
            # A winner scene can omit the course draw pass. The host keeps
            # ageing the pool during standings, so check its lifetime there too.
            slot = next(iter(self.born[role]["first"]))
            if visible & (1 << slot):
                life = struct.unpack("<f", read(base + OIL_OFFSET + OIL_HEADER.size + slot * OIL_SLICK.size, 4))[0]
                self.expiry_life[role] = max(self.expiry_life.get(role, 0), life)
            elif not active and not native and role not in self.expired:
                primary = read_oil_particles(read, addresses, "g_weapon_6a7ce8")
                shine = read_oil_particles(read, addresses, "g_weapon_6a7c38")
                if primary == () and shine == ():
                    age = struct.unpack("<f", read(addresses["g_weapon_6a6238"] + slot * 0x68, 4))[0]
                    self.expired[role] = dict(tick=tick, age=age, phase=phase)
        if phase == 7:
            return
        if role == "client":
            draw_tick = struct.unpack("<I", read(addresses["g_mfl_oil_draw_tick"], 4))[0]
            if draw_tick != tick or native:
                return
        primary = read_oil_particles(read, addresses, "g_weapon_6a7ce8")
        shine = read_oil_particles(read, addresses, "g_weapon_6a7c38")
        if primary is None or shine is None or len(primary) != visible.bit_count() or len(shine) != len(primary):
            return
        oil = {}
        for slot in range(64):
            if not visible & (1 << slot):
                continue
            sample = OIL_SLICK.unpack(read(base + OIL_OFFSET + OIL_HEADER.size + slot * OIL_SLICK.size,
                                           OIL_SLICK.size))
            life, scale, *pose = sample
            if role == "host":
                local = read(addresses["g_weapon_6a6238"] + slot * 0x68, 0x68)
                local_pose = tuple(v for j, v in enumerate(MATRIX.unpack_from(local, 0x18)) if j % 4 != 3)
                if (life, scale) != (struct.unpack_from("<f", local, 4)[0], struct.unpack_from("<f", local, 0x14)[0]
                                     ) or tuple(pose) != local_pose:
                    return
            i = len(oil)
            scaled = tuple(v * scale for v in pose[:9]) + tuple(pose[9:])
            raised = tuple(pose[:9]) + tuple(pose[9 + j] - 0.02 * pose[6 + j] for j in range(3))
            if (not all(math.isclose(a, b, abs_tol=3e-6) for a, b in zip(primary[i], scaled))
                    or not all(math.isclose(a, b, abs_tol=3e-6) for a, b in zip(shine[i], raised))):
                return
            oil[slot] = sample
        if (read(base + OIL_OFFSET, OIL_HEADER.size) != head or
                struct.unpack("<I", read(base, 4))[0] != tick):
            return
        if row["round"] == 2 and row["phase"] == 5 and not (active or visible or primary):
            self.cleared.add(role)
        if row["round"] != 1 or row["phase"] != 6:
            return
        if role == "client" and active and not visible:
            self.missing.add(tick)
        if not oil:
            return
        self.born.setdefault(role, dict(tick=tick, first=oil))
        if role == "client" and any(row["oil_bank_ticks"][i // 16] < tick for i in oil):
            self.held.add(tick)
            return
        self.samples[role][tick] = oil

    def update(self, report, read, addresses, options):
        host, client = self.samples["host"], self.samples["client"]
        common = set(host) & set(client)
        matching = sorted(t for t in common if host[t] == client[t])
        max_scale = max((v[1] for tick in matching for v in host[tick].values()), default=0)
        max_life = max((v[0] for tick in matching for v in host[tick].values()), default=0)
        drops = struct.unpack("<2I", read(addresses["g_mfl_oil_drops"], 8))
        report["oil_audit"] = dict(birth=self.born, drops=drops, missing_ticks=sorted(self.missing),
                                    held_ticks=sorted(self.held), matched=len(matching),
                                    max_scale=max_scale, max_life=max_life, cleared=sorted(self.cleared),
                                    expired=self.expired, last_life=self.expiry_life)
        checks = report["checks"]
        checks["oil_decal_and_shine_match"] = (len(matching) >= 30 and len(matching) == len(common)
                                               and max_scale > 1.2 and max_life > 0.05)
        if options.drop_oil:
            checks["oil_banks_recovered"] = (drops == (3, 3) and bool(self.missing and self.held and matching)
                                             and min(matching) > min(self.missing) and max(matching) > max(self.held))
        if options.rounds == 2:
            checks["oil_cleared_on_grid"] = self.cleared == {"host", "client"}
        if options.check_oil_expiry:
            checks["native_oil_expired"] = (
                "host" in self.expired and "client" in self.expired
                and all(self.expiry_life.get(role, 0) > 0.99 for role in ("host", "client"))
                and 70 <= self.expired["host"]["age"] < 70.1
                and abs(self.expired["host"]["tick"] - self.expired["client"]["tick"]) <= 3)


class MortarAudit:
    """Compare the authoritative flight and the passive native model and smoke pool."""

    def __init__(self):
        self.samples = {"host": {}, "client": {}}
        self.birth = {}
        self.removed = {}
        self.second_grid = set()
        self.missing = set()
        self.held = {}
        self.passive_shell = False
        self.observed = {}

    def observe(self, role, read, addresses, row):
        if row["phase"] not in (5, 6) or row["local_phase"] != row["phase"] or not row["tick"]:
            return

        def word(address):
            return struct.unpack("<I", read(address, 4))[0]

        base = addresses["g_mfl_netplay_frame"]
        tick = row["tick"]
        active, visible = row["mortar_active"], row["mortar_visible"]
        client = role == "client"

        def applied():
            return word(base) == tick and (not client or (
                word(addresses["g_mfl_mortar_draw_tick"]) == tick
                and word(addresses["g_mfl_mortar_draw_mask"]) == visible))

        if not applied():
            return
        native = read(addresses["g_weapon_6a2a28"], 32 * 0x110)
        native_active = sum(1 << i for i in range(32) if struct.unpack_from("<I", native, i * 0x110 + 4)[0])
        if client and native_active and applied():
            self.passive_shell = True
        if native_active != (0 if client else active):
            return
        if row["round"] == 2 and not active and not visible and row["phase"] == 5:
            self.second_grid.add(role)
            return
        if row["round"] != 1:
            return
        if not visible:
            if client and active and applied():
                self.missing.add(tick)
            if not active and role in self.birth and role not in self.removed:
                slot = self.birth[role]["slot"]
                count, _ = self.trail(read, addresses, struct.unpack_from("<I", native, slot * 0x110 + 0x58)[0])
                if applied() and (not client or count == 0):
                    self.removed[role] = tick
            return
        if visible.bit_count() != 1:
            return
        slot = visible.bit_length() - 1
        record = MORTAR.unpack(read(base + MORTAR_OFFSET + MORTAR_HEADER.size + slot * MORTAR.size,
                                    MORTAR.size))
        launch, age, *values = record
        pose, origin = tuple(values[:12]), values[12:]
        clump = struct.unpack_from("<I", native, slot * 0x110 + 0x48)[0]
        batch = struct.unpack_from("<I", native, slot * 0x110 + 0x58)[0]
        if not clump or not batch:
            return
        model = word(clump + 4)
        local = tuple(value for i, value in enumerate(MATRIX.unpack(read(model + RW_FRAME_MODELLING, MATRIX.size)))
                      if i % 4 != 3)
        count, smoke = self.trail(read, addresses, batch)
        if not applied():
            return
        self.observed.setdefault(role, dict(tick=tick, count=count, snapshot_pose=pose, model_pose=local,
                                            first_particles=smoke[:4]))
        if pose != local or not smoke:
            return
        if not client and age != struct.unpack_from("<f", native, slot * 0x110 + 0x4c)[0]:
            return
        self.birth.setdefault(role, dict(tick=tick, slot=slot, launch=launch, origin=origin, pose=pose,
                                         smoke_particles=count))
        source_tick = row["mortar_bank_ticks"][slot // 16]
        if source_tick < tick:
            self.held[tick] = (source_tick, record)
        else:
            closest = min(math.dist(pose[9:], point) for point in smoke)
            self.samples[role].setdefault(tick, (record, count, closest))

    @staticmethod
    def trail(read, addresses, batch):
        if not batch:
            return 0, ()
        atomic, _, _, positions = struct.unpack("<4I", read(batch + 0x14, 16))
        offset = struct.unpack("<I", read(addresses["g_ptank_plugin_offset"], 4))[0]
        extension = struct.unpack("<I", read(atomic + offset, 4))[0]
        count = struct.unpack("<I", read(extension + 4, 4))[0]
        if not 0 < count <= 30 or not positions:
            return count, ()
        return count, tuple(struct.iter_unpack("<3f", read(positions, count * 12)))

    def update(self, report, host_read, host_addresses, client_read, client_addresses, options):
        host, client = self.samples["host"], self.samples["client"]
        common = set(host) & set(client)
        matching = sorted(t for t in common if host[t][0] == client[t][0])
        native_smoke = [
            t for t in matching if host[t][1] >= 15 and client[t][1] >= 15 and host[t][2] < 1.5 and client[t][2] < 1.5]
        points = [host[t][0][11:14] for t in matching]
        motion = math.dist(points[0], points[-1]) if points else 0
        drops = struct.unpack("<2I", host_read(host_addresses["g_mfl_mortar_drops"], 8))
        launches = struct.unpack("<I", client_read(client_addresses["g_mfl_mortar_launch_sounds"], 4))[0]
        draws = struct.unpack("<I", client_read(client_addresses["g_mfl_mortar_draw_passes"], 4))[0]
        held = sorted(t for t, (source, record) in self.held.items()
                      if source in client and record == client[source][0])
        report["mortar_audit"] = dict(birth=self.birth, drops=drops, missing_ticks=sorted(self.missing),
                                     held_ticks=sorted(self.held), verified_held_ticks=held, matched=len(matching),
                                     sampled={role: len(samples) for role, samples in self.samples.items()},
                                     first_match=next(iter(matching), None), last_match=matching[-1] if matching else None,
                                     motion=motion, nearby_native_smoke=len(native_smoke), draw_passes=draws,
                                     smoke_counts={role: sorted({value[1] for value in samples.values()})
                                                   for role, samples in self.samples.items()},
                                     closest_smoke={role: min((value[2] for value in samples.values()), default=None)
                                                    for role, samples in self.samples.items()},
                                     launch_audio_pairs=launches,
                                     removed=self.removed, second_grid=sorted(self.second_grid),
                                     client_native_shell_active=self.passive_shell, first_observed=self.observed)
        checks = report["checks"]
        checks["mortar_model_and_smoke"] = (
            len(matching) >= 30 and len(matching) == len(common) and motion > 5 and len(native_smoke) >= 30)
        checks["mortar_single_launch_and_removal"] = (
            launches == 1 and not self.passive_shell and set(self.removed) == {"host", "client"}
            and abs(self.removed["host"] - self.removed["client"]) <= 3)
        if options.drop_mortar:
            checks["mortar_pages_recovered"] = (drops == (3, 3) and bool(self.missing and held and matching)
                                                 and min(matching) > min(self.missing) and max(matching) > max(held))
        if options.rounds == 2:
            checks["mortar_cleared_on_grid"] = self.second_grid == {"host", "client"}


class MortarImpactAudit:
    """Probe native emitter and sprite pools and the authoritative explosion queue."""

    def __init__(self):
        self.events = {}
        self.samples = {"host": {}, "client": {}}
        self.retired_sprites = set()
        self.second_grid = set()
        self.queue_writes = {"host": 0, "client": 0}
        self.matched_damage = set()
        self.client_replays = 0
        self.host_captures = 0
        self.dropped = 0

    def observe(self, role, read, addresses, row):
        tick = row["tick"]
        if row["phase"] not in (5, 6) or row["local_phase"] != row["phase"] or not tick:
            return

        def word(name):
            return struct.unpack("<I", read(addresses[name], 4))[0]

        base = addresses["g_mfl_netplay_frame"]
        flash_mask = word("g_gfx_6c51a8") & 0xffff
        ground_mask = word("g_gfx_6c57b0") & 0xffff
        if row["round"] == 2:
            if row["phase"] == 5 and not flash_mask and not ground_mask and not row["mortar_active"]:
                self.second_grid.add(role)
            return
        if row["round"] != 1 or row["phase"] != 6:
            return
        client = role == "client"
        self.queue_writes[role] = max(self.queue_writes[role], word("g_explosion_queue_6a5a38"))
        if client:
            self.client_replays = word("g_mfl_impact_played")
            if not self.client_replays:
                return
        else:
            self.dropped = word("g_mfl_impact_drops")
            self.host_captures = word("g_mfl_impact_captured")
            if not self.host_captures:
                return
        record = MORTAR_IMPACT.unpack(read(addresses["g_mfl_last_impact"], MORTAR_IMPACT.size))
        start = word("g_mfl_impact_play_tick") if client else record[1]
        if struct.unpack("<I", read(base, 4))[0] != tick or start > tick:
            return
        self.events.setdefault(role, (start, record))
        if tick - start > 80:
            if not flash_mask and not ground_mask:
                self.retired_sprites.add(role)
            return

        position, mark_pose = record[2:5], record[7:19]
        if not client and role not in self.matched_damage:
            queue = read(addresses["g_explosion_queue"], 100 * 36)
            if any(struct.unpack_from("<4f", queue, i + 20) == (*position, 2.0)
                   for i in range(0, len(queue), 36)):
                self.matched_damage.add(role)

        def sprite_matches(mask, first, expected, alpha):
            for i in range(16):
                if mask & (1 << i):
                    sprite = read(addresses[first] + i * 0x60, MATRIX.size + 4)
                    stored = tuple(v for axis, v in enumerate(MATRIX.unpack_from(sprite)) if axis % 4 != 3)
                    if stored[-len(expected):] == expected and sprite[MATRIX.size:] == bytes((255, 128, 0, alpha)):
                        return True
            return False

        emitters = read(addresses["g_effects_update_6c4210"] - 0xd0, 16 * 0xec)
        ages = [struct.unpack_from("<f", emitters, i + 0xd0)[0] for i in range(0, len(emitters), 0xec)
                if struct.unpack_from("<I", emitters, i + 0xd8)[0]
                and struct.unpack_from("<3f", emitters, i + 0xc0) == position]
        atom = struct.unpack("<I", read(addresses["g_particles_6c40c0"] + 4, 4))[0]
        plugin = struct.unpack("<I", read(atom + word("g_ptank_plugin_offset"), 4))[0]
        smoke = struct.unpack("<I", read(plugin + 4, 4))[0]
        if struct.unpack("<I", read(base, 4))[0] == tick:
            self.samples[role][tick] = (
                max(ages, default=0), smoke, sprite_matches(flash_mask, "g_gfx_6c51b0", position, 100),
                sprite_matches(ground_mask, "g_gfx_6c57f8", mark_pose, 64))

    def update(self, report, options):
        host = self.events.get("host")
        client = self.events.get("client")
        matched = bool(host and client and host[1] == client[1] and host[1][6] > 0)
        layers = {
            role: dict(smoke_ticks=sum(age > 0 and smoke > 0 for age, smoke, _, _ in samples.values()),
                       flash_ticks=sum(row[2] for row in samples.values()),
                       surface_ticks=sum(row[3] for row in samples.values()))
            for role, samples in self.samples.items()
        }
        report["mortar_impact_audit"] = dict(
            impact=self.events, layers=layers, capture_count=self.host_captures,
            replay_count=self.client_replays, dropped=self.dropped, native_queue=self.queue_writes,
            matched_damage=sorted(self.matched_damage),
            retired_sprites=sorted(self.retired_sprites), second_grid=sorted(self.second_grid))
        checks = report["checks"]
        checks["mortar_impact_layers"] = bool(
            matched and all(layer["smoke_ticks"] >= 15 and layer["flash_ticks"] >= 5 and layer["surface_ticks"] >= 5
                            for layer in layers.values()) and self.retired_sprites == {"host", "client"})
        checks["mortar_impact_once_and_host_only_damage"] = (
            self.host_captures == self.client_replays == 1 and self.matched_damage == {"host"}
            and not self.queue_writes["client"])
        if options.drop_mortar_impact:
            checks["mortar_impact_recovers_after_loss"] = bool(matched and self.dropped == 3 and client[0] == host[0] + 3)
        if options.rounds == 2:
            checks["mortar_impact_cleared_on_grid"] = self.second_grid == {"host", "client"}


class RocketAudit:
    """Read the native model, ribbon PTank and moving voice on both peers."""

    def __init__(self):
        self.samples = {"host": {}, "client": {}}
        self.birth = {}
        self.removed = {}
        self.second_grid = set()
        self.missing = set()
        self.held = {}
        self.client_simulated = False
        self.first_observed = {}
        self.bursts = {}
        self.exhaust = set()
        self.native_pairs = set()
        self.client_queue = 0

    def observe(self, role, read, addresses, row):
        tick = row["tick"]
        if row["phase"] not in (5, 6) or row["local_phase"] != row["phase"] or not tick:
            return

        def word(address):
            return struct.unpack("<I", read(address, 4))[0]

        base = addresses["g_mfl_netplay_frame"]
        active, visible = row["rocket_active"], row["rocket_visible"]
        client = role == "client"
        if row["round"] == 1 and row["phase"] == 6:
            if client:
                self.client_queue = max(self.client_queue, word(addresses["g_explosion_queue_6a5a38"]))
            if active and role not in self.exhaust:
                mask = int.from_bytes(read(addresses["g_particles_745c48"], 160), "little")
                while mask:
                    bit = mask & -mask
                    mask ^= bit
                    p = read(addresses["g_particles_72dfd8"] + (bit.bit_length()-1)*0x4c, 0x4c)
                    if (p[0x45] == 6 and 98 <= p[12] <= 158 and p[12] == p[13] == p[14]
                            and struct.unpack_from("<f", p, 0x38)[0] == 2.5):
                        self.exhaust.add(role)
                        break
            if word(addresses["g_mfl_fx_counts"] + 4) and role not in self.native_pairs:
                burst = MORTAR_IMPACT.unpack(read(addresses["g_mfl_last_sparks"], MORTAR_IMPACT.size))
                self.bursts[role] = burst
                pool = read(addresses["g_effects_update_6c4210"] - 0xd0, 16 * 0xec)
                if sum(bool(struct.unpack_from("<I", pool, i + 0xd8)[0])
                       and struct.unpack_from("<3f", pool, i + 0xc0) == burst[7:10]
                       for i in range(0, len(pool), 0xec)) >= 2:
                    self.native_pairs.add(role)

        def applied():
            return word(base) == tick and (not client or (
                word(addresses["g_mfl_rocket_draw_tick"]) == tick
                and word(addresses["g_mfl_rocket_draw_mask"]) == visible))

        if not applied():
            return
        native = read(addresses["g_weapon_6a5dd0"], 5 * 0x6c)
        native_active = sum(1 << i for i in range(5) if struct.unpack_from("<I", native, i * 0x6c + 0x50)[0])
        if client and native_active and applied():
            self.client_simulated = True
        if native_active != (0 if client else active):
            return
        if row["round"] == 2 and row["phase"] == 5 and not active and not visible:
            self.second_grid.add(role)
            return
        if row["round"] != 1:
            return
        if not visible:
            if client and active and applied():
                self.missing.add(tick)
            if not active and role in self.birth and role not in self.removed:
                shot = self.birth[role]
                ribbon = struct.unpack_from("<I", native, shot["slot"] * 0x6c + 0x68)[0]
                count, _ = MortarAudit.trail(read, addresses, word(ribbon + 0x28))
                voice_active, _ = self.voice(read, addresses, shot["owner"])
                if applied() and (not client or (not count and not voice_active)):
                    self.removed[role] = tick
            return
        if visible.bit_count() != 1:
            return
        slot = visible.bit_length() - 1
        record = ROCKET.unpack(read(base + ROCKET_OFFSET + ROCKET_HEADER.size + slot * ROCKET.size, ROCKET.size))
        pose, owner = record[2:14], record[17]
        clump, _, _, ribbon = struct.unpack_from("<4I", native, slot * 0x6c + 0x5c)
        if not clump or not ribbon or owner not in (0, 1):
            return
        model = word(clump + 4)
        local = tuple(v for i, v in enumerate(MATRIX.unpack(read(model + RW_FRAME_MODELLING, MATRIX.size)))
                      if i % 4 != 3)
        count, smoke = MortarAudit.trail(read, addresses, word(ribbon + 0x28))
        voice_active, voice_pos = self.voice(read, addresses, owner)
        if not applied():
            return
        self.first_observed.setdefault(role, dict(tick=tick, frame_pose=pose, model_pose=local, smoke=count,
                                                  voice_active=voice_active, voice_position=voice_pos))
        if pose != local or (not client and record[1] != struct.unpack_from("<f", native, slot * 0x6c + 0x18)[0]):
            return
        target = struct.unpack_from("<2i", native, slot * 0x6c + 0x54) if not client else None
        self.birth.setdefault(role, dict(tick=tick, launch=record[0], slot=slot, owner=owner, target=target, pose=pose))
        ribbon_present = bool(smoke and min(math.dist(pose[9:], point) for point in smoke) < 1.5)
        voice_matches = voice_active and math.dist(pose[9:], voice_pos) < 1e-5
        if row["rocket_page_tick"] < tick:
            if ribbon_present and voice_matches:
                self.held[tick] = row["rocket_page_tick"], record
        else:
            self.samples[role].setdefault(tick, (record, ribbon_present, voice_matches))

    @staticmethod
    def voice(read, addresses, owner):
        first = struct.unpack("<I", read(addresses["g_sfx_table"] + 0x14 * 0x25 * 4, 4))[0]
        voice = struct.unpack("<I", read(addresses["g_voices"] + (first + owner) * 8, 4))[0]
        state = read(voice + 0x34, 0x30)
        return bool(state[0] & 2), struct.unpack_from("<3f", state, 0x24)

    def update(self, report, host_read, host_addresses, client_read, client_addresses, options):
        host, client = self.samples["host"], self.samples["client"]
        common = set(host) & set(client)
        matching = sorted(t for t in common if host[t][0] == client[t][0])
        ribbons = sum(host[t][1] and client[t][1] for t in matching)
        voice_frames = sum(host[t][2] and client[t][2] for t in matching)
        drops = struct.unpack("<2I", host_read(host_addresses["g_mfl_rocket_drops"], 8))
        audio = [struct.unpack("<I", client_read(client_addresses["g_mfl_rocket_" + event], 4))[0]
                 for event in ("launch_audio", "loop_start", "loop_stop")]
        held = sorted(t for t, (source, record) in self.held.items() if source in client and record == client[source][0])
        motion = math.dist(host[matching[0]][0][11:14], host[matching[-1]][0][11:14]) if matching else 0
        report["rocket_audit"] = dict(birth=self.birth, dropped=drops, missing=sorted(self.missing), held=held,
                                     matched=len(matching), motion=motion, ribbons=ribbons, voice_frames=voice_frames,
                                     audio=audio, removed=self.removed, second_grid=sorted(self.second_grid),
                                     first_observed=self.first_observed, client_simulated=self.client_simulated)
        checks = report["checks"]
        if options.check_follow:
            checks["rocket_has_target"] = self.birth.get("host", {}).get("target") == (0, -1)
        checks["rocket_model_and_ribbon"] = (len(matching) == len(common)
                                             and ribbons >= (3 if options.check_follow else 30)
                                             and motion > (0.5 if options.check_follow else 5))
        checks["rocket_audio_and_removal"] = (audio == [1, 1, 1] and voice_frames >= (3 if options.check_follow else 20)
                                               and set(self.removed) == {"host", "client"}
                                               and abs(self.removed["host"] - self.removed["client"]) <= 3)
        checks["rocket_simulation_stays_on_host"] = not self.client_simulated and "host" in self.birth
        counts = [struct.unpack("<4I", read(a["g_mfl_fx_counts"], 16))
                  for read, a in ((host_read, host_addresses), (client_read, client_addresses))]
        hashes = [struct.unpack("<I", read(a["g_mfl_exhaust_hash"], 4))[0]
                  for read, a in ((host_read, host_addresses), (client_read, client_addresses))]
        played = struct.unpack("<I", client_read(client_addresses["g_mfl_spark_play_tick"], 4))[0]
        lost = struct.unpack("<I", host_read(host_addresses["g_mfl_spark_drops"], 4))[0]
        report["rocket_fx"] = dict(counts=counts, hashes=hashes, bursts=self.bursts, played=played, lost=lost,
                                   native_pairs=sorted(self.native_pairs), exhaust=sorted(self.exhaust),
                                   client_queue=self.client_queue)
        checks["rocket_exhaust"] = (len(self.exhaust) == 2 and hashes[0] == hashes[1]
                                    and counts[0][2] == counts[1][2] >= (1 if options.check_follow else 8))
        checks["rocket_burst"] = (counts[0][1] == counts[1][1] == 1 and len(self.native_pairs) == 2
                                  and self.bursts["host"] == self.bursts["client"] and not self.client_queue)
        if options.drop_rocket:
            checks["rocket_burst_recovered"] = bool(lost == 3 and self.bursts.get("host")
                                                     and 3 <= played - self.bursts["host"][1] <= 6)
        if options.drop_rocket:
            checks["rocket_pages_recovered"] = (drops == (3, 3) and bool(self.missing and held and matching)
                                                 and min(matching) > min(self.missing) and max(matching) > max(held))
        if options.rounds == 2:
            checks["rocket_cleared_on_grid"] = self.second_grid == {"host", "client"}


def score_panel_matches(sample, points):
    target = sample.get("score_target", 0)
    widths = sample.get("score_bars", (None, None))
    return target > 0 and all(width is not None and math.isclose(width, score / target, abs_tol=1e-6)
                              for width, score in zip(widths, points))


def standings_checks(host, client):
    finish = host.get("standings")
    if not finish:
        return {"host_standings_received": False, "result_acknowledged": False,
                "native_score_rows_match": False, "native_cup_winner_matches": False}
    return {
        "host_standings_received": (host["local_phase"] == client["local_phase"] == 7
                                    and host["banner_id"] == client["banner_id"] == STANDINGS_BANNER
                                    and finish == client.get("standings")),
        "result_acknowledged": host["result_acked"] == finish["id"],
        "native_score_rows_match": (host["score_rows_drawn"] == client["score_rows_drawn"] == 3
            and all(row["native_points"] == row.get("displayed_points") == finish["points"]
                    and score_panel_matches(row, finish["points"]) for row in (host, client))),
        "native_cup_winner_matches": host["cup_winner"] == client["cup_winner"] == finish["winner"],
    }


def match_checks(host, client, prior_results, first_round=1):
    finish = host.get("standings") if host["phase"] == MATCH_END_PHASE else None
    agreed = bool(finish and host["local_phase"] == client["local_phase"] == MATCH_END_PHASE
                  and client["round"] == host["round"] and client.get("standings") == finish)
    winner = finish["winner"] if finish else 0
    prior = prior_results.get(host["round"] - 1)
    return {
        "native_match_end": agreed,
        "match_acknowledged": bool(agreed and host["result_acked"] == finish["id"]),
        "final_totals_drawn": bool(agreed and winner in (1, 2) and finish["points"][winner - 1] == 8
            and all(row["native_points"] == row.get("displayed_points") == finish["points"]
                    and score_panel_matches(row, finish["points"]) for row in (host, client))),
        "match_winner_drawn": bool(agreed and winner and all(
            row["match_banner_slot"] == winner and row["winner_camera_slot"] == winner - 1
            and row["match_banner_text"] == WINNER_LABEL_BASE + finish["winner_team"]
            and row["winner_banner_x"] == 320.0 for row in (host, client))),
        "earlier_rounds_verified": bool(prior and all(n in prior_results for n in range(first_round, host["round"]))
            and prior["host"]["standings"]["id"] < finish["id"]) if agreed else False,
    }


def post_match_checks(host, client, winner_sample):
    finish = winner_sample["host"]["standings"] if winner_sample else None
    peers = (host, client)
    agreed = bool(finish and host["round"] == client["round"] == winner_sample["host"]["round"]
                  and all(row["phase"] == MATCH_EXIT_PHASE and row.get("standings") == finish for row in peers))
    winner = finish["winner"] if finish else None
    return {
        "match_exit_received": agreed,
        "match_exit_acknowledged": bool(agreed and host["match_exit_acked"] == finish["id"]),
        "native_results_panel": bool(agreed and all(
            row["menu_next_page"] == RESULTS_MENU_PAGE and row["results_panel"] == 1
            and row["results_order"] == (winner - 1, 2 - winner)
            and row["native_points"] == finish["points"] for row in peers)),
        "native_wins_awarded": bool(agreed and all(
            tuple(win - previous for win, previous in zip(row["native_wins"], winner_sample[role]["native_wins"]))
            == (int(winner == 1), int(winner == 2)) for role, row in zip(("host", "client"), peers))),
    }


def check_rematch(report, sample, matched, drawn):
    checks = report["checks"]
    h, c = sample["host"], sample["client"]
    checks["rematch_completed"] = False
    if "first_results" not in report:
        if all(post_match_checks(h, c, report.get("winner_sample")).values()):
            report["first_results"] = sample
        return

    first = report["first_results"]["host"]
    next_round = first["round"] + 1
    if (h["dialog"] == 2 and (h["dialog_code"] & 0xffffffff) == 0xff240000
            and h["results_order"] == c["results_order"] == first["results_order"]
            and c["results_stage"] == 1 and not c["stats_lines"] and not c["dialog"]):
        report.setdefault("rematch_dialog", sample)
    if h["rematches"] != 1 or c["rematches"] != 1:
        return
    if (h["phase"] == c["phase"] == h["local_phase"] == c["local_phase"] == 5
            and h["round"] == c["round"] == next_round
            and h["course"] == c["course"] == first["course"]
            and h["native_points"] == c["native_points"] == (4, 4)
            and h["native_wins"] == c["native_wins"] == first["native_wins"]
            and h["clock"] == c["clock"] and h["clock"] < first["clock"]
            and h["phase_timer"] == c["phase_timer"]
            and h["native_countdown_seconds"] == c["native_countdown_seconds"] == c["countdown_seconds"]
            and h["countdown_waits"] > first["countdown_waits"]):
        report.setdefault("rematch_countdown", sample)

    if "rematch_winner" not in report:
        if all(match_checks(h, c, report["round_results"], next_round).values()):
            report["rematch_winner"] = sample
    checks["host_confirmed_rematch"] = "rematch_dialog" in report
    checks["fresh_countdown_and_carried_wins"] = "rematch_countdown" in report
    checks["rematch_poses_drawn"] = len(matched) >= 5 and len(drawn) >= 3
    checks["rematch_completed"] = bool(
        all(post_match_checks(h, c, report.get("rematch_winner")).values())
        and h["frontend"] == c["frontend"] == 3 and h["results_stage"] == c["results_stage"] == 1
        and not c["stats_lines"]
        and sum(h["native_wins"]) == sum(first["native_wins"]) + 1
        and h["native_wins"] == c["native_wins"])


def set_test_focus(games, windows, foreground):
    """Only mark the smoke children. Never change Windows focus or generate keypresses."""
    user = ctypes.WinDLL("user32", use_last_error=True)
    user.GetWindowThreadProcessId.argtypes = (win.HWND, ctypes.POINTER(win.DWORD))
    user.SetPropW.argtypes = (win.HWND, win.LPCWSTR, win.HANDLE)
    user.RemovePropW.argtypes = (win.HWND, win.LPCWSTR)
    for role, hwnd in windows.items():
        owner = win.DWORD()
        if not hwnd or not user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner)) or owner.value != games[role].pid:
            raise ValueError("Invalid test game HWND")
    for hwnd in windows.values():
        if foreground is None:
            user.RemovePropW(hwnd, "MFL.Netplay.TestFocus")
        elif not user.SetPropW(hwnd, "MFL.Netplay.TestFocus", windows[foreground]):
            raise ctypes.WinError(ctypes.get_last_error())


def run(host, client, options, managed=None):
    rounds, full_match = options.rounds, options.full_match
    timeout = options.timeout if options.timeout is not None else 240 if full_match else 65
    ports = managed.ports if managed else allocate_ports()
    begin = time.monotonic()
    report = {"pids": {}, "ports": ports, "samples": [], "checks": {}, "exit_codes": {}, "round_results": {}}
    report["executable_sha256"] = hashlib.sha256(host.read_bytes()).hexdigest()
    report["sample_ms"] = options.sample_ms
    games = {}
    applied_ticks = set()
    client_local_ticks = {}
    drawn_ticks = set()
    host_frames = {}
    client_frames = {}
    matching_ticks = set()
    second_round_drawn = set()
    second_round_matched = set()
    rematch_matched = set()
    rematch_drawn = set()
    countdown_hold = None
    control_rounds = set()
    setups = report["round_setups"] = {}
    audit = ImpactAudit() if options.check_impacts else None
    pickups = PickupAudit() if options.check_pickups or options.check_random_pickups else None
    paths = PathAudit() if options.check_paths else None
    hazards = HazardAudit() if options.check_hazards else None
    inventory = InventoryAudit() if options.check_inventory else None
    oil = OilAudit() if options.check_oil else None
    mortar = MortarAudit() if options.check_mortar else None
    mortar_impact = MortarImpactAudit() if options.check_mortar_impact else None
    rocket = RocketAudit() if options.check_rocket else None
    motion_audit = MotionAudit() if options.check_motion else None
    props = PropAudit(options.check_prop) if options.check_prop else None
    first_positions = None
    maximum_motion = [0.0, 0.0]
    focus_start = None
    focus_samples = report["focus_samples"] = {"H": 0, "C": 0, "away": 0}
    try:
        with ExitStack() as stack:
            room = managed
            if managed:
                managed.attach(report)
            elif options.server:
                from room_process import RoomPair
                room = RoomPair(stack, options.server.resolve(strict=True), ports, report)
            launch = [("H", host), ("C", client)]
            for role, exe in reversed(launch) if options.client_first else launch:
                addresses = image_addresses(exe, SYMBOLS)
                env = environment(exe, role, ports, options)
                env.pop("MFL_NETPLAY_BRIDGE_PORT", None)
                for name in ("RACE", "COLOURS", "MODEL"):
                    env.pop(f"MFL_NETPLAY_ROOM_{name}", None)
                if managed and role == "H":
                    env["MFL_NETPLAY_ROOM_RACE"] = room.plan["environment"]
                    plan = room.plan["match"]
                    if "colours" in plan:
                        env["MFL_NETPLAY_ROOM_COLOURS"] = "".join(map(str, plan["colours"][:2]))
                    if "model_group" in plan["options"]:
                        env["MFL_NETPLAY_ROOM_MODEL"] = str(plan["options"]["model_group"])
                if room:
                    env["MFL_NETPLAY_BRIDGE_PORT"] = str(room.bridges[role])
                game = subprocess.Popen([str(exe)], cwd=exe.parent, env=env)
                games[role] = game
                report["pids"][role] = game.pid
                read = stack.enter_context(open_read_process(game.pid, exe))
                if role == "H":
                    read_host, host_addresses = read, addresses
                else:
                    read_client, client_addresses = read, addresses
            while time.monotonic() - begin < timeout and all(game.poll() is None for game in games.values()):
                h = snapshot(read_host, host_addresses, False, bool(audit))
                c = snapshot(read_client, client_addresses, True, bool(audit))
                if options.room_resume:
                    room.observe(h)
                if options.check_keyboard and h["phase"] == c["phase"] == 6:
                    if focus_start is None:
                        focus_start = h["tick"]
                        windows = {role: struct.unpack("<I", read(a["g_app_770f68"], 4))[0]
                                   for role, read, a in (("H", read_host, host_addresses),
                                                         ("C", read_client, client_addresses))}
                        focus = None
                    age = h["tick"] - focus_start
                    selected = "H" if age < 55 else "away" if age < 75 else "C"
                    if selected != focus:
                        set_test_focus(games, windows, None if selected == "away" else selected)
                        focus = selected
                    elif h["throttles"] == ([0, 0] if focus == "away" else [255, 177]):
                        focus_samples[focus] += 1
                if props:
                    props.observe(False, read_host, host_addresses, h)
                    props.observe(True, read_client, client_addresses, c)
                if motion_audit:
                    motion_audit.observe(False, read_host, host_addresses, h)
                    motion_audit.observe(True, read_client, client_addresses, c)
                if mortar:
                    mortar.observe("host", read_host, host_addresses, h)
                    mortar.observe("client", read_client, client_addresses, c)
                    mortar.update(report, read_host, host_addresses, read_client, client_addresses, options)
                if mortar_impact:
                    mortar_impact.observe("host", read_host, host_addresses, h)
                    mortar_impact.observe("client", read_client, client_addresses, c)
                    mortar_impact.update(report, options)
                if rocket:
                    rocket.observe("host", read_host, host_addresses, h)
                    rocket.observe("client", read_client, client_addresses, c)
                    rocket.update(report, read_host, host_addresses, read_client, client_addresses, options)
                if oil:
                    oil.observe("host", read_host, host_addresses, h, options.check_oil_expiry)
                    oil.observe("client", read_client, client_addresses, c, options.check_oil_expiry)
                    oil.update(report, read_host, host_addresses, options)
                if inventory:
                    inventory.observe("host", read_host, host_addresses, h)
                    inventory.observe("client", read_client, client_addresses, c)
                    inventory.update(report, read_host, host_addresses, options)
                if hazards:
                    hazards.observe("host", read_host, host_addresses, h)
                    hazards.observe("client", read_client, client_addresses, c)
                    hazards.update(report, read_host, host_addresses, options)
                if paths:
                    paths.observe("host", read_host, host_addresses, h)
                    paths.observe("client", read_client, client_addresses, c)
                    paths.update(report, rounds)
                if pickups:
                    pickups.observe("host", read_host, host_addresses, h)
                    pickups.observe("client", read_client, client_addresses, c)
                    pickups.update(report, read_host, host_addresses, options.drop_pickups, options.check_random_pickups)
                if audit:
                    audit.observe(read_host, host_addresses, h, c)
                    audit.update(report)
                elapsed = time.monotonic() - begin
                report["last_sample"] = {"seconds": round(elapsed, 2), "host": h, "client": c}
                if h["local_phase"] == 6 and h["throttles"] == [255, 177] and h["remote_throttle"] == 177:
                    control_rounds.add(h["round"])
                if (h["round"] == c["round"] and h["round"] not in setups
                        and h["phase"] == c["phase"] == h["local_phase"] == c["local_phase"] == 6):
                    setups[h["round"]] = {
                        "host": local_setup(read_host, host_addresses),
                        "client": local_setup(read_client, client_addresses),
                    }
                    if h["round"] == 1:
                        report["choices"] = {
                            role: {"local": selected_setup(read, addresses["g_mfl_netplay_local_setup"]),
                                   "selected": selected_setup(read, addresses["g_mfl_netplay_setup"])}
                            for role, read, addresses in (("host", read_host, host_addresses),
                                                          ("client", read_client, client_addresses))}
                        report["checks"].update(setup_checks(report, options))
                if (rounds == 2 or full_match) and h["round"] == c["round"] == 2 and h["local_phase"] == c["local_phase"] == 5:
                    if (h["phase_timer"] == c["phase_timer"] and h["clock"] == c["clock"] and
                        h["native_countdown_seconds"] == c["native_countdown_seconds"] == c["countdown_seconds"]):
                        report["second_countdown"] = report["last_sample"]
                    hold_state = (h["tick"], h["phase_timer"], h["clock"])
                    if countdown_hold and h["countdown_waits"] > countdown_hold[0] and hold_state == countdown_hold[1]:
                        report["second_countdown_hold"] = report["last_sample"]
                    countdown_hold = (h["countdown_waits"], hold_state)
                host_key = (h["round"], h["tick"])
                client_key = (c["round"], c["tick"])
                if h["phase"] == 6:
                    host_frames[host_key] = frame_state(h)
                if c["phase"] == 6 and c["pose_applied"]:
                    applied_ticks.add(client_key)
                    client_frames[client_key] = frame_state(c)
                    client_local_ticks.setdefault(c["round"], set()).add(c["local_tick"])
                    if c["drawn_tick"] == c["tick"]:
                        drawn_ticks.add(client_key)
                        if c["rematches"]:
                            rematch_drawn.add(client_key)
                        if c["round"] == 2:
                            second_round_drawn.add(c["tick"])
                    if first_positions is None:
                        first_positions = c["positions"]
                    for slot in range(2):
                        motion = math.dist(first_positions[slot], c["positions"][slot])
                        maximum_motion[slot] = max(maximum_motion[slot], motion)
                for tick in (host_key, client_key):
                    if tick in host_frames and host_frames[tick] == client_frames.get(tick):
                        matching_ticks.add(tick)
                        if h["rematches"] == c["rematches"] == 1:
                            rematch_matched.add(tick)
                        if h["round"] == c["round"] == 2:
                            second_round_matched.add(tick)
                if len(report["samples"]) < int(elapsed * 2) + 1:
                    report["samples"].append(report["last_sample"])
                checks = report["checks"]
                checks["setup_confirmed"] = all(row["setup_stage"] == 3 and row["setup_sends"] > 0
                                                for row in (h, c))
                checks["same_setup_every_round"] = bool(1 in setups
                    and set(setups) == set(range(1, h["round"] + 1))
                    and all(pair["host"] == pair["client"] == setups[1]["host"] for pair in setups.values()))
                if options.drop_setup:
                    checks["setup_and_ack_dropped"] = h["setup_dropped"] == c["setup_dropped"] == 3
                checks.update(connected=h["sent"] > 0 and c["sent"] > 0 and h["received"] > 0 and c["received"] > 0,
                              independent_controls=len(control_rounds) >= rounds,
                              passive=len(applied_ticks) >= 8 and len(client_local_ticks) >= rounds
                              and all(len(ticks) == 1 for ticks in client_local_ticks.values()) and h["native_steps"] > 8,
                              poses_applied=len(applied_ticks) >= 8 and min(maximum_motion) > 0.5,
                              host_poses_match=len(matching_ticks) >= 5,
                              locally_drawn=len(drawn_ticks) >= 3)
                if not options.disconnect and not options.check_oil_expiry:
                    if h["round"] == c["round"] and (full_match or h["round"] <= rounds):
                        result_checks = standings_checks(h, c)
                        if all(result_checks.values()):
                            report["round_results"].setdefault(h["round"], report["last_sample"])
                        if not full_match and h["round"] == rounds:
                            checks.update(result_checks)
                    if full_match:
                        if "winner_sample" not in report:
                            winner_checks = match_checks(h, c, report["round_results"])
                            checks.update(winner_checks)
                            if all(winner_checks.values()):
                                report["winner_sample"] = report["last_sample"]
                        checks["independent_controls"] = bool(h["round"] and
                            control_rounds == set(range(1, h["round"] + 1)))
                        if options.post_match:
                            if "first_results" not in report:
                                checks.update(post_match_checks(h, c, report.get("winner_sample")))
                            if options.rematch:
                                check_rematch(report, report["last_sample"], rematch_matched, rematch_drawn)
                            if options.drop_match_exit:
                                checks["initial_match_exit_messages_dropped"] = h["match_exit_dropped"] == 3
                                checks["initial_match_exit_acks_dropped"] = c["match_exit_dropped"] == 3
                    else:
                        checks["all_rounds_finished"] = len(report["round_results"]) == rounds
                    if options.drop_results:
                        checks["initial_result_messages_dropped"] = h["result_dropped"] == 3
                        if full_match:
                            checks["prior_results_sent_normally"] = all(
                                row["host"]["result_dropped"] == 0 for row in report["round_results"].values()
                                if not row["host"]["rematches"])
                    if rounds == 2 or full_match:
                        countdown = report.get("second_countdown")
                        first_result = report["round_results"].get(1)
                        hold = report.get("second_countdown_hold")
                        checks["second_countdown_synchronized"] = bool(countdown and hold
                            and countdown["host"]["clock"] > hold["host"]["clock"]
                            and hold["host"]["countdown_waits"] > 0)
                        checks["second_round_poses_drawn"] = len(second_round_drawn) >= 3 and len(second_round_matched) >= 5
                        checks["points_carried"] = bool(countdown and first_result
                            and countdown["host"]["native_points"] == countdown["client"]["native_points"]
                            == first_result["host"]["standings"]["points"])
                        if not full_match:
                            second_result = report["round_results"].get(2)
                            if pickups:
                                # Keep observing after the score is settled. A native damage
                                # update in this window previously stalled the receiver.
                                checks["late_standings_updates"] = bool(second_result
                                    and c["tick"] >= second_result["client"]["tick"] + 180
                                    and abs(h["tick"] - c["tick"]) <= 3
                                    and h["bodies"] == c["bodies"])
                            checks["distinct_result_ids"] = bool(first_result and second_result
                                and first_result["host"]["standings"]["id"] < second_result["host"]["standings"]["id"])
                if all(checks.values()) and checks.get("independent_controls"):
                    if options.disconnect and h["local_phase"] == 6 and h["remote_throttle"] == 177:
                        games["C"].terminate()
                        games["C"].wait(timeout=8)
                        cutoff = time.monotonic()
                        checks["peer_loss_neutral"] = False
                        while time.monotonic() - cutoff < 2 and games["H"].poll() is None:
                            after = snapshot(read_host, host_addresses, False)
                            if (after["local_phase"] == 6 and after["remote_throttle"] == 0
                                    and after["throttles"] == [255, 0]):
                                checks["peer_loss_neutral"] = True
                                report["neutral_after_disconnect_ms"] = round((time.monotonic() - cutoff) * 1000)
                                report["after_disconnect"] = after
                                break
                            time.sleep(0.025)
                        break
                    if not options.disconnect:
                        break
                time.sleep(options.sample_ms / 1000.0)
            if room:
                room.finish(options.room_resume, close=managed is None)
    except (OSError, ValueError) as error:
        report["error"] = str(error)
    finally:
        for role, game in games.items():
            report["exit_codes"][role] = game.poll()
            if game.poll() is None:
                game.terminate()
        for game in games.values():
            game.wait(timeout=8)

    common = sorted(host_frames.keys() & client_frames.keys())
    divergent = [k for k in common if host_frames[k] != client_frames[k]]
    report["checks"]["race_state_consistent"] = bool(common) and not divergent
    report["checks"]["no_unexpected_exit"] = all(code is None or (options.disconnect and role == "C"
        and report["checks"].get("peer_loss_neutral")) for role, code in report["exit_codes"].items())
    report.update(common_ticks=len(common), divergent_ticks=divergent,
                  applied_ticks=len(applied_ticks), drawn_ticks=len(drawn_ticks),
                  control_rounds=sorted(control_rounds),
                  rematch_drawn=len(rematch_drawn), rematch_matched=len(rematch_matched),
                  matching_host_ticks=len(matching_ticks),
                  second_round_drawn=len(second_round_drawn), second_round_matched=len(second_round_matched),
                  client_local_ticks={round_no: sorted(ticks) for round_no, ticks in client_local_ticks.items()},
                  max_displacement=maximum_motion)
    if motion_audit:
        motion_audit.finish(report, options.check_respawn)
    if options.check_keyboard and "last_sample" in report:
        rows = [report["last_sample"][role] for role in ("host", "client")]
        report["keyboard"] = [(r["keyboard_reads"], r["keyboard_writes"]) for r in rows]
        report["checks"]["foreground_keyboard_routed"] = all(
            min(r["keyboard_reads"], r["keyboard_writes"]) >= 12 for r in rows)
        report["checks"]["focus_change_and_neutral"] = min(focus_samples.values()) >= 4
    if props:
        props.finish(report, rounds)
    report["passed"] = (len(games) == 2 and "error" not in report
                        and report["checks"].get("independent_controls", False)
                        and (not options.disconnect or report["checks"].get("peer_loss_neutral", False))
                        and all(report["checks"].values()))
    options.output.parent.mkdir(parents=True, exist_ok=True)
    options.output.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items()
                      if key not in ("samples", "last_sample", "after_disconnect", "round_results",
                                     "second_countdown", "second_countdown_hold", "winner_sample", "first_results",
                                     "rematch_dialog", "rematch_countdown", "rematch_winner", "round_setups")}, indent=2))
    return 0 if report["passed"] else 1


def main(argv=None, managed=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("client", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--timeout", type=float)
    parser.add_argument("--sample-ms", type=int, default=25, choices=range(4, 51), metavar="4..50")
    parser.add_argument("--client-first", action="store_true")
    parser.add_argument("--server", type=Path, help="run the two games through MashedServer.exe")
    parser.add_argument("--room-resume", action="store_true", help="suspend and resume slot two while racing")
    parser.add_argument("--check-keyboard", action="store_true", help="feed both mapped throttles only in the foreground game")
    parser.add_argument("--alternate-setup", choices=("host", "client"),
                        help="give one peer different course, model, rules, colours and vehicle choices before loading")
    parser.add_argument("--hazard-course", choices=("rouabout", "tierra"),
                        help="choose a course with physics-driven spline objects")
    parser.add_argument("--check-hazards", action="store_true", help="compare native spline and rotating obstacles")
    parser.add_argument("--check-inventory", action="store_true", help="verify pickup, use and drop of the equipped model")
    parser.add_argument("--drop-inventory", action="store_true", help="skip three snapshots at equip and drop")
    parser.add_argument("--check-oil", action="store_true", help="verify native oil decal, shine and grid reset")
    parser.add_argument("--drop-oil", action="store_true", help="skip two groups of oil pages while keeping gameplay snapshots")
    parser.add_argument("--check-oil-expiry", action="store_true", help="stop the cars and watch the oil expire in one race")
    parser.add_argument("--check-mortar", action="store_true", help="verify native mortar flight, smoke and launch audio")
    parser.add_argument("--drop-mortar", action="store_true", help="omit three mortar pages at launch and again mid-flight")
    parser.add_argument("--check-mortar-impact", action="store_true", help="check the mortar blast, marker and native damage queue")
    parser.add_argument("--drop-mortar-impact", action="store_true", help="omit the first three mortar impact pages")
    parser.add_argument("--check-rocket", action="store_true", help="verify rocket model, ribbon and moving voice")
    parser.add_argument("--check-follow", action="store_true", help="verify a shorter flight with a native target")
    parser.add_argument("--check-motion", action="store_true", help="compare native camera matrices and angular velocity")
    parser.add_argument("--check-prop", choices=("mine", "drum"), help="verify dropped models on course 3")
    parser.add_argument("--check-respawn", action="store_true", help="call native car_spawn during racing and lose three updates")
    parser.add_argument("--drop-rocket", action="store_true", help="omit three rocket pages twice during flight")
    parser.add_argument("--drop-hazards", action="store_true", help="skip three snapshots after tick 200")
    parser.add_argument("--require-hazard-contact", action="store_true", help="require a car to move a spline obstacle")
    parser.add_argument("--drop-setup", action="store_true", help="skip the first three setup sends and replies")
    parser.add_argument("--check-impacts", action="store_true", help="check native contact, wreck and restart states")
    parser.add_argument("--check-paths", action="store_true", help="compare native course models and child rotations")
    parser.add_argument("--check-pickups", action="store_true", help="verify collection, hiding and return on course 30")
    parser.add_argument("--check-random-pickups", action="store_true", help="verify special slots on host course 3")
    parser.add_argument("--drop-pickups", action="store_true", help="skip three snapshots each at collection and return")
    parser.add_argument("--disconnect", action="store_true", help="verify neutral input after closing the client mid-race")
    parser.add_argument("--drop-results", action="store_true", help="skip the first three sends for the result under test")
    completion = parser.add_mutually_exclusive_group()
    completion.add_argument("--rounds", type=int, choices=(1, 2), default=1)
    completion.add_argument("--full-match", action="store_true", help="play to the native Standard Play winning score")
    completion.add_argument("--post-match", action="store_true", help="continue a full match into the native results menu")
    completion.add_argument("--rematch", action="store_true", help="confirm a second match from the host results menu")
    parser.add_argument("--drop-match-exit", action="store_true", help="skip the first three match exit sends and acknowledgements")
    args = parser.parse_args(argv)
    if args.room_resume and (not args.server or args.disconnect or args.full_match or args.post_match or args.rematch):
        parser.error("--room-resume needs --server and a normal race")
    args.post_match = args.post_match or args.rematch
    args.full_match = args.full_match or args.post_match
    args.check_pickups = args.check_pickups or args.drop_pickups
    args.check_oil = args.check_oil or args.drop_oil or args.check_oil_expiry
    args.check_mortar_impact = args.check_mortar_impact or args.drop_mortar_impact
    args.check_mortar = args.check_mortar or args.drop_mortar or args.check_mortar_impact
    args.check_rocket = args.check_rocket or args.drop_rocket or args.check_follow
    if args.check_follow and args.drop_rocket:
        parser.error("Use a separate long flight for both loss bursts.")
    args.check_motion = args.check_motion or args.check_respawn
    if args.check_keyboard and (args.full_match or args.rounds != 1 or args.disconnect):
        parser.error("Use --check-keyboard in a separate single round.")
    if args.check_prop and (args.alternate_setup != "host" or args.check_rocket or args.check_mortar or
                            args.check_respawn or args.disconnect or args.full_match):
        parser.error("Use --check-prop with --alternate-setup host in a separate race.")
    if args.check_respawn and (args.disconnect or args.full_match or args.check_impacts):
        parser.error("use the respawn fixture in a separate race from contact or match tests")
    if args.check_rocket and (args.alternate_setup != "host" or args.disconnect or args.full_match
                              or args.check_random_pickups or args.check_mortar):
        parser.error("The rocket exercise requires --alternate-setup host and its own complete race.")
    if args.check_mortar and (args.alternate_setup != "host" or args.disconnect or args.full_match
                              or args.check_random_pickups):
        parser.error("The mortar exercise needs --alternate-setup host and a race result.")
    args.check_inventory = args.check_inventory or args.drop_inventory or args.check_oil
    if args.check_oil_expiry and (args.rounds != 1 or args.full_match or args.drop_results):
        parser.error("The expiry exercise ends during the first race.")
    if args.check_inventory and (args.hazard_course or args.alternate_setup == "host" or args.disconnect or args.full_match):
        parser.error("The inventory exercise needs the default course 30 fixture and a race result.")
    args.check_hazards = args.check_hazards or args.drop_hazards or args.require_hazard_contact
    if args.check_hazards and (not args.hazard_course or args.full_match):
        parser.error("The hazard audit needs --hazard-course and an ordinary race.")
    if args.require_hazard_contact and args.hazard_course != "rouabout":
        parser.error("The scripted obstacle contact uses Rouabout.")
    if args.hazard_course and (args.alternate_setup or args.check_pickups or args.check_random_pickups or args.check_impacts):
        parser.error("The hazard courses use their own fixture without the course 30 or course 3 audits.")
    if args.check_paths and (args.disconnect or args.full_match):
        parser.error("The path check needs one or two complete ordinary rounds.")
    if args.check_random_pickups and (args.alternate_setup != "host" or args.disconnect or args.full_match):
        parser.error("The random pickup check requires --alternate-setup host and a complete ordinary race.")
    if args.check_pickups and (args.alternate_setup == "host" or args.disconnect or args.full_match):
        parser.error("The pickup cycle uses the default course 30 race with one or two complete rounds.")
    if args.check_impacts and args.rounds != 2:
        parser.error("--check-impacts uses --rounds 2 to verify the grid reset after elimination.")
    host, client = args.host.resolve(strict=True), args.client.resolve(strict=True)
    if host.parent == client.parent or host.read_bytes() != client.read_bytes():
        parser.error("Use identical executables in separate game directories.")
    if args.disconnect and (args.drop_results or args.rounds != 1 or args.full_match):
        parser.error("The mid-race disconnect exercise uses one round without injected result loss.")
    if args.drop_match_exit and not args.post_match:
        parser.error("--drop-match-exit requires --post-match or --rematch.")
    return run(host, client, args, managed)


if __name__ == "__main__":
    raise SystemExit(main())
