"""Exercise the native online controls with separate real game windows."""

import argparse
from contextlib import ExitStack
import ctypes
from ctypes import wintypes as win
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import time

from check_online_menu import LEAVE_ACTION, game_window, room_action
from check_room_launch import request_close
from check_room_ui import USER, wait_until
from probe_title import image_addresses, open_read_process

ONLINE, SETUP, ROOM, OPTIONS = range(0x100, 0x104)
MAIN, LOCAL_MULTIPLAYER, MULTIPLAYER_HUB, COLOURS = 1, 3, 0x105, 0x106
USER.GetClientRect.argtypes = (win.HWND, ctypes.POINTER(win.RECT))
KERNEL = ctypes.WinDLL("kernel32", use_last_error=True)
USER.GetForegroundWindow.restype = win.HWND
USER.SetForegroundWindow.argtypes = (win.HWND,)
USER.ClientToScreen.argtypes = (win.HWND, ctypes.POINTER(win.POINT))
USER.GetCursorPos.argtypes = (ctypes.POINTER(win.POINT),)
USER.GetCursorInfo.argtypes = (ctypes.c_void_p,)
USER.AttachThreadInput.argtypes = (win.DWORD, win.DWORD, win.BOOL)
USER.BringWindowToTop.argtypes = (win.HWND,)
USER.SetWindowPos.argtypes = (win.HWND, win.HWND, ctypes.c_int, ctypes.c_int,
                              ctypes.c_int, ctypes.c_int, win.UINT)
USER.WindowFromPoint.argtypes = (win.POINT,)
USER.WindowFromPoint.restype = win.HWND
KERNEL.GetCurrentThreadId.restype = win.DWORD


class CursorInfo(ctypes.Structure):
    _fields_ = [("size", win.DWORD), ("flags", win.DWORD),
                ("cursor", win.HANDLE), ("position", win.POINT)]


def ip_keys(ip):
    return [0xbe if character == "." else ord(character) for character in ip]


class Menu:
    def __init__(self, stack, exe, physical=False, flexible=False):
        self.exe = exe
        self.physical = physical
        self.flexible = flexible
        profile = exe.parent / "menu-test-profile"
        profile.mkdir(exist_ok=True)
        env = {key: val for key, val in os.environ.items() if not key.upper().startswith("MFL_")}
        env.update(LOCALAPPDATA=str(profile), MFL_NETPLAY_MENU_SMOKE="I")
        self.child = subprocess.Popen([str(exe)], cwd=exe.parent, env=env)
        stack.callback(self.close)
        self.hwnd = wait_until(lambda: game_window(self.child.pid), 35)
        self.read = stack.enter_context(open_read_process(self.child.pid, exe))
        self.addresses = image_addresses(exe, (
            "g_menu_current", "g_menu_records", "g_menu_fade_alpha", "g_frontend_state",
            "g_mfl_online_editing", "g_mfl_online_seat", "g_mfl_online_game",
            "g_race_phase", "player_count", "g_app_state", "g_message_state",
            "g_mfl_netplay_setup_stage", "g_mfl_netplay_status", "g_mfl_netplay_frame",
        ) + ((
            "g_mfl_online_wait_notices", "g_mfl_online_pause_notices",
            "g_mfl_render_samples",
        ) if flexible else ()))
        linker_map = exe.with_suffix(".map").read_text(encoding="ascii")
        for name in ("name", "room", "address", "room_status", "seats", "room_drivers",
                     "match_id", "suspended", "course_index", "powerups", "race_length",
                     "markers", "host_vehicle", "pointer_width", "edit_buffer",
                     "main_button", "hub_buttons", "model_group", "shared_options"):
            symbol = re.search(r"^\s+\w+:\w+\s+_" + name +
                               r"\s+([0-9A-Fa-f]{8})\s+online_menu\.obj\b", linker_map, re.M)
            if not symbol:
                raise ValueError(f"Missing test symbol {name}")
            self.addresses[name] = int(symbol[1], 16)
        self.wait_page(MAIN)

    def main_multiplayer(self):
        # Wait for the stock button animation to finish after returning to Main.
        time.sleep(0.8)
        def bounds():
            x, y, right, bottom = struct.unpack("<4f", self.read(self.addresses["main_button"], 16))
            return (x, y, right, bottom) if bottom - y >= 23 else None

        x, y, right, bottom = wait_until(bounds, 5)
        self.click((x + right) / 2, (y + bottom) / 2)
        self.wait_page(MULTIPLAYER_HUB)

    def focus(self):
        foreground = USER.GetForegroundWindow()
        if foreground != self.hwnd and not USER.SetForegroundWindow(self.hwnd):
            foreground_thread = USER.GetWindowThreadProcessId(foreground, None)
            own_thread = KERNEL.GetCurrentThreadId()
            attached = foreground_thread and USER.AttachThreadInput(own_thread, foreground_thread, True)
            if attached:
                try:
                    USER.BringWindowToTop(self.hwnd)
                    USER.SetForegroundWindow(self.hwnd)
                finally:
                    USER.AttachThreadInput(own_thread, foreground_thread, False)
        if USER.GetForegroundWindow() != self.hwnd:
            # Activate only the disposable game window. Its upper-left corner
            # is outside all menu controls, including in borderless mode.
            keep_topmost = bool(USER.GetWindowLongW(self.hwnd, -20) & 8)
            flags = 0x13  # SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE
            USER.SetWindowPos(self.hwnd, -1, 0, 0, 0, 0, flags)
            try:
                top_left = win.POINT(12, 12)
                USER.ClientToScreen(self.hwnd, ctypes.byref(top_left))
                if USER.WindowFromPoint(top_left) == self.hwnd:
                    USER.SetCursorPos(top_left.x, top_left.y)
                    USER.mouse_event(2, 0, 0, 0, 0)
                    USER.mouse_event(4, 0, 0, 0, 0)
                    wait_until(lambda: USER.GetForegroundWindow() == self.hwnd, 4)
            finally:
                if not keep_topmost:
                    USER.SetWindowPos(self.hwnd, -2, 0, 0, 0, 0, flags)
        wait_until(lambda: USER.GetForegroundWindow() == self.hwnd, 4)

    def cursor_visible(self):
        self.focus()
        info = CursorInfo()
        info.size = ctypes.sizeof(info)
        if not USER.GetCursorInfo(ctypes.byref(info)):
            raise ctypes.WinError(ctypes.get_last_error())
        return info.flags & 1

    def capture(self, path):
        from PIL import ImageGrab
        self.focus()
        rect = win.RECT()
        origin = win.POINT()
        USER.GetClientRect(self.hwnd, ctypes.byref(rect))
        USER.ClientToScreen(self.hwnd, ctypes.byref(origin))
        time.sleep(0.75)
        ImageGrab.grab(bbox=(origin.x, origin.y, origin.x + rect.right, origin.y + rect.bottom)).save(path)

    def close(self):
        if self.child.poll() is None:
            request_close(self.child.pid, self.exe)
            try:
                self.child.wait(timeout=15)
            except subprocess.TimeoutExpired:
                self.child.terminate()
                self.child.wait(timeout=5)

    def word(self, name):
        return struct.unpack("<i", self.read(self.addresses[name], 4))[0]

    def string(self, name, size):
        return self.read(self.addresses[name], size).split(b"\0", 1)[0].decode("ascii")

    def page(self):
        index = self.word("g_menu_current")
        if 0 < index < 14:
            record = self.read(self.addresses["g_menu_records"] + 64 * index, 64)
            return struct.unpack_from("<i", record, 4)[0], struct.unpack_from("<i", record, 60)[0]
        return -1, 0

    def wait_page(self, page):
        deadline = time.monotonic() + 18
        while time.monotonic() < deadline:
            if (self.page()[0] == page and not self.word("g_menu_fade_alpha")
                    and self.word("g_frontend_state") == 3):
                return
            time.sleep(0.01)
        raise TimeoutError(f"Expected page {page:#x}, reached {self.page()[0]:#x}")

    def wait_status(self, prefix):
        wait_until(lambda: self.string("room_status", 65).startswith(prefix), 12)

    def click(self, x, y):
        rect = win.RECT()
        if not USER.GetClientRect(self.hwnd, ctypes.byref(rect)):
            raise ctypes.WinError(ctypes.get_last_error())
        scale = struct.unpack("<f", self.read(self.addresses["pointer_width"], 4))[0]
        px = round((320 + (x - 320) * scale) * rect.right / 640)
        py = round(y * rect.bottom / 480)
        if self.physical:
            self.focus()
            position = win.POINT(px, py)
            if not USER.ClientToScreen(self.hwnd, ctypes.byref(position)):
                raise ctypes.WinError(ctypes.get_last_error())
            if USER.WindowFromPoint(position) != self.hwnd:
                raise RuntimeError("The test game is covered at the requested mouse position")
            if not USER.SetCursorPos(position.x, position.y):
                raise ctypes.WinError(ctypes.get_last_error())
            USER.mouse_event(2, 0, 0, 0, 0)
            time.sleep(0.045)
            USER.mouse_event(4, 0, 0, 0, 0)
            return
        for message, flags in ((0x201, 1), (0x202, 0)):
            if not USER.PostMessageW(self.hwnd, message, flags, px | (py << 16)):
                raise ctypes.WinError(ctypes.get_last_error())

    def row(self, row):
        page, _ = self.page()
        if page == MULTIPLAYER_HUB:
            time.sleep(0.8)
            x, y, right, bottom = struct.unpack("<4f", self.read(self.addresses["hub_buttons"] + 16 * row, 16))
            self.click((x + right) / 2, (y + bottom) / 2)
        elif page == ONLINE and self.flexible and self.page()[1] > 1:
            # Keep the invitation, local and host actions in their semantic test order.
            self.click(230, (346, 373, 319)[row])
        elif page == ROOM:
            self.click(493, 135 + 38 * row)
        elif page == OPTIONS:
            self.click(567, 138 + 43 * row)
        elif page == COLOURS:
            self.click(143 + 176 * (row % 3), 176 + 117 * (row // 3))
        else:
            self.click(230, 136 + 42 * row)

    def key(self, key):
        if self.physical:
            self.focus()
            USER.keybd_event(key, 0, 0, 0)
            time.sleep(0.045)
            USER.keybd_event(key, 0, 2, 0)
            return
        scan = USER.MapVirtualKeyW(key, 0) << 16
        for message, flags in ((0x100, 0), (0x101, 0xc0000000)):
            if not USER.PostMessageW(self.hwnd, message, key, flags | scan | 1):
                raise ctypes.WinError(ctypes.get_last_error())
        time.sleep(0.045)

    def edit(self, row, field, keys, save=13):
        self.row(row)
        wait_until(lambda: self.word("g_mfl_online_editing") == field, 6)
        for key in keys:
            self.key(key)
        if save is None:
            self.footer(save=True)
        else:
            self.key(save)
        wait_until(lambda: self.word("g_mfl_online_editing") == 0, 6)
        time.sleep(0.24)

    def footer(self, save=False):
        page, count = self.page()
        if page in (MULTIPLAYER_HUB, LOCAL_MULTIPLAYER):
            self.click(196, 429)
        elif page == ONLINE and self.flexible and count > 1:
            self.click(110, 408)
        else:
            self.click(510 if save else 110, 428 if page in (ROOM, OPTIONS, COLOURS) else 168 + 42 * count)

    def seat(self, slot):
        data = self.read(self.addresses["seats"] + (slot - 1) * 56, 56)
        present, online, ready, vehicle, name, colour = struct.unpack("<4i33s3xi", data)
        return present, online, ready, vehicle, name.split(b"\0", 1)[0], colour

    def options(self):
        return struct.unpack("<7i", self.read(self.addresses["shared_options"], 28))

    def race(self, row):
        self.row(row)
        pid = wait_until(lambda: self.word("g_mfl_online_game"), 16)
        stack = ExitStack()
        with stack:
            stack.callback(request_close, pid, self.exe)
            race_read = stack.enter_context(open_read_process(pid, self.exe))
            menu = self.addresses["g_menu_current"]
            fade = self.addresses["g_menu_fade_alpha"]
            wait_until(lambda: race_read(menu, 4) == b"\x01\0\0\0"
                       and race_read(fade, 4) == bytes(4), 35)
        wait_until(lambda: not self.word("g_mfl_online_game"), 15)


def check(host_exe, guest_exe, drivers, report, physical=False, screenshots=None, flexible=False):
    def verify(name, condition):
        report[name] = bool(condition)
        if not condition:
            raise AssertionError(name)

    with ExitStack() as stack:
        host = Menu(stack, host_exe, physical, flexible)
        guest = Menu(stack, guest_exe, physical, flexible)
        def capture(game, name):
            if screenshots:
                game.capture(screenshots / (name + ".png"))

        if physical:
            wait_until(host.cursor_visible, 4)
            verify("visible_cursor_in_main_menu", True)
        capture(host, "main")
        for game in (host, guest):
            game.main_multiplayer()
            verify("multiplayer_has_two_choices", game.page() == (MULTIPLAYER_HUB, 2))
            if game is host:
                capture(game, "multiplayer")
            game.row(1)
            game.wait_page(LOCAL_MULTIPLAYER)
            verify("local_opens_original_menu", not game.word("g_mfl_online_seat"))
            if game is host:
                capture(game, "local")
            if physical:
                game.key(27)
            else:
                room_action(game.hwnd, LEAVE_ACTION + 2)
            game.wait_page(MULTIPLAYER_HUB)
            game.footer()
            game.wait_page(MAIN)
            game.main_multiplayer()
            game.row(0)
            game.wait_page(ONLINE)
        verify("no_current_room_before_joining", host.page()[1] == guest.page()[1] == 3)
        capture(host, "online")
        guest.footer()
        guest.wait_page(MULTIPLAYER_HUB)
        guest.row(0)
        guest.wait_page(ONLINE)
        verify("back_from_online", guest.page() == (ONLINE, 3))
        host.row(2)
        host.wait_page(SETUP)
        capture(host, "host-setup")
        host.edit(0, 1, b"ALPHA", save=None)
        host.edit(0, 1, b"CANCEL", save=27)
        verify("typed_saved_and_cancelled_driver_name", host.string("name", 33).lower() == "alpha")
        host.edit(1, 2, b"TRACKROOM")
        verify("room_name_enter", host.string("room", 33).lower() == "trackroom")
        host.edit(2, 3, b"RACEPASS")
        verify("host_form_has_no_network_fields", host.page()[1] == 4)
        host.row(host.page()[1] - 1)
        host.wait_page(ROOM)
        wait_until(lambda: host.seat(1)[4].lower() == b"alpha", 10)
        verify("host_authenticated", host.word("g_mfl_online_seat") == 1)
        verify("driver_capacity", host.word("room_drivers") == (4 if flexible else drivers))

        host.footer()
        host.wait_page(ONLINE)
        verify("current_room_only_when_joined", host.page()[1] == 1)
        host.row(0)
        host.wait_page(ROOM)
        host.row(0)
        host.wait_status("At least two drivers" if flexible else "Waiting for drivers")
        verify("blocked_start_without_ready_players", not host.word("match_id"))
        host.row(1)
        host.wait_page(OPTIONS)
        capture(host, "race-options-track-set")
        host.click(347, 138)
        wait_until(lambda: host.word("course_index") == 40, 6)
        host.row(0)
        wait_until(lambda: host.word("course_index") == 0, 6)
        verify("track_arrows_skip_unavailable_variants", True)
        for row, name in enumerate(("course_index", "powerups", "race_length", "markers", "host_vehicle", "model_group")):
            original = host.word(name)
            host.row(row)
            wait_until(lambda: host.word(name) != original, 6)
            verify("option_" + name, True)
        capture(host, "race-options")
        host.footer()
        host.wait_page(ROOM)
        changed_vehicle = host.word("host_vehicle")
        wait_until(lambda: host.seat(1)[3] == changed_vehicle, 8)
        verify("open_slots_have_no_driver", all(not host.seat(i)[0] for i in range(2, host.word("room_drivers") + 1)))
        capture(host, "open-slots")
        host.click(85, 281)
        host.wait_page(COLOURS)
        host.row(4)
        wait_until(lambda: host.seat(1)[5] == 4, 8)
        capture(host, "host-colours")
        host.footer()
        host.wait_page(ROOM)

        guest.row(0)
        guest.wait_page(SETUP)
        guest.row(3)
        guest.wait_status("Enter the host's IPv4 address")
        verify("empty_ip_stays_in_form", guest.page()[0] == SETUP and not guest.word("g_mfl_online_seat"))
        guest.edit(0, 1, b"BETA")
        guest.edit(1, 4, ip_keys("127.0.0.2"))
        guest.row(3)
        guest.wait_status("No room found at this IP address")
        verify("unknown_ip_stays_in_form", guest.page()[0] == SETUP and not guest.word("g_mfl_online_seat"))
        guest.edit(1, 4, ip_keys("127.0.0.1"))
        verify("host_ipv4_saved", guest.string("address", 16) == "127.0.0.1")
        capture(guest, "join-setup")
        guest.edit(2, 3, b"BAD")
        guest.row(3)
        guest.wait_status("Room password rejected")
        verify("wrong_password_stays_in_form", guest.page()[0] == SETUP and not guest.word("g_mfl_online_seat"))
        guest.edit(2, 3, b"RACEPASS")
        guest.row(3)
        guest.wait_page(ROOM)
        verify("ip_and_correct_password", guest.word("g_mfl_online_seat") == 2)

        wait_until(lambda: host.seat(2)[4].lower() == b"beta", 10)
        capture(host, "host-room")
        capture(guest, "guest-room")
        verify("remote_player_name", True)
        options = tuple(host.word(name) for name in
                        ("course_index", "powerups", "race_length", "markers", "host_vehicle", "model_group"))
        wait_until(lambda: guest.options() == (*options, 1), 8)
        guest.row(6)
        guest.wait_page(OPTIONS)
        guest.row(0)
        verify("guest_views_host_options_without_editing", guest.options() == (*options, 1))
        capture(guest, "guest-race-options")
        guest.footer()
        guest.wait_page(ROOM)
        guest.row(5)
        guest.wait_page(COLOURS)
        wait_until(lambda: guest.seat(1)[5] == 4, 8)
        guest.row(4)
        guest.wait_status("That colour is already taken")
        verify("occupied_colour_cannot_be_selected", guest.seat(2)[5] != 4)
        guest.row(5)
        wait_until(lambda: guest.seat(2)[5] == host.seat(2)[5] == 5, 8)
        capture(guest, "guest-colours")
        verify("host_and_guest_select_native_colours", host.seat(1)[5] == 4)
        guest.footer()
        guest.wait_page(ROOM)
        guest.row(0)
        guest.wait_status("Wait for the host")
        guest.row(2)
        wait_until(lambda: host.seat(2)[3] == 1, 10)
        verify("vehicle", True)
        guest.row(1)
        wait_until(lambda: host.seat(2)[2] == 1, 8)
        guest.row(1)
        wait_until(lambda: host.seat(2)[2] == 0, 8)
        verify("ready_and_wait", True)
        guest.row(3)
        wait_until(lambda: guest.word("suspended") and not host.seat(2)[1], 8)
        guest.row(3)
        wait_until(lambda: not guest.word("suspended") and host.seat(2)[1], 8)
        verify("disconnect_and_reconnect_same_seat", guest.word("g_mfl_online_seat") == 2)
        verify("reconnect_preserves_colour", host.seat(2)[5] == 5)
        if not flexible:
            guest.row(1)
            wait_until(lambda: host.seat(2)[2] == 1, 8)

        if flexible:
            host.row(0)
            host.wait_status("Waiting for drivers")
            verify("blocked_start_while_connected_guest_waits", not host.word("match_id"))
            guest.row(1)
            wait_until(lambda: host.seat(2)[2] == 1, 8)
            host.row(0)
            wait_until(lambda: host.word("g_mfl_online_game"), 12)
            host.key(27)
            host.wait_page(ROOM)
            guest.wait_page(ROOM)
            wait_until(lambda: not host.word("match_id") and not guest.word("match_id"), 10)
            wait_until(lambda: host.seat(2)[2] == 0, 10)
            verify("cancel_start_returns_both_to_same_room", True)
            guest.row(1)
            wait_until(lambda: host.seat(2)[2] == 1, 8)
            host.row(0)
            for lobby in (host, guest):
                pid = wait_until(lambda: lobby.word("g_mfl_online_game"), 20)
                verify("race_starts_in_existing_process_" + str(lobby.word("g_mfl_online_seat")),
                       pid == lobby.child.pid and game_window(pid) == lobby.hwnd)

            def game_state(lobby):
                wanted = ("g_race_phase", "player_count", "g_app_state", "g_message_state",
                          "g_mfl_netplay_setup_stage", "g_mfl_netplay_status", "g_menu_current",
                          "g_frontend_state")
                state = {name: lobby.word(name) for name in wanted}
                if 0 < state["g_menu_current"] < 14:
                    state["page"] = lobby.page()[0]
                return state

            def direct_race():
                return all(state["g_race_phase"] == 6 and state["player_count"] == drivers
                           and state["g_mfl_netplay_setup_stage"] == 3
                           for state in (game_state(host), game_state(guest)))

            try:
                wait_until(direct_race, 35)
            except TimeoutError:
                raise ValueError([game_state(host), game_state(guest)]) from None
            verify("host_and_guest_finish_countdown", True)
            ticks = [set(), set()]
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline:
                for lane, lobby in enumerate((host, guest)):
                    if lobby.word("g_race_phase") == 6:
                        ticks[lane].add(lobby.word("g_mfl_netplay_frame"))
                time.sleep(0.015)
            verify("both_existing_windows_receive_racing_snapshots",
                   len(ticks[0] & ticks[1]) >= 15)
            verify("both_windows_draw_the_wait_notice",
                   all(lobby.word("g_mfl_online_wait_notices") > 0 for lobby in (host, guest)))
            room_action(host.hwnd, 8)
            wait_until(lambda: host.word("g_app_state") == 5, 8)
            wait_until(lambda: guest.word("g_mfl_online_pause_notices") > 0, 8)
            verify("guest_draws_host_pause_notice", True)
            room_action(host.hwnd, 9)
            try:
                wait_until(lambda: host.word("g_message_state") == 2, 8)
            except TimeoutError:
                raise ValueError([game_state(host), game_state(guest)]) from None
            room_action(host.hwnd, 10)
            host.wait_page(ROOM)
            guest.wait_page(ROOM)
            wait_until(lambda: not host.word("match_id") and not guest.word("match_id"), 10)
            verify("cancel_during_race_returns_both_to_room", True)
            verify("guest_sees_that_host_ended_the_race", "The host ended the race." in guest.string("room_status", 96))
            renders = guest.word("g_mfl_render_samples")
            guest.row(1)
            wait_until(lambda: host.seat(2)[2] == 1, 8)
            host.row(0)
            wait_until(direct_race, 35)
            wait_until(lambda: guest.word("g_mfl_render_samples") >= renders + 20, 10)
            verify("guest_camera_keeps_rendering_after_starting_another_race", True)
            host.child.terminate()
            guest.wait_page(MAIN)
            verify("losing_the_host_returns_guest_to_main_menu", not guest.word("g_mfl_online_seat"))
            return
        else:
            wait_until(lambda: all(host.seat(slot)[2] for slot in range(2, drivers + 1)), 10)
            host.race(0)
            wait_until(lambda: guest.word("match_id"), 10)
            guest.race(0)
            verify("host_and_guest_launch_real_game", True)
        host.row(2)
        wait_until(lambda: not host.word("match_id") and not guest.word("match_id"), 10)
        verify("return_to_lobby_resets_match", True)
        guest.row(4)
        guest.wait_page(ONLINE)
        verify("guest_leave_releases_seat", guest.page()[1] == 3 and not guest.word("g_mfl_online_seat"))
        host.row(3)
        host.wait_page(ONLINE)
        verify("host_close_clears_current_room", host.page()[1] == 3 and not host.word("g_mfl_online_seat"))
        host.row(2)
        host.wait_page(SETUP)
        host.row(host.page()[1] - 1)
        host.wait_page(ROOM)
        host.row(3)
        host.wait_page(ONLINE)
        verify("room_reopens_in_same_window", not host.word("g_mfl_online_seat"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--drivers", type=int, required=True, choices=(2,))
    parser.add_argument("--flexible", action="store_true", help="use the unified room and start both games from the host")
    parser.add_argument("--physical", action="store_true", help="use the unlocked Windows desktop")
    parser.add_argument("--screenshots", type=Path, help="save screenshots without passwords")
    args = parser.parse_args()
    checks = {}
    if args.physical or args.screenshots:
        USER.SetProcessDPIAware()
    if args.screenshots:
        args.screenshots.mkdir(exist_ok=False)
    previous_window = USER.GetForegroundWindow()
    previous_cursor = win.POINT()
    USER.GetCursorPos(ctypes.byref(previous_cursor))
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            check(args.host.resolve(strict=True), args.guest.resolve(strict=True), args.drivers,
                  checks, args.physical, args.screenshots, args.flexible)
        finally:
            if args.physical or args.screenshots:
                if previous_window:
                    USER.SetForegroundWindow(previous_window)
                USER.SetCursorPos(previous_cursor.x, previous_cursor.y)
            json.dump(checks, output, indent=2)
            print(checks)
