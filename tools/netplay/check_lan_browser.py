"""Exercise LAN discovery through the native menus in two disposable games."""

import argparse
from contextlib import ExitStack
import json
from ipaddress import IPv4Address
import time
from pathlib import Path

from check_online_controls import Menu, ONLINE, ROOM, SETUP, USER, wait_until


WM_CHAR = 0x0102


def verify(checks, name, condition):
    checks[name] = bool(condition)
    if not condition:
        raise AssertionError(name)


def open_online(game):
    game.main_multiplayer()
    game.row(0)
    game.wait_page(ONLINE)


def host_room(host, checks, title, password):
    if host.page()[0] != ONLINE:
        open_online(host)
    host.row(2)
    host.wait_page(SETUP)
    host.edit(1, 2, title)
    if password:
        host.edit(2, 3, password)
    else:
        host.edit(2, 3, [8])
    verify(checks, "host_form_has_no_network_fields", host.page()[1] == 4)
    host.row(host.page()[1] - 1)
    host.wait_page(ROOM)


def join_ipv4(guest, target):
    guest.row(0)
    guest.wait_page(SETUP)
    text = str(target)
    guest.row(1)
    wait_until(lambda: guest.word("g_mfl_online_editing") == 4, 6)
    for character in text:
        if not USER.PostMessageW(guest.hwnd, WM_CHAR, ord(character), 1):
            raise RuntimeError("Could not send IPv4 text to the game window")
    wait_until(lambda: guest.string("edit_buffer", 16) == text, 6)
    guest.footer(save=True)
    wait_until(lambda: not guest.word("g_mfl_online_editing") and guest.string("address", 16) == text, 6)
    # The native menu suppresses actions immediately after a text edit.
    time.sleep(0.24)
    guest.row(3)
    try:
        guest.wait_page(ROOM)
    except TimeoutError as error:
        raise TimeoutError(f"Manual IPv4 join did not enter the room: {guest.string('room_status', 65)}") from error


def run(args, checks):
    with ExitStack() as stack:
        host = Menu(stack, args.host.resolve(), flexible=True)
        guest = Menu(stack, args.guest.resolve(), flexible=True)
        open_online(host)
        open_online(guest)
        wait_until(lambda: guest.page() == (ONLINE, 3), 6)
        verify(checks, "empty_list_has_manual_actions", guest.page() == (ONLINE, 3))

        host_room(host, checks, b"FIRST ROOM", b"")
        wait_until(lambda: guest.page() == (ONLINE, 4), 6)
        verify(checks, "room_appears_automatically", guest.page() == (ONLINE, 4))
        host.row(3)
        host.wait_page(ONLINE)
        wait_until(lambda: guest.page() == (ONLINE, 3), 6)
        verify(checks, "closed_room_expires_without_leaving_list", guest.page() == (ONLINE, 3))

        host_room(host, checks, b"HAMACHI ROOM", b"PRIVATE")
        wait_until(lambda: guest.page() == (ONLINE, 4), 6)
        if args.image:
            guest.capture(args.image)
        guest.click(230, 159)
        guest.wait_page(SETUP)
        guest.wait_status("Enter the room password")
        verify(checks, "listed_password_room_has_no_ipv4_field", guest.page() == (SETUP, 3))
        guest.edit(1, 3, b"WRONG")
        guest.row(2)
        guest.wait_status("Room password rejected")
        verify(checks, "discovered_room_checks_password", guest.page()[0] == SETUP)
        guest.edit(1, 3, b"PRIVATE")
        guest.row(2)
        guest.wait_page(ROOM)
        verify(checks, "joins_discovered_room_with_password", guest.word("g_mfl_online_seat") == 2)
        host.row(3)
        host.wait_page(ONLINE)
        guest.wait_page(ONLINE)
        wait_until(lambda: guest.page() == (ONLINE, 3), 6)
        verify(checks, "closed_room_disappears", guest.page() == (ONLINE, 3))

        host_room(host, checks, b"OPEN RACE", b"")
        if args.race_via is not None:
            join_ipv4(guest, args.race_via)
            verify(checks, "joins_selected_ipv4_for_race", guest.word("g_mfl_online_seat") == 2)
        else:
            wait_until(lambda: guest.page() == (ONLINE, 4), 6)
            guest.click(230, 159)
            guest.wait_page(ROOM)
            verify(checks, "open_room_joins_on_click", guest.word("g_mfl_online_seat") == 2)

            for ordinal, target in enumerate(args.adapter_ip, 1):
                guest.row(4)
                guest.wait_page(ONLINE)
                join_ipv4(guest, target)
                verify(checks, f"manual_ip_{ordinal}_joins_same_room", guest.word("g_mfl_online_seat") == 2)

            guest.row(4)
            guest.wait_page(ONLINE)
            guest.row(1)
            guest.wait_page(SETUP)
            guest.row(2)
            guest.wait_page(ROOM)
            verify(checks, "join_local_host_without_an_ip", guest.word("g_mfl_online_seat") == 2)

            guest.row(4)
            guest.wait_page(ONLINE)
            wait_until(lambda: guest.page() == (ONLINE, 4), 6)
            guest.click(230, 159)
            guest.wait_page(ROOM)
        guest.row(1)
        wait_until(lambda: host.seat(2)[2] == 1, 8)
        host.row(0)
        wait_until(lambda: all(
            game.word("g_race_phase") == 6 and game.word("g_mfl_netplay_setup_stage") == 3
            for game in (host, guest)), 35)
        ticks = [set(), set()]
        deadline = time.monotonic() + 4
        while time.monotonic() < deadline:
            for samples, game in zip(ticks, (host, guest)):
                if game.word("g_race_phase") == 6:
                    samples.add(game.word("g_mfl_netplay_frame"))
            time.sleep(0.015)
        common = len(ticks[0] & ticks[1])
        checks["shared_racing_ticks"] = common
        race_check = ("discovered_players_start_a_native_race" if args.race_via is None
                      else "manual_ipv4_players_start_a_native_race")
        verify(checks, race_check, common >= 15)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--adapter-ip", action="append", default=[], type=IPv4Address)
    parser.add_argument("--race-via", type=IPv4Address,
                        help="join through this manual IPv4 address for the race")
    parser.add_argument("--image", type=Path)
    args = parser.parse_args()
    checks = {}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            run(args, checks)
        finally:
            json.dump(checks, output, indent=2)
            print(checks)


if __name__ == "__main__":
    main()
