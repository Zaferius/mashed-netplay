"""Send fixed or manually entered controls to the loopback developer receiver."""

import argparse
import ctypes
import secrets
import socket
import struct
import threading

BUTTON_MASK = 7
GET_TICK_COUNT = ctypes.WinDLL('kernel32').GetTickCount
GET_TICK_COUNT.restype = ctypes.c_uint32


def encode(session, sequence, steering, throttle, brake, buttons, *, sent_at=None):
    if not (-255 <= steering <= 255 and 0 <= throttle <= 255 and 0 <= brake <= 255):
        raise ValueError("Steering is -255..255. Throttle and brake are 0..255.")
    if not 0 <= buttons <= BUTTON_MASK:
        raise ValueError("Button mask is 0..7 (fire=1, drop=2, taunt=4).")
    tick = GET_TICK_COUNT() if sent_at is None else sent_at
    return struct.pack("!4sBBHIIIhBB", b"MFLI", 1, buttons, 0, session, sequence,
                       tick, steering, throttle, brake)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", type=int)
    parser.add_argument("--sample", nargs=4, type=int, metavar=("STEER", "THROTTLE", "BRAKE", "BUTTONS"))
    parser.add_argument("--seconds", type=float, default=2)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("Port must be 1..65535.")
    if not 0 < args.seconds <= 300:
        parser.error("Duration must be greater than zero and at most 300 seconds.")

    destination = ("127.0.0.1", args.port)
    session = secrets.randbelow(0xFFFFFFFF) + 1
    sample = tuple(args.sample or (0, 0, 0, 0))
    try:
        encode(session, 0, *sample)
    except ValueError as error:
        parser.error(str(error))

    stop = threading.Event()
    lock = threading.Lock()

    def send(peer):
        sequence = 0
        while not stop.is_set():
            with lock:
                packet = encode(session, sequence, *sample)
            peer.sendto(packet, destination)
            sequence = (sequence + 1) & 0xFFFFFFFF
            stop.wait(0.05)
        peer.sendto(encode(session, sequence, 0, 0, 0, 0), destination)

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
        worker = threading.Thread(target=send, args=(peer,))
        worker.start()
        try:
            if args.sample is not None:
                stop.wait(args.seconds)
            else:
                print("Enter STEER THROTTLE BRAKE BUTTONS, or q to quit.")
                while (line := input("> ").strip().lower()) != "q":
                    try:
                        updated = tuple(map(int, line.split()))
                        if len(updated) != 4:
                            raise ValueError("Enter four integers.")
                        encode(session, 0, *updated)
                    except ValueError as error:
                        print(error)
                        continue
                    with lock:
                        sample = updated
        except (EOFError, KeyboardInterrupt):
            pass
        finally:
            stop.set()
            worker.join()


if __name__ == "__main__":
    main()
