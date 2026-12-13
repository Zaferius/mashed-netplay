"""Exercise the actual in-game room pages and the private server bridge."""

import argparse
from contextlib import ExitStack
import ctypes
import json
import os
from pathlib import Path
import struct
import subprocess
import time

from check_room_launch import request_close
from check_room_ui import CALLBACK, USER, wait_until
from probe_title import image_addresses, open_read_process, read_state
from room_process import Process


FIELD_INVITATION = 2
FIELD_PASSWORD = 3
ROOM_PAGE = 0x102
ONLINE_PAGE = 0x100
CONNECTION_ACTION = 4
LEAVE_ACTION = 5
REOPEN_ACTION = 6


def game_window(pid):
    found = []

    @CALLBACK
    def each(hwnd, _):
        owner = ctypes.wintypes.DWORD()
        USER.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and USER.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    USER.EnumWindows(each, 0)
    return found[0] if found else None


def text_entry(hwnd, value):
    for character in value + "\r":
        if not USER.PostMessageW(hwnd, 0x0102, ord(character), 0):
            raise ValueError("Private game text entry failed")


def room_action(hwnd, action):
    USER.SetPropW.argtypes = ctypes.wintypes.HWND, ctypes.wintypes.LPCWSTR, ctypes.wintypes.HANDLE
    USER.SetPropW.restype = ctypes.wintypes.BOOL
    if not USER.SetPropW(hwnd, "MFL.Netplay.TestRoomAction", action):
        raise ctypes.WinError(ctypes.get_last_error())


def check(exe, report, mode, drivers, exercise_actions=False, screenshot=None):
    server = exe.with_name("MashedServer.exe").resolve(strict=True)
    addresses = image_addresses(exe, (
        "g_menu_records", "g_menu_current", "g_menu_page_item_lists",
        "g_mfl_online_editing", "g_mfl_online_seat", "g_mfl_online_game",
    ))
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("MFL_")}
    env.update(MFL_NETPLAY_MENU_SMOKE=mode, LOCALAPPDATA=str(exe.parent / "netplay-profile"))
    with ExitStack() as stack:
        owner = None
        if mode != "H":
            room_password = "Private test only" if mode == "P" else ""
            owner = stack.enter_context(Process(server, "host",
                {"name": "Menu host", "password": room_password},
                "--lobby", "--bind", "127.0.0.1:0", "--drivers", str(drivers)))
            owner.read("listening")
            owner.command("configure 0 0 0 1 1", "configured")
            invite = owner.command("invite", "invite")["code"]
        child = subprocess.Popen([str(exe)], cwd=exe.parent, env=env)

        def cleanup():
            if child.poll() is None:
                request_close(child.pid, exe)
            child.wait(timeout=20)

        stack.callback(cleanup)
        hwnd = wait_until(lambda: game_window(child.pid), 30)
        read = stack.enter_context(open_read_process(child.pid, exe))

        def word(key):
            return struct.unpack("<i", read(addresses[key], 4))[0]

        def page():
            depth = word("g_menu_current")
            if 0 < depth < 14:
                return struct.unpack("<i", read(addresses["g_menu_records"] + depth * 64 + 4, 4))[0]
            return -1

        if owner:
            wait_until(lambda: word("g_mfl_online_editing") == FIELD_INVITATION, 35)
            text_entry(hwnd, invite)
            if room_password:
                try:
                    wait_until(lambda: word("g_mfl_online_editing") == FIELD_PASSWORD, 30)
                except TimeoutError:
                    depth = word("g_menu_current")
                    row = struct.unpack("<i", read(addresses["g_menu_records"] + depth * 64 + 8, 4))[0] if 0 < depth < 14 else -1
                    report["password_prompt_state"] = {"page": page(), "row": row, "editing": word("g_mfl_online_editing")}
                    raise
                text_entry(hwnd, room_password)
        expected = 1 if mode == "H" else 2
        wait_until(lambda: page() == ROOM_PAGE and word("g_mfl_online_seat") == expected, 40)
        original_table = struct.unpack("<I", read(addresses["g_menu_page_item_lists"] + 4, 4))[0]
        menu_items = struct.unpack("<39I", read(original_table, 39 * 4))
        report["one_multiplayer_entry"] = (
            menu_items[15:17] == (0xff050000, 0x105)
            and menu_items.count(0x105) == 1 and 0x1700 not in menu_items
            and menu_items[-1] == 0xff070000
        )
        report["native_lobby"] = page() == ROOM_PAGE
        report["authenticated_slot"] = word("g_mfl_online_seat")

        if mode == "H" and exercise_actions:
            room_action(hwnd, LEAVE_ACTION)
            wait_until(lambda: page() == ONLINE_PAGE and not word("g_mfl_online_seat"), 20)
            report["host_closed_room_from_menu"] = True
            room_action(hwnd, REOPEN_ACTION)
            wait_until(lambda: page() == ROOM_PAGE and word("g_mfl_online_seat") == 1, 25)
            report["host_reopened_from_same_menu"] = True
            room_action(hwnd, LEAVE_ACTION)
            wait_until(lambda: page() == ONLINE_PAGE and not word("g_mfl_online_seat"), 20)
            report["host_closed_reopened_room"] = True

        if owner:
            def preference():
                players = owner.command("status", "status")["players"]
                return players and players[0]["ready"] and players[0]["vehicle"] == 1

            wait_until(preference, 12)
            report["native_ready_and_vehicle"] = True
            if mode == "P":
                for slot in range(3, drivers + 1):
                    peer = stack.enter_context(Process(server, "join", {
                        "name": f"Test driver {slot}", "invite": invite, "password": room_password,
                    }))
                    if peer.read("joined")["slot"] != slot:
                        raise ValueError("Unexpected auxiliary slot")
                    peer.command("ready", "status")
                owner.command("begin", "armed")
                race_pid = wait_until(lambda: word("g_mfl_online_game"), 15)

                def race_title():
                    state = read_state(race_pid, exe)
                    return state["g_menu_current"]["value"] == 1 and state["g_menu_fade_alpha"]["value"] == 0

                try:
                    wait_until(race_title, 45)
                    report["native_launch_playable_game"] = race_pid != child.pid
                finally:
                    request_close(race_pid, exe)
                wait_until(lambda: not word("g_mfl_online_game"), 12)
                report["lobby_survives_game_exit"] = page() == ROOM_PAGE and word("g_mfl_online_seat") == 2

            if screenshot:
                from PIL import ImageGrab
                ImageGrab.grab(window=hwnd).convert("RGB").save(screenshot)

            if exercise_actions:
                def guest_online(expected_online):
                    players = owner.command("status", "status")["players"]
                    return any(row["slot"] == 2 and row["online"] == expected_online for row in players)

                room_action(hwnd, CONNECTION_ACTION)
                wait_until(lambda: guest_online(False), 6)
                report["guest_disconnected_from_menu"] = page() == ROOM_PAGE and word("g_mfl_online_seat") == 2
                room_action(hwnd, CONNECTION_ACTION)
                wait_until(lambda: guest_online(True), 8)
                report["guest_reconnected_to_same_slot"] = page() == ROOM_PAGE and word("g_mfl_online_seat") == 2
                room_action(hwnd, LEAVE_ACTION)
                wait_until(lambda: page() == ONLINE_PAGE and not word("g_mfl_online_seat"), 15)
                report["guest_left_room_from_menu"] = True

        cleanup()
        if owner:
            deadline = time.monotonic() + 8
            def active_guest():
                return any(p["slot"] == 2 for p in owner.command("status", "status")["players"])
            while time.monotonic() < deadline and active_guest():
                time.sleep(0.25)
            # Closing an anonymous pipe terminates the companion normally.
            report["left_on_exit"] = not active_guest()
        report["passed"] = all(v is True for k, v in report.items() if k not in ("passed", "authenticated_slot", "mode", "drivers"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--mode", choices=("join", "local", "password", "host"), default="local")
    parser.add_argument("--drivers", type=int, choices=(2, 3, 4), default=2)
    parser.add_argument("--exercise-actions", action="store_true")
    parser.add_argument("--screenshot", type=Path, help="capture a guest lobby on Windows (requires Pillow)")
    args = parser.parse_args()
    result = {"passed": False, "mode": args.mode, "drivers": args.drivers}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            check(args.game.resolve(strict=True), result,
                  {"join": "J", "local": "L", "password": "P", "host": "H"}[args.mode], args.drivers,
                  args.exercise_actions, args.screenshot)
        finally:
            json.dump(result, output, indent=2)
            print(result)
    raise SystemExit(0 if result["passed"] else 1)
