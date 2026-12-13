"""Run consecutive configured races through one room and one pair of connections."""

import argparse
from contextlib import ExitStack
import json
from pathlib import Path
import time

import check_race_link as races
from room_process import RoomPair


def check(args, report):
    options = (
        (0, 0, 0, 1, 1, 2),
        (8, 1, 0, 0, 1, 1),
    )
    with ExitStack() as stack:
        identity = {}
        room = RoomPair(stack, args.server, races.allocate_ports(), identity, managed=True)
        checks = report["checks"]
        checks["begin_requires_setup"] = room.host.command("begin", "lobby_error")["reason"] == "configure_first"
        checks["bounded_settings"] = (
            room.host.command("configure 45 1 0 1 0", "lobby_error")["reason"] == "invalid_race_options"
        )
        checks["guest_waits_for_begin"] = (
            room.client.command("play", "lobby_error")["reason"] == "new_match_required"
        )
        colours = [0, 1]
        if args.lobby_previews:
            colours = [4, 5]
            room.host.command(f"colour {colours[0]}", "status")
            room.client.command(f"colour {colours[1]}", "status")
        for i, settings in enumerate(options, 1):
            setup, pickups, length, markers, owner, guest = settings
            model_group = 2 if args.lobby_previews else setup % 15
            configure = f"configure {setup} {pickups} {length} {markers} {owner}"
            if args.lobby_previews:
                configure += f" {model_group}"
            room.host.command(configure, "configured")
            checks[f"require_ready_{i}"] = (
                room.host.command("begin", "lobby_error")["reason"] == "driver_not_ready"
            )
            room.client.command(f"vehicle {guest}", "status")
            if i == 1:
                room.client.command("ready", "status")
                room.host.command(configure, "configured")
                before = room.client.command("players", "status")
                checks["reconfiguration_clears_ready"] = before["players"][0]["ready"] is False
                checks["stale_ready_cannot_arm"] = (
                    room.host.command("begin", "lobby_error")["reason"] == "driver_not_ready"
                )
                time.sleep(0.6)
            room.client.command("ready", "status")
            room.plan = room.host.command("begin", "armed")
            checks[f"match_{i}_id"] = room.plan["match"]["id"] == i
            checks[f"match_{i}_locked"] = (
                room.host.command("configure 0 1 0 0 1", "lobby_error")["reason"] == "match_armed"
            )
            target = args.evidence / f"race-{i}.json"
            driver = ["--hazard-course", "rouabout", "--require-hazard-contact", "--drop-hazards"] if i == 2 else []
            code = races.main([str(args.host), str(args.client), str(target), "--timeout", "140",
                               "--check-motion", "--client-first", *driver], room)
            race = json.loads(target.read_text(encoding="utf-8"))
            choices = race.get("choices", {})
            estimated = choices.get("host", {}).get("selected", {})
            checks[f"match_{i}_runtime"] = code == 0 and race["passed"]
            checks[f"match_{i}_settings"] = (
                estimated == choices.get("client", {}).get("selected") and
                all(estimated.get(key) == value for key, value in {
                    "index": setup, "powerups": pickups, "length": length, "markers": markers,
                    "vehicles": [owner, guest], "colours": colours, "model_group": model_group,
                }.items())
            )
            report["races"].append({
                "file": target.name, "course": estimated.get("course"),
                "points": race.get("last_sample", {}).get("host", {}).get("native_points"),
                "steps": race["common_ticks"], "server": race["server"]["address"],
                "reused_slot": race["server"]["host"]["players"][0]["slot"],
            })
            if code:
                raise ValueError(f"Game check failed in race {i}")
            cleared = room.host.command("finish", "lobby_ready")["lobby"]
            joined = room.client.command("players", "status")
            checks[f"match_{i}_finished"] = (
                cleared["current_match"] is None and joined["active"] is False
                and joined["players"][0]["online"] is True
                and joined["players"][0]["ready"] is False
            )
        first, second = report["races"]
        checks["same_room_two_courses"] = (
            first["server"] == second["server"] and first["course"] != second["course"]
            and first["reused_slot"] == second["reused_slot"] == 2
        )
        room.shutdown()
        checks["clean_shutdown"] = True
        report["passed"] = all(checks.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("host", type=Path)
    parser.add_argument("client", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--lobby-previews", action="store_true", help="race with custom colours and car model")
    args = parser.parse_args()
    args.server = args.server.resolve(strict=True)
    args.evidence.mkdir()
    report = {"passed": False, "checks": {}, "races": []}
    try:
        check(args, report)
    finally:
        (args.evidence / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(report, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
