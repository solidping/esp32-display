#!/usr/bin/env python3
"""The whole firmware in QEMU, against a real SolidPing server in test mode on localhost:4000 (SOLIDPING_PORT: another
port, the one the build was made for).

Goes through the setup by touching the screen, then checks that what happens on the server shows on the display.
The server must take reports (see run.sh). SOLIDPING_CONTAINER: the Docker container of the server, paused to see a
report made while it is away.

Leaves a picture of each step in build-qemu/screens/, and the log of the display when a step fails.
"""

import base64
import functools
import hashlib
import http.server
import json
import operator
import os
import re
import socket
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import remote  # noqa: E402

SERVER = f"http://localhost:{os.environ.get('SOLIDPING_PORT', '4000')}/api/v1"
CONTAINER = os.environ.get("SOLIDPING_CONTAINER")
CONSOLE = ("127.0.0.1", 8073)
REMOTE = "http://127.0.0.1:8072"
SCREENS = os.path.join(ROOT, "build-qemu", "screens")
SITE = os.path.join(ROOT, "build-qemu", "site")
# The private half of CONFIG_DISPLAY_UPDATE_KEY in boards/qemu.defaults, for nothing but this test.
UPDATE_KEY = f"""-----BEGIN PRIVATE KEY-----
{base64.b64encode(bytes.fromhex("302e020100300506032b657004220420") + bytes([1] * 32)).decode()}
-----END PRIVATE KEY-----"""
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

    def version(self):
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        with opener.open(SERVER.removesuffix("/v1") + "/mgmt/version", timeout=10) as answer:
            return json.loads(answer.read())["version"]

    def reports(self):
        """The pictures of the reports of the organization."""
        return [file for file in self.call("GET", "/orgs/test/files")["data"] if file["name"] == "screen.png"]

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


class Updates(http.server.SimpleHTTPRequestHandler):
    """The site of the updates, and the one that takes the health reports."""

    seconds = 0  # that a firmware takes
    is_down_after_firmware = False
    is_down = False
    looks = []
    health = []

    def __init__(self, *args):
        super().__init__(*args, directory=SITE)

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        check("reports its health to the right address", self.path == "/pings")
        Updates.health.append(json.loads(body))
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        if self.path.endswith(".json"):
            Updates.looks.append(self.path)
        if Updates.is_down:
            self.send_error(503)
            return
        super().do_GET()

    def copyfile(self, source, output):
        data = source.read()
        for i in range(0, len(data), 16384):
            output.write(data[i : i + 16384])
            time.sleep(Updates.seconds * 16384 / len(data))
        if self.path.endswith(".bin"):
            Updates.is_down = Updates.is_down_after_firmware

    def log_message(self, *args):
        pass


def publish(version, channel="alpha"):
    """The firmware under test with another version, published like a release. Without a channel, it is for the displays
    that take no test version."""
    with open(os.path.join(ROOT, "dist", "solidping-display-qemu.bin"), "rb") as file:
        flash = file.read()
    # At its end: a checksum (the XOR of its bytes), then the SHA-256 of all of it.
    app = bytearray(flash[0x20000:-32])
    before = app[0x30:0x50]
    after = version.encode().ljust(32, b"\0")
    app[0x30:0x50] = after
    app[-1] ^= functools.reduce(operator.xor, before + after)
    path = os.path.join(ROOT, "build-qemu", "published.bin")
    with open(path, "wb") as file:
        file.write(flash[:0x20000] + app + hashlib.sha256(app).digest())
    subprocess.run(
        ["node", os.path.join(ROOT, "scripts", "publish.mjs"), SITE, "qemu", path, channel],
        env={**os.environ, "UPDATE_KEY": UPDATE_KEY},
        check=True,
    )


def change(name, edit):
    path = os.path.join(SITE, "update", name)
    with open(path, "rb") as file:
        data = file.read()
    with open(path, "wb") as file:
        file.write(edit(data))


def updates(console):
    os.makedirs(SITE, exist_ok=True)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 4071), Updates)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    
    def update():
        console.ask("update", lambda line: line.endswith("ok"))

    # Read as they come: a restart loses the answer to a question.
    def says(what, text, command=""):
        try:
            console.ask(command, lambda line: text in line, 120)
        except TimeoutError:
            raise SystemExit(f"FAIL {what}") from None
        print(f"ok   {what}")

    def version():
        return console.status()["version"].removesuffix("-test")

    first = version()

    publish("90.0.1", "")
    change("qemu.json", lambda data: data.replace(b"90.0.1", b"90.0.4"))
    update()
    until("refuses an update that is not signed", lambda: "90.0.4 refused: wrong signature" in console.log())
    publish("90.0.1", "")
    change("qemu-90.0.1.bin", lambda data: data[:500000] + b"damaged" + data[500007:])
    update()
    until("refuses a damaged update", lambda: console.status()["updateResult"] == "not installed", 90)
    picture(console, "14-update-refused")
    check("still runs the same version", version() == first)
    check("only looks for released versions", set(Updates.looks) == {"/update/qemu.json"})
    check("reports nothing unless asked", not Updates.health)

    # The test versions, in Settings, Updates: the display opened it to say that the update failed.
    console.tap(160, 126)
    time.sleep(0.5)
    console.tap(160, 70)
    picture(console, "14-test-versions")
    check("takes test versions, and reports", console.status()["testVersions"] and console.status()["healthReports"])
    health = until("reports its health", lambda: Updates.health)[0]
    print(health)
    check("names itself by a random number", re.fullmatch(
        "[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}", health["installUid"]))
    check("says what it runs", health["version"] == first and health["context"] == {
        "board": "qemu", "channel": "alpha", "startReason": "power-on", "connected": True, "givenUp": ""})
    check("counts", health["metrics"]["uptimeSeconds"] > 60 and health["metrics"]["lowestFreeMemory"] > 10000
          and health["metrics"]["crashes"] == health["metrics"]["installs"] == 0)
    check("says nothing else", health.keys() == {"schemaVersion", "installUid", "date", "version", "context", "metrics"}
          and health["metrics"].keys() == {"uptimeSeconds", "crashes", "installs", "lowestFreeMemory"})

    publish("90.0.1")
    Updates.seconds = 12
    update()
    display = remote.Network(REMOTE)  # faster than the console
    until("receives an update", lambda: display.status()["updating"] and display.status()["updatePercent"] > 20, 90)
    pictures = {picture(display, f"15-updating-{i}") for i in range(4)}
    check("flashes", len(pictures) > 1)
    Updates.seconds = 0
    says("runs the new version, and keeps it", "version 90.0.1 works, it is kept")
    check("says its version", version() == "90.0.1")
    until("reports the new version once it is kept", lambda: Updates.health[-1]["version"] == "90.0.1")
    check("in the name of the same display", Updates.health[-1]["installUid"] == health["installUid"]
          and Updates.health[-1]["metrics"]["installs"] == 1)
    check("starts without a sound after an update", "start sound" not in console.log())
    until("is live after an update", lambda: console.status()["link"] == "live")
    update()
    until("has the latest version", lambda: console.status()["updateResult"] == "latest version")

    # One that cannot look for the next one.
    publish("90.0.2")
    Updates.is_down_after_firmware = True
    for time_ in ("first", "second"):
        Updates.is_down = False
        says(f"starts a version that does not work, for the {time_} time", "App version:      90.0.2", "update")
        says("goes back", "going back to the previous one")
        says("starts the one before", "App version:      90.0.1")
    Updates.is_down = Updates.is_down_after_firmware = False
    says("does not try it again", "90.0.2 did not work on this display", "update")
    until("says so", lambda: console.status()["updateResult"] == "not installed")
    until("reports the version it gave up", lambda: Updates.health[-1]["context"]["givenUp"] == "90.0.2")
    server.shutdown()


def report(console, name):
    """Opens the report page from the console, as two fingers do, and touches "Looks wrong"."""
    console.report()
    time.sleep(1)  # the reasons ignore touches for 600 ms
    picture(console, name)
    console.tap(244, 70)


def server_away(console, api):
    """A report made while the server does not answer arrives once it is back."""
    before = len(api.reports())
    subprocess.run(["docker", "pause", CONTAINER], check=True, stdout=subprocess.DEVNULL)
    try:
        report(console, "07-report-away-page")
        until("keeps a report it cannot send", lambda: console.status()["report"] == "waiting", 30)
        picture(console, "07-report-waiting")
        until("notices that the server is away", lambda: console.status()["link"] != "live", 60)
    finally:
        subprocess.run(["docker", "unpause", CONTAINER], check=True, stdout=subprocess.DEVNULL)
    until("sends it once the server is back", lambda: console.status()["report"] == "sent", 100)
    check("the server has it", len(api.reports()) > before)
    picture(console, "07-report-arrived")
    console.tap(160, 210)  # Close
    time.sleep(0.5)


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
        log = json.dumps(console.status()) + "\n" + console.log()
        print(log)
        with open(os.path.join(SCREENS, "failed.txt"), "w") as file:
            file.write(log)
        raise


def steps(console, api):
    time.sleep(6)

    # Host name, option 12 of DHCP: the number, the length, the text.
    name = console.status()["name"].encode()
    with open(os.path.join(ROOT, "build-qemu", "network.pcap"), "rb") as file:
        check("gives its own name to the router",
              re.fullmatch(rb"solidping-display-qemu-[0-9a-f]{4}", name) and bytes([12, len(name)]) + name in file.read())

    check("plays the signature when it is switched on", console.log().count("start sound at 50%") == 1)

    # Setup, touched through the USB console.
    language = picture(console, "00-language")
    console.tap(100, 114)  # French
    until("asks for the network once the language is chosen", lambda: console.shot() != language)
    time.sleep(3)  # it looks for the networks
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
    report(console, "03-report-signed-out")
    until("sends a report without being signed in", lambda: console.status()["report"] == "sent")
    console.tap(160, 210)  # Close
    time.sleep(0.5)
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

    # A report of a problem.
    before = {file["uid"] for file in api.reports()}
    report(display, "06-report")
    # The files, not the status of the display: it still says "sent" for the report before this one.
    sent = until("sends a report", lambda: [file for file in api.reports() if file["uid"] not in before])
    until("says so", lambda: display.status()["report"] == "sent")
    picture(display, "06-report-sent")
    check("it arrives with its picture", len(sent) == 1 and sent[0]["mimeType"] == "image/png" and sent[0]["size"] > 200000)
    check("in the name of who approved the display", sent[0].get("createdBy"))
    check("says so in the log without the token", "report: sent" in display.log() and "Bearer" not in display.log())
    display.tap(160, 210)  # Close
    time.sleep(0.5)
    if CONTAINER:
        server_away(console, api)
    else:
        print("skip a report while the server is away: no SOLIDPING_CONTAINER")

    # The lists.
    display.tap(160, 90)
    picture(display, "07-incidents")
    display.swipe(160, 200, 160, 80)
    time.sleep(1)
    picture(display, "08-incidents-scrolled")
    display.tap(20, 20)
    time.sleep(0.5)
    display.tap(300, 20)
    settings = picture(display, "09-settings")

    # The frequency of the updates, in Settings, Updates.
    check("looks for updates every day by default", display.status()["updateEveryHours"] == 24)
    for _ in range(2):
        display.swipe(160, 230, 160, 20)
        time.sleep(1)
    display.tap(160, 154)
    time.sleep(0.5)
    display.tap(160, 74)
    time.sleep(0.5)
    picture(display, "09-update-frequency")
    display.tap(160, 174)
    until("looks for updates every 12 hours", lambda: display.status()["updateEveryHours"] == 12)
    time.sleep(0.5)
    display.tap(20, 20)
    time.sleep(0.5)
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

    # A new incident, seen without asking. The checks of the server open and resolve incidents of their own: count again.
    until("agrees with the server", lambda: display.status()["openIncidents"] == api.open_incidents(), 30)
    incidents = api.open_incidents()
    incident = api.call("POST", "/orgs/test/incidents", {"title": "Payments refused", "severity": "critical"})
    until("shows a new incident", lambda: display.status()["openIncidents"] > incidents, 5)
    until("plays the sound", lambda: "red sound at 50%" in display.log(), 5)
    until("raises the brightness", lambda: "brightness 100%" in display.log(), 5)
    time.sleep(1)
    alert = picture(display, "12-alert")
    display.tap(80, 210)
    check("dismisses the alert", picture(display, "13-dismissed") != alert)
    api.call("POST", f"/orgs/test/incidents/{incident['uid']}/resolve", {})
    until("forgets a resolved incident", lambda: display.status()["openIncidents"] == api.open_incidents(), 5)

    updates(console)

    # What was set up survives a power cut.
    console.ask("restart", lambda line: "Calling app_main" in line)
    time.sleep(3)
    until("is live again after a restart", lambda: console.status()["link"] == "live")
    check("keeps the frequency of the updates", console.status()["updateEveryHours"] == 12)
    server_version = api.version()
    check("knows the version of the server after a restart", console.status()["serverVersion"] == server_version)
    console.tap(300, 20)
    until("still speaks the language that was chosen", lambda: console.shot() == settings)
    console.tap(20, 20)
    tokens = api.call("GET", "/auth/tokens")["data"]
    token = max((t for t in tokens if t.get("name") == "SolidPing display"), key=lambda token: token["createdAt"])
    api.call("DELETE", f"/auth/tokens/{token['uid']}")
    incident = api.call("POST", "/orgs/test/incidents", {"title": "Not for this display", "severity": "minor"})
    until("knows that its access was revoked", lambda: console.status()["accessLost"], 5)
    api.call("POST", f"/orgs/test/incidents/{incident['uid']}/resolve", {})
    picture(console, "16-revoked")
    print(json.dumps(console.status()))


if __name__ == "__main__":
    main()
