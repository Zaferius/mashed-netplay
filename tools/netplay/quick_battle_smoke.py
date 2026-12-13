"""Run the developer Quick Battle smoke build with the normal game data."""

import argparse
import ctypes
import json
import os
from ctypes import wintypes as win
from functools import lru_cache
from pathlib import Path
import subprocess
import time

from probe_title import SYMBOLS, image_addresses, read_state

SMOKE_SYMBOLS = SYMBOLS + ("g_message_state", "g_career_row", "g_race_clock_a",
                           "g_mfl_smoke_stage", "g_mfl_smoke_actions")
WINDOW_SYMBOLS = ("g_pump_windows_771a1c", "g_app_7e7704")
WM_NULL = 0
WM_ACTIVATE = 6


@lru_cache(maxsize=1)
def window_api():
    user = ctypes.WinDLL("user32", use_last_error=True)
    user.GetWindowThreadProcessId.argtypes = (win.HWND, ctypes.POINTER(win.DWORD))
    user.GetWindowThreadProcessId.restype = win.DWORD
    user.PostMessageW.argtypes = (win.HWND, win.UINT, win.WPARAM, win.LPARAM)
    user.PostMessageW.restype = win.BOOL
    return user


def post_to_child(pid, hwnd, message):
    user = window_api()
    owner = win.DWORD()
    if not hwnd or not user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner)) or owner.value != pid:
        raise RuntimeError("The smoke process does not own the game window")
    if not user.PostMessageW(hwnd, message, 0, 0):
        raise ctypes.WinError(ctypes.get_last_error())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--timeout", type=int, default=90)
    parser.add_argument("--local-multiplayer", action="store_true",
                        help="play a two-driver local Standard Play race from Multiplayer")
    parser.add_argument("--wake-inactive", action="store_true",
                        help="Post WM_NULL while the windowed offline race waits in the background")
    parser.add_argument("--check-background", action="store_true",
                        help="Simulate window deactivation in the smoke child and require inactive progress")
    args = parser.parse_args()
    wake_inactive = args.wake_inactive or args.check_background
    exe = args.exe.resolve(strict=True)
    addresses = image_addresses(exe, SMOKE_SYMBOLS + WINDOW_SYMBOLS)
    if any(name not in addresses for name in SMOKE_SYMBOLS):
        parser.error("The instrumented smoke build and its corresponding map are required.")
    environment = dict(os.environ, MFL_QUICK_BATTLE_SMOKE="1",
                       LOCALAPPDATA=str(exe.parent / "smoke-profile"))
    for key in ("MFL_NETPLAY_ROLE", "MFL_MULTIPLAYER_SMOKE", "MFL_RACE_TRACE", "MFL_PLAYER2_UDP_PORT"):
        environment.pop(key, None)
    if args.local_multiplayer:
        environment["MFL_MULTIPLAYER_SMOKE"] = "1"
    Path(environment["LOCALAPPDATA"]).mkdir(exist_ok=True)
    report = {"executable": str(exe), "passed": False, "observations": [],
              "local_multiplayer": args.local_multiplayer,
              "wake_inactive": wake_inactive, "wake_count": 0,
              "check_background": args.check_background, "deactivated_at": None,
              "inactive_clock_gain": 0}
    began = time.monotonic()

    with subprocess.Popen([str(exe)], cwd=exe.parent, env=environment) as process:
        try:
            last = None
            saw_course_menu = False
            saw_setup = False
            first_race_clock = None
            previous_inactive_clock = None
            raced = False
            while process.poll() is None and time.monotonic() - began < args.timeout:
                state = read_state(process.pid, exe, addresses)
                state = {name: data["value"] for name, data in state.items()}
                hwnd = state.pop("g_app_7e7704")
                inactive = state["g_app_state"] == 3 and state["g_pump_windows_771a1c"] == 2
                if state != last:
                    report["observations"].append({"seconds": round(time.monotonic() - began, 2),
                                                   **state})
                    last = state
                saw_course_menu |= state["g_menu_current"] >= 6 and state["g_race_phase"] < 5
                saw_setup |= saw_course_menu and state["g_race_phase"] in (1, 2, 3, 4, 5)
                if saw_setup and state["g_mfl_smoke_stage"] == 2 and state["g_race_phase"] == 6:
                    clock = state["g_race_clock_a"]
                    if first_race_clock is None:
                        first_race_clock = clock
                    raced |= clock > first_race_clock
                    if args.check_background and raced and report["deactivated_at"] is None:
                        post_to_child(process.pid, hwnd, WM_ACTIVATE)  # WA_INACTIVE
                        report["deactivated_at"] = clock
                    if inactive and previous_inactive_clock is not None:
                        report["inactive_clock_gain"] += max(0, clock - previous_inactive_clock)
                    previous_inactive_clock = clock if inactive else None
                if raced and state["g_mfl_smoke_stage"] == 3 and state["g_race_phase"] == 7:
                    report["passed"] = not args.check_background or (
                        report["deactivated_at"] is not None and report["wake_count"] > 0
                        and report["inactive_clock_gain"] >= 3000)
                    break
                if wake_inactive and inactive:
                    post_to_child(process.pid, hwnd, WM_NULL)
                    report["wake_count"] += 1
                    time.sleep(0.03)
                else:
                    time.sleep(0.15)
            report["exit_code_before_cleanup"] = process.poll()
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=5)
            args.evidence.parent.mkdir(parents=True, exist_ok=True)
            args.evidence.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"passed": report["passed"], "last": last}, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
