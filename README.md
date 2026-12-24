# SolidPing display

Firmware that turns a small touch screen into a status display for [SolidPing](https://github.com/solidping/solidping):
open incidents and failing checks, live, with a sound when something breaks.

| | | |
|---|---|---|
| ![All clear](docs/screens/overview-clear.png) | ![Open incidents](docs/screens/overview-incident.png) | ![A new incident](docs/screens/alert.png) |
| ![The list of incidents](docs/screens/incidents.png) | ![The list of checks](docs/screens/checks.png) | ![Settings](docs/screens/settings.png) |

Status: prototype. It runs in an emulator against a real SolidPing server. **It has not run on the board yet**: the
direction of the touch, the colours, the sound and the LED are still to be checked there.

- The number of open incidents and of failing checks, a list of each, and the details of every line.
- Live over a permanent WebSocket. The screen says so when it is not live, and never shows green without proof.
- A new incident takes the whole screen and plays a sound, with its own volume in the settings.
- Two brightness levels: normal, and while an incident is open.
- Remote access, off by default: the live screen in a browser, with clicks sent as touches.

## Board

[Freenove ESP32-S3 Display 2.8"](https://github.com/Freenove/Freenove_ESP32_S3_Display), the version with touch
(FNK0104B). A speaker must be plugged into its speaker connector to hear anything.

## Flash

Take `solidping-display-fnk0104.bin` from the last release, or build it with `make build` (only needs Docker), then:

- from a browser (Chrome or Edge): open [esptool-js](https://espressif.github.io/esptool-js/), connect, and flash the
  file at address `0x0`. This erases the settings of the display.
- from a terminal, with [uv](https://docs.astral.sh/uv/), keeping the settings:
  `scripts/flash.sh /dev/cu.usbmodem1101 dist/solidping-display-fnk0104.bin`

If the board is not found, hold its BOOT button while plugging it in.

## Set it up

On the screen: choose the Wi-Fi network, type its password, keep `https://solidping.io` or type the address of your
own server. The display then shows a QR code: open it on a phone, check the code and approve. Choose "No expiration"
there, otherwise the display asks again after 90 days.

It only reads. Its access can be revoked from SolidPing, among the API tokens. Tested with SolidPing 0.78.

## Look at it from somewhere else

Settings, Remote access: switch it on, then open the address it shows and type the code. The connection is plain HTTP,
for a local network only: a password typed there can be read by others on that network.

From a terminal, over the network or over USB:

```bash
scripts/remote.py http://192.168.1.42 482913 shot screen.png tap 100 60 wait 1 shot details.png
scripts/remote.py /dev/cu.usbmodem1101 status
```

The USB console has no code: whoever holds the cable holds the display.

## Develop

| Command | |
|---|---|
| `make build` | The firmware, in `dist/` |
| `make screens` | Every screen as a PNG in `build-host/screens/`, drawn on the computer by the code of the display |
| `make test` | Unit tests, then the firmware in QEMU against a real SolidPing server, driven by touches |

What each screen shows and why: [docs/ui.md](docs/ui.md).

## License

[AGPL-3.0](LICENSE). The font is [Inter](https://rsms.me/inter/) (OFL), the icons are [Lucide](https://lucide.dev) (ISC).
