"""Read title markers from the pinned stock game or a locally built MFLng."""

import argparse
import ctypes
import ctypes.wintypes as win
from contextlib import contextmanager
import hashlib
import json
import pathlib
import re
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "ci"))
from smoke_release import delta

SYMBOLS = ("g_menu_current", "g_menu_fade_alpha", "g_app_state", "g_race_phase")


def image_addresses(exe, symbols=SYMBOLS):
    if exe.name.casefold() == "mfl.exe":
        sha1 = hashlib.sha1(exe.read_bytes()).hexdigest()
        if sha1 != "d52ca4a5995875b6d052707188e2c6d065f41766":
            raise ValueError("Unsupported stock executable hash.")
        return dict(zip(SYMBOLS, (0x69CBD0, 0x69D1E4, 0x76E7F4, 0x652F68), strict=True))

    map_path = exe.with_suffix(".map")
    delta(str(exe), str(map_path))
    text = map_path.read_text(encoding="ascii")
    addresses = {}
    for name in symbols:
        row = re.search(r"^\s+\w+:\w+\s+_" + name + r"\s+([0-9a-fA-F]{8})\s", text, re.M)
        if row is None:
            raise ValueError(f"No linker symbol for {name}")
        addresses[name] = int(row[1], 16)
    return addresses


@contextmanager
def open_read_process(pid, exe):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.argtypes = (win.DWORD, win.BOOL, win.DWORD)
    kernel.OpenProcess.restype = win.HANDLE
    kernel.QueryFullProcessImageNameW.argtypes = (win.HANDLE, win.DWORD, win.LPWSTR,
                                                 ctypes.POINTER(win.DWORD))
    kernel.QueryFullProcessImageNameW.restype = win.BOOL
    kernel.ReadProcessMemory.argtypes = (win.HANDLE, win.LPCVOID, win.LPVOID, ctypes.c_size_t,
                                         ctypes.POINTER(ctypes.c_size_t))
    kernel.ReadProcessMemory.restype = win.BOOL
    kernel.CloseHandle.argtypes = (win.HANDLE,)

    handle = kernel.OpenProcess(0x1010, False, pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        image = ctypes.create_unicode_buffer(32768)
        size = win.DWORD(len(image))
        if not kernel.QueryFullProcessImageNameW(handle, 0, image, ctypes.byref(size)):
            raise ctypes.WinError(ctypes.get_last_error())
        if pathlib.Path(image.value).resolve() != exe:
            raise ValueError("Process executable does not match the linker map's executable.")

        def read(address, size):
            data = ctypes.create_string_buffer(size)
            size_read = ctypes.c_size_t()
            result = kernel.ReadProcessMemory(handle, address, data, size, ctypes.byref(size_read))
            if not result or size_read.value != size:
                raise ctypes.WinError(ctypes.get_last_error())
            return data.raw

        yield read
    finally:
        kernel.CloseHandle(handle)


def read_state(pid, exe, addresses=None):
    if addresses is None:
        addresses = image_addresses(exe)
    with open_read_process(pid, exe) as read:
        return {name: {"address": hex(address), "value": struct.unpack("<I", read(address, 4))[0]}
                for name, address in addresses.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid", type=int)
    parser.add_argument("exe", type=pathlib.Path)
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    state = read_state(args.pid, exe)
    title = state["g_menu_current"]["value"] == 1 and state["g_menu_fade_alpha"]["value"] == 0
    print(json.dumps({"executable": str(exe), "title_markers_match": title, "state": state}, indent=2))
    return 0 if title else 1


if __name__ == "__main__":
    raise SystemExit(main())
