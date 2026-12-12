"""Exercise the native loopback receiver using real UDP datagrams."""

import pathlib
import socket
import subprocess
import sys
import time

from send_input import GET_TICK_COUNT, encode


def expect_sample(monitor, expected):
    monitor.stdin.write("\n")
    monitor.stdin.flush()
    actual = tuple(map(int, monitor.stdout.readline().split()))
    if actual != expected:
        raise AssertionError(f"Expected {expected}, got {actual}")


def main(executable):
    with (subprocess.Popen([str(executable.resolve())], stdin=subprocess.PIPE,
                           stdout=subprocess.PIPE, text=True) as monitor,
          socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer,
          socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other):
        try:
            status = monitor.stdout.readline().split()
            if len(status) != 2 or status[0] != "port":
                raise RuntimeError(f"Receiver did not announce a port: {status}")
            destination = ("127.0.0.1", int(status[1]))
            neutral = (0, 0, 0, 0, 0)
            expect_sample(monitor, neutral)

            sample = encode(1, 0xFFFFFFFE, -255, 180, 12, 5)
            peer.sendto(sample, destination)
            expect_sample(monitor, (1, -255, 180, 12, 5))

            malformed = bytearray(encode(1, 0xFFFFFFFF, 10, 0, 0, 0))
            malformed[7] = 1
            peer.sendto(malformed, destination)
            peer.sendto(sample + b"\0" * 100, destination)
            peer.sendto(encode(1, 0xFFFFFFFE, 20, 0, 0, 0), destination)
            other.sendto(encode(2, 0, 20, 0, 0, 0), destination)
            expect_sample(monitor, (1, -255, 180, 12, 5))

            peer.sendto(encode(1, 0, 255, 0, 220, 2), destination)
            expect_sample(monitor, (1, 255, 0, 220, 2))
            time.sleep(0.35)
            peer.sendto(sample, destination)
            stale = encode(1, 1, -10, 255, 0, 1,
                           sent_at=(GET_TICK_COUNT() - 400) & 0xFFFFFFFF)
            peer.sendto(stale, destination)
            expect_sample(monitor, neutral)

            other.sendto(encode(2, 0, 0, 0, 0, 1), destination)
            expect_sample(monitor, (1, 0, 0, 0, 1))
            monitor.stdin.write("quit\n")
            monitor.stdin.flush()
            if monitor.wait(timeout=3) != 0:
                raise RuntimeError("Receiver exited with an error.")
        finally:
            if monitor.poll() is None:
                monitor.kill()
                monitor.wait(timeout=3)
    print("PASS: loopback input, malformed packet rejection, ownership, wrap, timeout, reconnect")


if __name__ == "__main__":
    main(pathlib.Path(sys.argv[1]))
