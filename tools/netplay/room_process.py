"""Private pipe client for the native room manager. Never persist private replies."""

import hashlib
import json
import queue
import secrets
import subprocess
import threading
import time


class Process:
    def __init__(self, exe, mode, config, *options):
        command = [str(exe), mode] if mode else ["cmd.exe", "/d", "/c", str(exe)]
        self.proc = subprocess.Popen([*command, "--pipe", *options], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                     text=True, encoding="utf-8", creationflags=subprocess.CREATE_NO_WINDOW)
        self.messages = queue.Queue()
        self.logs = []
        self.threads = []
        for stream, sink in ((self.proc.stdout, self.messages.put), (self.proc.stderr, self.logs.append)):
            thread = threading.Thread(target=self.pump, args=(stream, sink), daemon=True)
            thread.start()
            self.threads.append(thread)
        self.send(json.dumps(config))

    @staticmethod
    def pump(stream, sink):
        for line in stream:
            sink(json.loads(line))
        stream.close()

    def send(self, line):
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()

    def read(self, event, timeout=15):
        try:
            response = self.messages.get(timeout=timeout)
        except queue.Empty:
            raise ValueError(f"Server did not return {event}, exit {self.proc.poll()}") from None
        if response.get("event") != event:
            raise ValueError(f"Expected {event}, got {response.get('event')} ({response.get('reason')})")
        return response

    def command(self, line, event):
        self.send(line)
        return self.read(event)

    def close(self):
        if self.proc.poll() is None:
            try:
                self.send("stop")
                self.proc.wait(timeout=5)
            except (BrokenPipeError, OSError, subprocess.TimeoutExpired):
                self.proc.kill()
                self.proc.wait(timeout=5)
        try:
            self.proc.stdin.close()
        except OSError:
            # Windows may report ERROR_INVALID_HANDLE when the server closed
            # its input pipe during shutdown. A live child is still an error.
            if self.proc.poll() is None:
                raise
        for thread in self.threads:
            thread.join(timeout=2)

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


class RoomPair:
    def __init__(self, stack, exe, ports, report, managed=False):
        self.ports = ports
        self.plan = None
        self.identity = {"sha256": hashlib.sha256(exe.read_bytes()).hexdigest()}
        password = secrets.token_urlsafe(24)
        opts = ["--host-port", str(ports[0]), "--client-port", str(ports[1])]
        self.host = stack.enter_context(Process(exe, "host", {"name": "Host", "password": password},
                                                 "--bind", "127.0.0.1:0", *opts,
                                                 *(["--lobby"] if managed else [])))
        owner = self.host.read("listening")
        code = self.host.command("invite", "invite")["code"]
        self.client = stack.enter_context(Process(exe, "join", {"name": "Guest", "invite": code,
                                                                "password": password}, *opts))
        player = self.client.read("joined")
        self.bridges = {"H": owner["bridge"], "C": player["bridge"]}
        self.identity.update(bridges=self.bridges, address=owner["address"], slots=[owner["slot"], player["slot"]])
        if self.identity["slots"] != [1, 2] or len(set(ports + tuple(self.bridges.values()))) != 4:
            raise ValueError("Room did not allocate two independent game endpoints")
        self.attach(report)

    def attach(self, report):
        self.report = report
        self.audit = report["server"] = dict(self.identity)
        self.stopped = None
        self.resumed = None

    def observe(self, host):
        if host["phase"] != 6 or host["round"] != 1:
            return
        if self.stopped is None and host["tick"] >= 205 and host["remote_throttle"] == 177:
            self.client.command("disconnect", "suspended")
            self.stopped = time.monotonic()
            self.audit["disconnect_tick"] = host["tick"]
        elif self.stopped and not self.resumed and host["remote_throttle"] == 0 and host["throttles"] == [255, 0]:
            self.audit["neutral_ms"] = round(1000 * (time.monotonic() - self.stopped))
            self.audit["returned_slot"] = self.client.command("reconnect", "resumed")["slot"]
            self.resumed = time.monotonic()
        elif self.resumed and host["remote_throttle"] == 177 and host["throttles"] == [255, 177]:
            self.audit.setdefault("resumed_tick", host["tick"])

    def finish(self, resume, close=True):
        status = self.host.command("status", "status")
        guest = self.client.command("status", "status")
        self.audit.update(host=status, guest=guest)
        checks = self.report["checks"]
        checks["server_forwarded_both_directions"] = (status["active"] and len(status["players"]) == 1
            and status["players"][0]["slot"] == 2 and status["players"][0]["online"]
            and min(status["forwarded_guest"], status["forwarded_host"], guest["sent"], guest["received"]) > 10)
        if resume:
            checks["server_reconnect"] = bool(self.audit.get("returned_slot") == 2
                and 0 < self.audit.get("neutral_ms", 0) < 1000
                and self.audit.get("resumed_tick", 0) > self.audit["disconnect_tick"])
        if self.plan:
            checks["lobby_game_setup"] = bool(status["lobby"]["current_match"] == self.plan["match"])
            self.audit["armed"] = self.plan["match"]
        if close:
            self.shutdown()
            checks["clean_server_shutdown"] = True

    def shutdown(self):
        self.client.command("leave", "left")
        self.host.command("stop", "stopped")
        if any(p.proc.wait(timeout=5) != 0 for p in (self.client, self.host)):
            raise ValueError("Room process failed during shutdown")
