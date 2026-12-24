#!/usr/bin/env python3
"""The whole firmware in QEMU, against a real SolidPing server in test mode on localhost:4000.

Goes through the setup by touching the screen, then checks that what happens on the server shows on the display.
Leaves a picture of each step in build-qemu/screens/, and the log of the display when a step fails.
"""

import json
import os
import re
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import remote  # noqa: E402

SERVER = "http://localhost:4000/api/v1"
CONSOLE = ("127.0.0.1", 8073)
REMOTE = "http://127.0.0.1:8072"
SCREENS = os.path.join(ROOT, "build-qemu", "screens")
KEYS = {
    **{key: (16 + 32 * i, 100) for i, key in enumerate("qwertyuiop")},
    **{key: (32 + 32 * i, 140) for i, key in enumerate("asdfghjkl")},
    **{key: (64 + 32 * i, 180) for i, key in enumerate("zxcvbnm")},
    " ": (144, 220),
    "OK": (280, 220),
}


class Console(remote.Usb):
    def __init__(self):
        for _ in range(50):
            try:
                self.socket = socket.create_connection(CONSOLE)
                break
            except OSError:
                time.sleep(0.2)
        self.port = self.socket.fileno()


class Api:
    def __init__(self):
        self.token = None
        self.token = self.call("POST", "/auth/login", {"org": "test", "email": "test@test.com", "password": "test"})[
            "accessToken"
        ]

    def call(self, method, path, body=None):
        headers = {"Content-Type": "application/json"}
        if self.token:
            headers["Authorization"] = "Bearer " + self.token
        data = None if body is None else json.dumps(body).encode()
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        with opener.open(urllib.request.Request(SERVER + path, data, headers, method=method), timeout=10) as answer:
            return json.loads(answer.read() or b"null")

    def open_incidents(self):
        return self.call("GET", "/orgs/test/incidents?state=active&size=1")["pagination"]["total"]


def until(what, condition, seconds=20):
    start = time.monotonic()
    while time.monotonic() - start < seconds:
        value = condition()
        if value:
            print(f"ok   {what} ({time.monotonic() - start:.1f} s)")
            return value
        time.sleep(0.1)
    raise SystemExit(f"FAIL {what}")


def check(what, condition):
    if not condition:
        raise SystemExit(f"FAIL {what}")
    print(f"ok   {what}")


def picture(display, name):
    time.sleep(0.5)  # the interface draws what changed
    data = display.shot()
    check(f"picture {name}", data.startswith(b"\x89PNG") and data.endswith(b"IEND\xaeB`\x82"))
    with open(os.path.join(SCREENS, name + ".png"), "wb") as file:
        file.write(data)
    return data


def type_text(display, text):
    for key in [*text, "OK"]:
        display.tap(*KEYS[key])


def refused(path):
    try:
        urllib.request.build_opener(urllib.request.ProxyHandler({})).open(REMOTE + path, timeout=10)
    except urllib.error.HTTPError as error:
        return error.code
    return None


def main():
    os.makedirs(SCREENS, exist_ok=True)
    console = Console()
    try:
        steps(console, Api())
    except SystemExit:
        picture(console, "failed")
        with open(os.path.join(SCREENS, "failed.txt"), "w") as file:
            file.write(json.dumps(console.status()) + "\n" + console.log())
        raise


def steps(console, api):
    time.sleep(6)

    # Setup, touched through the USB console.
    networks = picture(console, "01-networks")
    console.tap(100, 66)
    time.sleep(0.5)
    type_text(console, "wrong horse")
    time.sleep(2.5)
    picture(console, "02-wrong-password")
    console.tap(20, 20)
    until("is back to the networks", lambda: console.shot() == networks)  # it looks for them again
    console.tap(100, 66)
    time.sleep(0.5)  # the text is kept
    for _ in "wrong horse":
        console.tap(300, 180)
    type_text(console, "correct horse")
    until("joins the network", lambda: console.status()["online"])
    time.sleep(1)
    picture(console, "03-server")
    console.tap(238, 210)
    code = until("shows a code", lambda: console.status()["approvalCode"])
    check("the code looks like one", re.fullmatch(r"[A-Z0-9]{4}-[A-Z0-9]{4}", code))
    picture(console, "04-approval")
    api.call("POST", "/auth/device/consent", {"userCode": code, "org": "test", "approve": True, "expiresInDays": 0})
    until("is approved", lambda: console.status()["signedIn"])
    until("is live", lambda: console.status()["link"] == "live")
    incidents = api.open_incidents()
    check("counts the open incidents", console.status()["openIncidents"] == incidents)
    picture(console, "05-overview")

    # A test build answers over the network, but not to a browser.
    display = remote.Network(REMOTE)
    check("refuses a browser", refused("/status") == 403 and refused("/screen.png") == 403)
    check("answers over the network", display.status()["organization"] != "")
    check("gives its log over USB", "display: version" in console.log())
    picture(display, "06-remote")

    # The lists.
    display.tap(160, 90)
    picture(display, "07-incidents")
    display.swipe(160, 200, 160, 80)
    time.sleep(1)
    picture(display, "08-incidents-scrolled")
    display.tap(20, 20)
    time.sleep(0.5)
    display.tap(300, 20)
    picture(display, "09-settings")
    display.tap(20, 20)
    time.sleep(0.5)
    display.tap(160, 200)
    picture(display, "10-checks")
    display.tap(160, 70)
    time.sleep(1)
    picture(display, "11-check")
    display.tap(20, 20)
    time.sleep(0.5)
    display.tap(20, 20)
    time.sleep(16)  # just touched, the display shows a banner instead of the whole alert

    # A new incident, seen without asking.
    incident = api.call("POST", "/orgs/test/incidents", {"title": "Payments refused", "severity": "critical"})
    until("shows a new incident", lambda: display.status()["openIncidents"] == incidents + 1, 5)
    until("plays the sound", lambda: "red sound at 50%" in display.log(), 5)
    until("raises the brightness", lambda: "brightness 100%" in display.log(), 5)
    time.sleep(1)
    alert = picture(display, "12-alert")
    display.tap(80, 210)
    check("dismisses the alert", picture(display, "13-dismissed") != alert)
    api.call("POST", f"/orgs/test/incidents/{incident['uid']}/resolve", {})
    until("forgets a resolved incident", lambda: display.status()["openIncidents"] == incidents, 5)

    # What was set up survives a power cut.
    console.ask("restart", lambda line: "Calling app_main" in line)
    time.sleep(3)
    until("is live again after a restart", lambda: console.status()["link"] == "live")
    tokens = api.call("GET", "/auth/tokens")["data"]
    token = max((t for t in tokens if t.get("name") == "SolidPing display"), key=lambda token: token["createdAt"])
    api.call("DELETE", f"/auth/tokens/{token['uid']}")
    incident = api.call("POST", "/orgs/test/incidents", {"title": "Not for this display", "severity": "minor"})
    until("knows that its access was revoked", lambda: console.status()["accessLost"], 5)
    api.call("POST", f"/orgs/test/incidents/{incident['uid']}/resolve", {})
    picture(console, "14-revoked")
    print(json.dumps(console.status()))


if __name__ == "__main__":
    main()
