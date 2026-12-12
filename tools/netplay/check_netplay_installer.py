"""Prove add-only install, collision refusal and unchanged uninstall on copies."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import zipfile


def snapshot(root):
    def digest(path):
        with path.open("rb") as file:
            return hashlib.file_digest(file, "sha256").hexdigest()

    return {item.relative_to(root).as_posix(): digest(item)
            for item in root.rglob("*") if item.is_file()}


def run(installer, command, root, expected):
    result = subprocess.run([str(installer), command, str(root)], check=False, timeout=50)
    if result.returncode != expected:
        raise ValueError(f"Installer {command} returned {result.returncode}, expected {expected}")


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
        shared, variants = {}, {"v18": {}, "v19": {}}
        for entry in payload.infolist():
            prefix, name = entry.filename.split("/", 1)
            files = shared if prefix == "common" else variants[prefix]
            if name in files:
                raise ValueError(f"Duplicate payload entry {entry.filename}")
            files[name] = hashlib.sha256(payload.read(entry)).hexdigest()
        lane_names = {"MFLng.netplay.exe", "mflng/mfl_race_link.dll"}
        if (any(files.keys() != lane_names for files in variants.values()) or shared.keys() & lane_names
                or any(variants["v18"][name] == variants["v19"][name] for name in lane_names)):
            raise ValueError("Each game variant needs its own executable and matching race-link DLL")
        expected = shared | variants[args.variant]
        packaged = set(expected)
        if any(name.lower().startswith(("toast", "mfl.exe")) or
               name.lower().endswith((".bin", ".map", ".log", ".pdb")) for name in packaged):
            raise ValueError("Unexpected stock data, settings or developer output in payload")
    receipt = "mflng/netplay-install-v1.txt"
    install = "--install-" + args.variant
    other = "--install-v19" if args.variant == "v18" else "--install-v18"
    (conflicting / "MashedRooms.exe").write_bytes(b"preserve this existing file")
    checks = report["checks"]
    for lab, name in ((conflicting, "collision_refused"), (unsupported, "unsupported_refused")):
        before = snapshot(lab)
        run(args.installer, install, lab, 1)
        checks[name] = snapshot(lab) == before

    run(args.installer, install, installed, 0)
    changed = snapshot(installed)
    checks["fixed_allowlist"] = set(changed) - set(baseline) == (packaged - set(baseline)) | {receipt}
    checks["existing_files_untouched_after_install"] = all(changed[name] == digest for name, digest in baseline.items())
    checks["installed_payload_hashes_match"] = all(changed.get(name) == digest for name, digest in expected.items())
    checks["receipt_selects_installed_variant"] = (
        (installed / receipt).read_text().splitlines()[0] == args.variant)
    run(args.installer, install, installed, 1)
    checks["duplicate_install_refused"] = snapshot(installed) == changed
    run(args.installer, other, installed, 1)
    checks["variant_change_requires_uninstall"] = snapshot(installed) == changed
    run(args.installer, "--uninstall", installed, 0)
    checks["uninstall_restores_original_file_set"] = snapshot(installed) == baseline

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
        receipt_path.is_file() and receipt_path.read_text().splitlines() == [args.variant, bridge])
    checks["original_files_still_untouched"] = all(after[name] == digest for name, digest in baseline.items())
    report["passed"] = all(checks.values())
    report["bundled_files"] = len(packaged)
    report["variant_sha256"] = variants[args.variant]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("installer", "payload", "fixture", "lab", "evidence"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--variant", choices=("v18", "v19"), required=True)
    args = parser.parse_args()
    args.installer = args.installer.resolve(strict=True)
    report = {"passed": False, "variant": args.variant, "checks": {}}
    with args.evidence.open("x", encoding="utf-8") as output:
        try:
            check(args, report)
        finally:
            json.dump(report, output, indent=2)
            print(report)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
