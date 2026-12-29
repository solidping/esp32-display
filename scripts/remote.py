#!/usr/bin/env python3
"""Looks at a display and touches it, from a terminal.

Over USB, any display:
    scripts/remote.py /dev/cu.usbmodem1101 shot screen.png
Over the network, only a test build (make build TEST=1):
    scripts/remote.py http://192.168.1.42 shot screen.png

Commands, several in a row if needed:
    shot FILE | tap X Y | swipe X1 Y1 X2 Y2 | report | wait SECONDS | status | log

`report` opens the page "Report a problem", as two fingers held on the screen do.
"""

import base64
import json
import os
import re
import select
import sys
import termios
import time
import tty
import urllib.request

# An interrupt of the display writes its warnings past the lock of the console: in the middle of an answer
# (ESP_DRAM_LOG: a level and a tag, no time).
INTERRUPT_LOG = re.compile(rb"[EW] [\w.]+: [^\r\n]*\r*\n")


class Network:
    def __init__(self, address):
        self.address = address.rstrip("/")

    def call(self, path, method="GET"):
        request = urllib.request.Request(self.address + path, method=method, headers={"X-Display": "1"})
        # Straight to the display, whatever proxy the computer uses.
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        with opener.open(request, timeout=10) as answer:
            return answer.read()

    def touch(self, x, y, down):
        self.call(f"/touch?x={x}&y={y}&down={int(down)}", "POST")

    def tap(self, x, y):
        self.touch(x, y, True)
        time.sleep(0.06)
        self.touch(x, y, False)

    def swipe(self, x1, y1, x2, y2):
        for step in range(11):
            self.touch(x1 + (x2 - x1) * step // 10, y1 + (y2 - y1) * step // 10, True)
            time.sleep(0.03)
        self.touch(x2, y2, False)

    def report(self):
        self.call("/report", "POST")

    def shot(self):
        return self.call("/screen.png")

    def status(self):
        return json.loads(self.call("/status"))

    def log(self):
        return self.call("/log").decode(errors="replace")


def after(lines, mark):
    start = next(i for i, line in enumerate(lines) if line.endswith(mark))
    return lines[start + 1 : -1]


class Usb:
    def __init__(self, path):
        self.port = os.open(path, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.port)
        termios.tcflush(self.port, termios.TCIFLUSH)

    def ask(self, command, is_last, seconds=15):
        # The first end of line gets rid of what another program (esptool) left unfinished.
        os.write(self.port, b"\n" + command.encode() + b"\n")
        data = b""
        end = time.monotonic() + seconds
        lines = []
        while time.monotonic() < end:
            if select.select([self.port], [], [], 0.5)[0]:
                data = INTERRUPT_LOG.sub(b"", data + os.read(self.port, 4096))  # what it cut is whole again
            *complete, data = data.split(b"\n")
            for line in complete:
                lines.append(line.decode(errors="replace").strip())
                if is_last(lines[-1]):  # after a restart, the end of a line of the log can stand before the answer
                    return lines
        raise TimeoutError(f"no answer to {command}")

    def tap(self, x, y):
        self.ask(f"tap {x} {y}", lambda line: line.endswith("ok"))

    def swipe(self, *points):
        self.ask("swipe %d %d %d %d" % points, lambda line: line.endswith("ok"))

    def report(self):
        self.ask("report", lambda line: line.endswith("ok"))

    def shot(self):
        lines = self.ask("screen", lambda line: line.endswith("-----END PNG-----"))
        lines = after(lines, "-----BEGIN PNG-----")
        return base64.b64decode("".join(line for line in lines if " " not in line))  # the log can write in between

    def status(self):
        # The first field: "name" since 0.3.0, "version" before.
        start = re.compile(r'\{"(name|version)"')
        line = self.ask("status", start.search)[-1]
        return json.loads(line[start.search(line).start() :])

    def log(self):
        lines = self.ask("log", lambda line: line.endswith("-----END LOG-----"))
        return "\n".join(after(lines, "-----BEGIN LOG-----"))


def main(args):
    if len(args) < 2:
        sys.exit(__doc__)
    display = (Network if args[0].startswith("http") else Usb)(args.pop(0))
    while args:
        command = args.pop(0)
        if command == "shot":
            with open(args.pop(0), "wb") as file:
                file.write(display.shot())
        elif command == "tap":
            display.tap(*(int(args.pop(0)) for _ in range(2)))
        elif command == "swipe":
            display.swipe(*(int(args.pop(0)) for _ in range(4)))
        elif command == "report":
            display.report()
        elif command == "wait":
            time.sleep(float(args.pop(0)))
        elif command == "status":
            print(json.dumps(display.status(), indent=2))
        elif command == "log":
            print(display.log())
        else:
            sys.exit(f"unknown command {command}")


if __name__ == "__main__":
    main(sys.argv[1:])
