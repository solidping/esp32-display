#!/usr/bin/env python3
"""The firmware of a small display in QEMU: no touch screen, no external memory. See small.sh.

Sets it up as the page of a phone does, then checks that what happens on the server shows on the display. What it draws is
checked by `make screens`.
"""

import json
import os
import re
import time
import urllib.error
import urllib.parse
import urllib.request

import e2e
from e2e import check, until

PORTAL = "http://127.0.0.1:8074"
SERVER = f"http://10.0.2.2:{os.environ.get('SOLIDPING_PORT', '4000')}"  # the computer, seen from QEMU
FREE_MIN = 120000  # QEMU has no radio, nor HTTPS: what is left here must hold them


def portal(path, body=None, headers=None):
    data = None if body is None else urllib.parse.urlencode(body).encode()
    request = urllib.request.Request(PORTAL + path, data, {"X-Setup": "1"} if headers is None else headers)
    try:
        with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(request, timeout=20) as answer:
            return answer.status, answer.read().decode()
    except urllib.error.HTTPError as error:
        return error.code, error.read().decode()


def state():
    return json.loads(portal("/api/status")[1])


def ended():
    return state()["phase"] in ("done", "error")


def main():
    e2e.CONSOLE = ("127.0.0.1", 8075)
    console = e2e.Console()
    try:
        steps(console, e2e.Api())
    except (SystemExit, OSError, TimeoutError):
        print(json.dumps(console.status()) + "\n" + console.log())
        raise


def steps(console, api):
    until("opens the setup on a new display", lambda: "portal: open: SolidPing-" in console.log(), 30)
    page = portal("/")
    check("gives the page", page[0] == 200 and "</html>" in page[1])
    check("lists the networks", [n["ssid"] for n in json.loads(portal("/api/networks")[1])["data"]]
          == ["acme-office", "acme-guest", "acme-corp"])
    setup = {"ssid": "acme-office", "password": "wrong horse", "serverUrl": SERVER, "language": 1, "brightness": 40}
    check("refuses another web page", portal("/api/setup", setup, {})[0] == 403)
    check("refuses an address that is not one", portal("/api/setup", {**setup, "serverUrl": "acme"})[1] == "invalidServerUrl")
    check("takes a setup", portal("/api/setup", setup)[0] == 202)
    until("tries it", ended)
    check("says that the password is wrong", state()["error"] == "wrongPassword")
    setup["password"] = "correct horse"
    check("takes another one", portal("/api/setup", setup)[0] == 202)
    until("joins the network and finds the server", ended)
    check("says so", state()["phase"] == "done")
    check("never logs a password", "horse" not in console.log())
    until("closes the setup", lambda: "portal: closed" in console.log())

    code = until("shows a code", lambda: console.status()["approvalCode"])
    api.call("POST", "/auth/device/consent", {"userCode": code, "org": "test", "approve": True, "expiresInDays": 0})
    until("is live", lambda: console.status()["link"] == "live")
    until("counts the open incidents", lambda: console.status()["openIncidents"] == api.open_incidents())
    incidents = api.open_incidents()
    incident = api.call("POST", "/orgs/test/incidents", {"title": "Payments refused", "severity": "critical"})
    until("shows a new incident", lambda: console.status()["openIncidents"] > incidents, 10)
    console.ask("press", lambda line: line.endswith("ok"))
    api.call("POST", f"/orgs/test/incidents/{incident['uid']}/resolve", {})
    until("forgets a resolved incident", lambda: console.status()["openIncidents"] == api.open_incidents(), 10)

    console.ask("hold", lambda line: line.endswith("ok"))
    until("opens the setup again", lambda: console.log().count("portal: open:") == 2)
    until("stays live meanwhile", lambda: console.status()["link"] == "live")
    check("does not give the password", not re.search("horse", portal("/api/status")[1]))
    kept = {"ssid": "acme-office", "password": "", "keepPassword": 1, "serverUrl": "http://acme.com"}
    check("keeps the password for the same server only", portal("/api/setup", kept)[1] == "invalidPassword")
    check("changes a setting without it", portal("/api/setup", {**kept, "serverUrl": SERVER, "brightness": 70})[0] == 202)
    until("does it", ended)
    check("saves it", state()["brightness"] == 70)
    until("closes it again", lambda: console.log().count("portal: closed") == 2)
    until("is live again", lambda: console.status()["link"] == "live", 60)

    console.ask("restart", lambda line: "Calling app_main" in line)
    time.sleep(3)
    until("is live after a restart, without the setup", lambda: console.status()["link"] == "live", 60)
    check("did not open it", "portal: open" not in console.log())
    status = console.status()
    print(json.dumps(status))
    check("has memory left", status["lowestInternal"] > FREE_MIN)


if __name__ == "__main__":
    main()
