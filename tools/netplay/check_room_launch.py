"""Check both lab launchers without enabling the automated input driver."""

import argparse
from contextlib import ExitStack
import ctypes
from ctypes import wintypes as win
import json
from pathlib import Path
import time

from probe_title import image_addresses, open_read_process, read_state
from room_process import Process

HERE = Path(__file__).resolve().parent
LAB = HERE.parents[2]


def request_close(pid, exe):
    user = ctypes.WinDLL("user32", use_last_error=True)
    user.GetWindowThreadProcessId.argtypes = (win.HWND, ctypes.POINTER(win.DWORD))
    user.PostMessageW.argtypes = (win.HWND, win.UINT, win.WPARAM, win.LPARAM)
    user.IsWindowVisible.argtypes = (win.HWND,)

    @ctypes.WINFUNCTYPE(win.BOOL, win.HWND, win.LPARAM)
    def close_window(hwnd, _):
        owner = win.DWORD()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd):
            user.PostMessageW(hwnd, 0x10, 0, 0)
        return True

    with open_read_process(pid, exe):
        user.EnumWindows(close_window, 0)


def check(report):
    games = []
    with ExitStack() as stack:
        host = stack.enter_context(Process(HERE / "room-host.cmd", None, {"name": "Owner"},
                                           "--bind", "127.0.0.1:0"))
        owner = host.read("listening")
        code = host.command("invite", "invite")["code"]
        guest = stack.enter_context(Process(HERE / "room-join.cmd", None, {"name": "Guest", "invite": code}))
        player = guest.read("joined")
        if [owner["slot"], player["slot"], owner["capacity"]] != [1, 2, 2]:
            raise ValueError("Incorrect room settings")
        try:
            for peer, role in [(host, "host"), (guest, "client")]:
                exe = (LAB / f"netplay-{role}-game" / "MFLng.netplay.exe").resolve(strict=True)
                addresses = image_addresses(exe)
                pid = peer.command("play", "game_started")["pid"]
                games.append((peer, pid, exe, addresses))
            if games[0][1] == games[1][1]:
                raise ValueError("Expected two separate games")
            deadline = time.monotonic() + 55
            while time.monotonic() < deadline:
                states = [read_state(pid, exe, addrs) for _, pid, exe, addrs in games]
                if all(s["g_menu_current"]["value"] == 1 and s["g_menu_fade_alpha"]["value"] == 0
                       for s in states):
                    report.update(titles=states, pids=[g[1] for g in games])
                    break
                time.sleep(0.25)
            else:
                raise TimeoutError("Both games must reach the visible title")
        finally:
            for _, pid, exe, _ in games:
                request_close(pid, exe)
        report["exits"] = [peer.read("game_exited", 10)["success"] for peer, *_ in games]
        if not all(report["exits"]):
            raise ValueError("Game did not exit normally")
        guest.command("leave", "left")
        host.command("stop", "stopped")
        report["passed"] = True


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    result = {"passed": False}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            check(result)
        finally:
            json.dump(result, output, indent=2)
            print(result)
