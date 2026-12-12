"""Drive only the controls of a disposable Windows room manager process."""

import argparse
import ctypes
from ctypes import wintypes as win
import json
from pathlib import Path
import re
import socket
import subprocess
import time

from check_room_launch import request_close
from room_process import Process
from probe_title import image_addresses, read_state

USER = ctypes.WinDLL("user32", use_last_error=True)
CALLBACK = ctypes.WINFUNCTYPE(win.BOOL, win.HWND, win.LPARAM)
USER.GetWindowThreadProcessId.argtypes = (win.HWND, ctypes.POINTER(win.DWORD))
USER.SendMessageW.argtypes = (win.HWND, win.UINT, win.WPARAM, win.LPARAM)
USER.SendMessageW.restype = win.LPARAM
USER.PostMessageW.argtypes = (win.HWND, win.UINT, win.WPARAM, win.LPARAM)
USER.EnumWindows.argtypes = (CALLBACK, win.LPARAM)
USER.EnumChildWindows.argtypes = (win.HWND, CALLBACK, win.LPARAM)
USER.GetWindowLongW.argtypes = (win.HWND, ctypes.c_int)
USER.GetWindowRect.argtypes = (win.HWND, ctypes.POINTER(win.RECT))
USER.GetClassNameW.argtypes = (win.HWND, win.LPWSTR, ctypes.c_int)


def owned_window(pid, title):
    found = []

    @CALLBACK
    def each(hwnd, _):
        owner = win.DWORD()
        USER.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and text(hwnd) == title:
            found.append(hwnd)
        return True

    USER.EnumWindows(each, 0)
    return found[0] if found else None


def text(hwnd):
    size = USER.SendMessageW(hwnd, 0x000E, 0, 0)
    if not 0 < size <= 32768:
        return ""
    buffer = ctypes.create_unicode_buffer(size + 1)
    USER.SendMessageW(hwnd, 0x000D, size + 1, ctypes.addressof(buffer))
    return buffer.value


def controls(window):
    items = {}

    @CALLBACK
    def each(hwnd, _):
        value = text(hwnd)
        if value:
            items[value] = hwnd
        return True

    USER.EnumChildWindows(window, each, 0)
    return items


def wait_until(check, seconds):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        value = check()
        if value:
            return value
        time.sleep(0.15)
    raise TimeoutError(check.__name__)


def click(window, caption):
    button = controls(window).get(caption)
    if not button or not USER.PostMessageW(button, 0x00F5, 0, 0):
        raise ValueError(f"Button {caption} not found")


def assert_port_released():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 35783))


def check(ui, game, report):
    assert_port_released()
    child = subprocess.Popen([str(ui), str(game)], cwd=ui.parent)
    game_pid = None
    window = None
    try:
        window = wait_until(lambda: owned_window(child.pid, "Mashed Server"), 15)
        click(window, "Start server")
        wait_until(lambda: "Listening on 127.0.0.1:35783" in controls(window), 15)
        wait_until(lambda: "1 / 2 seats occupied" in controls(window), 10)
        report["host_listening"] = True
        click(window, "Launch game")

        def game_started():
            for value in controls(window):
                pid = re.search(r"Game started \((\d+)\)", value)
                if pid:
                    return int(pid[1])
            return None

        game_pid = wait_until(game_started, 15)
        locations = image_addresses(game)

        def title():
            state = read_state(game_pid, game, locations)
            return state["g_menu_current"]["value"] == 1 and state["g_menu_fade_alpha"]["value"] == 0

        wait_until(title, 45)
        report["game_title"] = True
        request_close(game_pid, game)
        game_pid = None
        click(window, "Stop server")
        wait_until(lambda: "Server stopped" in controls(window), 20)
        assert_port_released()
        report["port_released"] = True
        click(window, "Start server")
        wait_until(lambda: "Listening on 127.0.0.1:35783" in controls(window), 15)
        USER.PostMessageW(window, 0x0010, 0, 0)
        if child.wait(timeout=25) != 0:
            raise ValueError("Window close failed")
        assert_port_released()
        report["window_close_released_port"] = True
        report["passed"] = True
    finally:
        if game_pid is not None:
            request_close(game_pid, game)
        if child.poll() is None and window:
            USER.PostMessageW(window, 0x0010, 0, 0)
            child.wait(timeout=30)


def fill_invite(window, code):
    edits = []

    @CALLBACK
    def each(hwnd, _):
        class_name = ctypes.create_unicode_buffer(128)
        USER.GetClassNameW(hwnd, class_name, len(class_name))
        if ".EDIT." in class_name.value and USER.GetWindowLongW(hwnd, -16) & 0x20:
            bounds = win.RECT()
            USER.GetWindowRect(hwnd, ctypes.byref(bounds))
            edits.append((bounds.top, hwnd))
        return True

    USER.EnumChildWindows(window, each, 0)
    if len(edits) != 2:
        raise ValueError("Expected the protected invitation and password fields")
    buffer = ctypes.create_unicode_buffer(code)
    if not USER.SendMessageW(min(edits)[1], 0x000C, 0, ctypes.addressof(buffer)):
        raise ValueError("Invitation field did not accept the entry")


def check_guest(ui, game, report):
    with Process(ui.parent / "MashedServer.exe", "host", {"name": "Test owner"}, "--bind", "127.0.0.1:0") as room:
        room.read("listening")
        code = room.command("invite", "invite")["code"]
        child = subprocess.Popen([str(ui), "--join-local", str(game)], cwd=ui.parent)
        window = None
        try:
            window = wait_until(lambda: owned_window(child.pid, "Mashed Online"), 15)
            fill_invite(window, code)
            click(window, "Join room")
            wait_until(lambda: "Connected as player 2" in controls(window), 15)
            report["guest_joined"] = room.command("status", "status")["players"][0]["slot"] == 2
            click(window, "Ready")
            wait_until(lambda: room.command("status", "status")["players"][0]["ready"], 8)
            report["guest_ready"] = True
            click(window, "Disconnect")
            wait_until(lambda: "Disconnected. Reconnect to keep your seat." in controls(window), 8)
            click(window, "Reconnect")
            wait_until(lambda: "Connected as player 2" in controls(window), 8)
            report["guest_resumed"] = room.command("status", "status")["players"][0]["online"]
            click(window, "Leave room")
            wait_until(lambda: "Disconnected" in controls(window), 8)
            wait_until(lambda: not room.command("status", "status")["players"], 8)
            report["guest_left"] = True
        finally:
            if window and child.poll() is None:
                USER.PostMessageW(window, 0x0010, 0, 0)
            child.wait(timeout=25)
    report["passed"] = all(value for key, value in report.items() if key != "passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ui", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--guest", action="store_true")
    args = parser.parse_args()
    result = {"passed": False}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            test = check_guest if args.guest else check
            test(args.ui.resolve(strict=True), args.game.resolve(strict=True), result)
        finally:
            json.dump(result, output, indent=2)
            print(result)
