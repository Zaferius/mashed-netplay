"""Create the installer payload from an explicit set of community outputs."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile

REPO = Path(__file__).resolve().parents[2]
RUNTIME = {
    # Runtime files from the MFL-recomp 1130_0503_full release manifest.
    "mflrw.dll": "34cae587ff8ed671afce43f844ee67648624d5a18d66cfb10c3c90bb7413bfc8",
    "mflng/mfl_audio_miniaudio.dll": "ca33e824a8f86f9bd4b69a5d6ebc79deab1e778da2f2a23ad7f4795852fadcc5",
    "mflng/mfl_video_ffmpeg.dll": "3cdde27b8b08197461f89d419cbf11481685ffb966c36116dd4643cbde97bb8c",
    "mflng/avcodec-61.dll": "2ea900e13ba7d4e056399e37776769dd4824d3f6b72aff1ad1e8b0c91d8e5315",
    "mflng/avformat-61.dll": "afdc2b923c27b0a78b941f922a57b6146aadb1d4219b70696b660534987a24bd",
    "mflng/avutil-59.dll": "15ea461d23398573bfd3f0e8068bd65c2a8d1ddea5c266d8606819dc723efa40",
    "mflng/swscale-8.dll": "7fa72483c08b8f42586c5620f3f69c4916443d7b67edc2b6defc85cae2b2c9c8",
}
NOTICES = ("ffmpeg", "libpng", "lua40", "miniaudio", "qhull", "winpthreads", "zlib")
STOCK = "d52ca4a5995875b6d052707188e2c6d065f41766"


def server_notices():
    metadata = json.loads(subprocess.check_output([
        "cargo", "metadata", "--locked", "--format-version", "1",
        "--filter-platform", "x86_64-pc-windows-msvc",
    ], cwd=REPO / "server"))
    active = {node["id"] for node in metadata["resolve"]["nodes"]}
    dependencies = [pkg for pkg in metadata["packages"] if pkg["id"] in active and pkg["source"]]
    lines = ["MashedServer dependency notices", ""]
    for pkg in sorted(dependencies, key=lambda pkg: (pkg["name"], pkg["version"])):
        header = f'{pkg["name"]} {pkg["version"]}'
        lines.extend([header, "=" * len(header), pkg.get("license") or "See included license",
                      pkg.get("repository") or "https://crates.io/crates/" + pkg["name"], ""])
        directory = Path(pkg["manifest_path"]).parent
        candidates = {path for path in directory.iterdir() if path.is_file() and
                      path.name.upper().startswith(("LICENSE", "COPYING", "NOTICE"))}
        if pkg.get("license_file"):
            candidates.add(directory / pkg["license_file"])
        for path in sorted(candidates, key=lambda path: path.name):
            lines.extend([path.name, path.read_text(encoding="utf-8", errors="replace").strip(), ""])
    return "\n".join(lines).encode("utf-8")


def package(args):
    files = {
        "MashedServer.exe": args.server / "MashedServer.exe",
        "MashedRooms.exe": args.ui / "MashedRooms.exe",
        "mflng/netplay-guide.md": REPO / "docs/RELEASE.md",
    }
    for name in NOTICES:
        files[f"mflng/netplay-notices/{name}.txt"] = REPO / "third_party/LICENSES" / f"{name}.txt"
    for name, expected in RUNTIME.items():
        path = args.runtime / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f"Runtime build mismatch for {name}")
        files[name] = path
    blobs = {f"common/{name}": path.read_bytes() for name, path in files.items()}
    blobs["common/mflng/netplay-notices/mashedserver.txt"] = server_notices()
    for version, build in (("18", args.game), ("19", args.game_group)):
        entry = f"mfl_race_link_v{version}\0".encode("ascii")
        for source, target in (("ours.exe", "MFLng.netplay.exe"),
                               ("mfl_race_link.dll", "mflng/mfl_race_link.dll")):
            blob = (build / source).read_bytes()
            if entry not in blob:
                raise ValueError(f"{build / source} does not use the v{version} race link")
            blobs[f"v{version}/{target}"] = blob
    for name, blob in blobs.items():
        if hashlib.sha1(blob).hexdigest() == STOCK:
            raise ValueError(f"The stock executable appeared in {name}")
        if name.endswith((".exe", ".dll")) and blob[:2] != b"MZ":
            raise ValueError(f"Invalid binary {name}")
    with zipfile.ZipFile(args.output, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zip:
        for name, blob in sorted(blobs.items()):
            info = zipfile.ZipInfo(name)
            zip.writestr(info, blob, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
            print(hashlib.sha256(blob).hexdigest(), name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("game", "game-group", "server", "ui", "runtime", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    package(parser.parse_args())
