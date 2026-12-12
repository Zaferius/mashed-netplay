"""Run the native two-player loopback acceptance tests against one installed build."""

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
CASES = {
    "rematch": "--alternate-setup client --drop-setup --client-first --rematch --drop-results --drop-match-exit --timeout 300",
    "contact": "--rounds 2 --check-impacts --drop-pickups --check-paths --check-motion --drop-results --client-first --timeout 170",
    "keyboard": "--check-keyboard --check-motion --timeout 125",
    "respawn": "--alternate-setup host --check-respawn --timeout 120",
    "rocket": "--alternate-setup host --drop-rocket --check-motion --rounds 2 --drop-results --timeout 170",
    "follow": "--alternate-setup host --check-follow --check-motion --timeout 110",
    "mine": "--alternate-setup host --check-prop mine --check-motion --rounds 2 --timeout 170",
    "drum": "--alternate-setup host --check-prop drum --check-motion --rounds 2 --timeout 170",
    "mortar": "--alternate-setup host --drop-mortar --drop-mortar-impact --check-motion --timeout 140",
    "oil": "--drop-inventory --drop-oil --check-motion --timeout 130",
    "obstacle": "--hazard-course rouabout --require-hazard-contact --drop-hazards --check-motion --timeout 115",
    "disconnect": "--client-first --disconnect --timeout 75",
    "rejections": "",
}


def preflight(host, client):
    roots = [p.parent for p in (host, client)]
    if roots[0].samefile(roots[1]):
        raise ValueError("Separate host and client directories are required")
    for root in roots:
        config = (root / "mflng_settings.cfg").read_text(encoding="utf-8-sig")
        if "display_mode=windowed" not in {line.strip() for line in config.splitlines()}:
            raise ValueError(f"Expected the windowed lab configuration in {root}")
        (root / "netplay-profile").mkdir(exist_ok=True)
    for name in ("mflng_settings.cfg", "gamesave.bin", "videocfg.bin", "contcfg0.bin", "contcfg1.bin", "netplay-profile"):
        a, b = (root / name for root in roots)
        if a.samefile(b):
            raise ValueError(f"Shared writable data at {name}")
    hashes = {}
    for name, paths in (("game", (host, client)), ("symbols", (host.with_suffix(".map"), client.with_suffix(".map"))),
                        ("backend", [root / "mflng/mfl_race_link.dll" for root in roots])):
        left, right = (sha256(path.read_bytes()).hexdigest() for path in paths)
        if left != right:
            raise ValueError(f"Different {name} files")
        hashes[name] = left
    return hashes


def run_case(name, host, client, folder, hashes, sample_ms):
    path = folder / (name + ".json")
    cmd = [sys.executable, str(HERE / "check_race_link.py"), str(host), str(client), str(path), *CASES[name].split()]
    cmd.extend(("--sample-ms", str(sample_ms)))
    if name == "rejections":
        cmd = [sys.executable, str(HERE / "check_race_rejections.py"), str(client), str(path)]
    start = time.monotonic()
    with path.with_suffix(".log").open("xb") as output:
        result = subprocess.run(cmd, stdout=output, stderr=subprocess.STDOUT)
    data = json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}
    checks = data.get("checks", {})
    failed = [k for k, value in checks.items() if not value]
    if name != "rejections":
        if data.get("executable_sha256") != hashes["game"]:
            failed.append("game_hash")
        if not checks.get("race_state_consistent") or not checks.get("no_unexpected_exit"):
            failed.append("state_or_process")
    last = data.get("last_sample", {}).get("host", {})
    return dict(passed=bool(result.returncode == 0 and data.get("passed") and not failed),
                seconds=round(time.monotonic() - start, 2), exit_code=result.returncode,
                checks=len(checks), failed=failed, common_ticks=data.get("common_ticks"),
                divergent_ticks=data.get("divergent_ticks"), points=last.get("native_points"),
                wins=last.get("native_wins"), evidence=path.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("client", type=Path)
    parser.add_argument("output", type=Path, help="new evidence directory")
    parser.add_argument("--only", nargs="+", choices=CASES)
    parser.add_argument("--sample-ms", type=int, default=25, choices=range(4, 51), metavar="4..50")
    parser.add_argument("--pair", nargs=2, action="append", type=Path, metavar=("HOST", "CLIENT"),
                        help="additional isolated copies of this build to run cases concurrently")
    args = parser.parse_args()
    pairs = [(h.resolve(strict=True), c.resolve(strict=True)) for h, c in
             [(args.host, args.client), *(args.pair or [])]]
    hashes = preflight(*pairs[0])
    roots = [exe.parent for pair in pairs for exe in pair]
    if len(set(roots)) != len(roots) or any(preflight(*pair) != hashes for pair in pairs):
        parser.error("Each worker needs a different pair of isolated copies of the same build.")
    folder = args.output.resolve()
    folder.mkdir(parents=True, exist_ok=False)
    selected = list(dict.fromkeys(args.only or CASES))
    report = dict(sha256=hashes, selected=selected, cases={}, complete=False, passed=False, sample_ms=args.sample_ms)
    summary = folder / "summary.json"
    def worker(index):
        host, client = pairs[index]
        for name in selected[index::len(pairs)]:
            print(f"Running {name} on pair {index + 1}", flush=True)
            if preflight(host, client) != hashes:
                raise ValueError("Build changed during the run")
            row = run_case(name, host, client, folder, hashes, args.sample_ms)
            row["pair"] = index + 1
            print(name, row, flush=True)
            yield name, row

    # One pending test per pair. Only the main thread writes the combined report.
    with ThreadPoolExecutor(max_workers=len(pairs)) as pool:
        pending = {pool.submit(next, it, None): it for it in map(worker, range(len(pairs)))}
        while pending:
            future = next(as_completed(pending))
            it = pending.pop(future)
            result = future.result()
            if result is not None:
                name, row = result
                report["cases"][name] = row
                summary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
                pending[pool.submit(next, it, None)] = it
    report["complete"] = set(selected) == set(CASES)
    report["passed"] = (set(report["cases"]) == set(selected) and
                        all(row["passed"] for row in report["cases"].values()) and
                        all(preflight(*pair) == hashes for pair in pairs))
    summary.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
