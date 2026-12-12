"""Create two independent keyboard bindings in the isolated Player 2 test copy."""

import argparse
import hashlib
from pathlib import Path
import struct

KEYBOARD_BINDINGS = (
    (0x1F, 0x2D, 0x1E, 0x20, 0x1C, 0x01, 0x01, 0x1E, 0x2E, 0xCB, 0xCD, 0xC8, 0xD0),
    (0x48, 0x4C, 0x4F, 0x53, 0x9C, 0xB5, 0x4A, 0x4E, 0x52, 0x4B, 0x4D, 0x47, 0x51),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game_copy", type=Path)
    game_copy = parser.parse_args().game_copy.resolve(strict=True)
    if game_copy.name.casefold() != "player2-game":
        parser.error("Use the dedicated player2-game test copy.")
    if hashlib.sha1((game_copy / "MFL.exe").read_bytes()).hexdigest() != "d52ca4a5995875b6d052707188e2c6d065f41766":
        parser.error("Unsupported stock game executable in the test copy.")

    for player, keys in enumerate(KEYBOARD_BINDINGS):
        path = game_copy / f"contcfg{player}.bin"
        record = struct.pack("<I260s13I2I188x", 6, b"Keyboard", *keys, 2, 0)
        try:
            with path.open("xb") as output:
                output.write(record)
        except FileExistsError:
            print(f"Kept {path.name}")
        else:
            print(f"Created {path.name}")


if __name__ == "__main__":
    main()
