"""Prove add-only install, collision refusal and unchanged uninstall on copies."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time
import zipfile

from package_netplay import GAME_FILES, PROJECT_FILES, ROOM_FILES, RUNTIME, SERVER_NOTICES, STOCK


def snapshot(root):
    def digest(path):
        with path.open("rb") as file:
            return hashlib.file_digest(file, "sha256").hexdigest()

    return {item.relative_to(root).as_posix(): digest(item)
            for item in root.rglob("*") if item.is_file()}


def run(installer, command, root, expected):
    result = subprocess.run([str(installer), command, str(root)], check=False, timeout=50,
                            capture_output=True, text=True, errors="replace")
    if result.returncode != expected:
        raise ValueError(f"Installer {command} returned {result.returncode}, expected {expected}: {result.stderr}")
    return result.stderr


def check(args, report):
    args.lab.mkdir()
    installed = args.lab / "compatible"
    conflicting = args.lab / "collision"
    unsupported = args.lab / "different-build"
    shutil.copytree(args.fixture, installed)
    shutil.copytree(args.fixture, conflicting)
    unsupported.mkdir()
    (unsupported / "TOASTART").mkdir()
    (unsupported / "toastaudio").mkdir()
    (unsupported / "MFL.exe").write_bytes(b"unrecognized fixture")

    baseline = snapshot(installed)
    with zipfile.ZipFile(args.payload) as payload:
        shared, game = {}, {}
        for entry in payload.infolist():
            prefix, name = entry.filename.split("/", 1)
            if prefix not in ("common", "unified"):
                raise ValueError(f"Unexpected payload prefix {prefix}")
            files = shared if prefix == "common" else game
            if name in files:
                raise ValueError(f"Duplicate payload entry {entry.filename}")
            blob = payload.read(entry)
            if hashlib.sha1(blob).hexdigest() == STOCK:
                raise ValueError(f"The stock executable appeared in {entry.filename}")
            files[name] = hashlib.sha256(blob).hexdigest()
        lane_names = set(GAME_FILES.values())
        common_names = set(ROOM_FILES) | PROJECT_FILES.keys() | RUNTIME.keys() | {SERVER_NOTICES}
        if game.keys() != lane_names or shared.keys() != common_names:
            raise ValueError("The payload contents differ from the release allowlist")
        expected = shared | game
        packaged = set(expected)
        checks = report["checks"]
        checks["payload_only_contains_allowlisted_files"] = True
        checks["payload_runtime_matches_pinned_hashes"] = all(
            shared[name] == digest for name, digest in RUNTIME.items())
        checks["payload_has_current_credits_and_license_notices"] = all(
            payload.read(f"common/{name}") == path.read_bytes() and path.stat().st_size > 0
            for name, path in PROJECT_FILES.items()) and bool(
                payload.read(f"common/{SERVER_NOTICES}").strip())
    receipt = "mflng/netplay-install-v1.txt"
    install = "--install"
    variant = "unified"
    (conflicting / "MashedRooms.exe").write_bytes(b"preserve this existing file")
    for lab, name in ((conflicting, "collision_refused"), (unsupported, "unsupported_refused")):
        before = snapshot(lab)
        run(args.installer, install, lab, 1)
        checks[name] = snapshot(lab) == before

    run(args.installer, install, installed, 0)
    changed = snapshot(installed)
    checks["fixed_allowlist"] = set(changed) - set(baseline) == (packaged - set(baseline)) | {receipt}
    checks["existing_files_untouched_after_install"] = all(changed[name] == digest for name, digest in baseline.items())
    checks["installed_payload_hashes_match"] = all(changed.get(name) == digest for name, digest in expected.items())
    checks["receipt_identifies_unified_install"] = (
        (installed / receipt).read_text().splitlines()[0] == variant)
    records = (installed / receipt).read_text().splitlines()[1:]
    checks["receipt_records_installed_hashes"] = set(records) == {
        f"{expected[name]}\t{name}" for name in packaged - set(baseline)}
    run(args.installer, install, installed, 1)
    checks["duplicate_install_refused"] = snapshot(installed) == changed
    run(args.installer, "--install-v18", installed, 1)
    run(args.installer, "--install-v19", installed, 1)
    checks["legacy_install_modes_removed"] = snapshot(installed) == changed

    # Python's ordinary file handle allows other reads but denies delete sharing.
    locked_file = installed / "mflng/mfl_race_link.dll"
    with locked_file.open("rb"):
        error = run(args.installer, "--uninstall", installed, 1)
        checks["locked_file_reports_retry"] = "then retry" in error and locked_file.name in error
        checks["sharing_lock_preserves_receipt_and_patch"] = snapshot(installed) == changed

    # Start the installed EXE in an isolated profile. Only this child is cleaned up.
    profile = args.lab / "profile"
    profile.mkdir()
    env = {key: val for key, val in os.environ.items() if not key.upper().startswith("MFL_")}
    env["LOCALAPPDATA"] = str(profile.resolve())
    exe = (installed / "MFLng.netplay.exe").resolve()
    game_process = subprocess.Popen([str(exe)], cwd=installed, env=env)
    try:
        time.sleep(0.6)
        if game_process.poll() is not None:
            raise ValueError("The installed game exited before the uninstall lock check")
        error = run(args.installer, "--uninstall", installed, 1)
        checks["running_game_reports_retry"] = "then retry" in error and exe.name in error
        current = snapshot(installed)
        checks["running_game_preserves_receipt_and_patch"] = all(
            current.get(name) == changed[name] for name in (set(changed) - set(baseline)))
    finally:
        if game_process.poll() is None:
            game_process.terminate()
        game_process.wait(timeout=10)

    # First launch can create settings and logs, which also belong to the player.
    current = snapshot(installed)
    generated = current.keys() - changed.keys()
    checks["running_game_only_creates_runtime_files"] = all(
        name == "videocfg.bin" or name.endswith(".log") for name in generated)
    baseline.update({name: current[name] for name in generated})

    run(args.installer, "--uninstall", installed, 0)
    checks["uninstall_restores_original_file_set"] = snapshot(installed) == baseline

    run(args.installer, install, installed, 0)
    (installed / receipt).write_text(
        "\n".join([variant, *(line.split("\t")[-1] for line in records)]) + "\n")
    run(args.installer, "--uninstall", installed, 0)
    checks["legacy_path_only_receipt_supported"] = snapshot(installed) == baseline

    if args.alternate_installer:
        for legacy in ("v18", "v19"):
            run(args.alternate_installer, "--install-" + legacy, installed, 0)
            alternate = snapshot(installed)
            legacy_receipt = (installed / receipt).read_text().splitlines()
            if len(legacy_receipt) < 2 or any("\t" not in line for line in legacy_receipt[1:]):
                raise ValueError(f"The alternate installer wrote a path-only {legacy} receipt")
            checks[f"{legacy}_payload_differs"] = any(
                alternate.get(name) != expected[name] for name in lane_names)
            run(args.installer, "--uninstall", installed, 0)
            checks[f"new_setup_removes_recorded_{legacy}"] = snapshot(installed) == baseline

    run(args.installer, install, installed, 0)
    bridge = "mflng/mfl_race_link.dll"
    app = installed / bridge
    with app.open("ab") as file:
        file.write(b"changed by test")
    modified = snapshot(installed)[bridge]
    run(args.installer, "--uninstall", installed, 0)
    after = snapshot(installed)
    checks["modified_file_preserved"] = after.get(bridge) == modified
    receipt_path = installed / receipt
    checks["retained_receipt_matches"] = (
        receipt_path.is_file() and receipt_path.read_text().splitlines()
        == [variant, f"{expected[bridge]}\t{bridge}"])
    checks["original_files_still_untouched"] = all(after[name] == digest for name, digest in baseline.items())
    report["passed"] = all(checks.values())
    report["bundled_files"] = len(packaged)
    report["game_sha256"] = game


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("installer", "payload", "fixture", "lab", "evidence"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--alternate-installer", type=Path,
                        help="previous two-variant setup with hash receipts")
    args = parser.parse_args()
    args.installer = args.installer.resolve(strict=True)
    if args.alternate_installer:
        args.alternate_installer = args.alternate_installer.resolve(strict=True)
    report = {"passed": False, "checks": {}}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            check(args, report)
        finally:
            json.dump(report, output, indent=2)
            print(report)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
