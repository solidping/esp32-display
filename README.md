# SolidPing display

Firmware that turns a small screen into a status display for [SolidPing](https://github.com/solidping/solidping):
open incidents and failing checks, live, with a sound when something breaks.

| | | |
|---|---|---|
| ![All clear](docs/screens/overview-clear.png) | ![Open incidents](docs/screens/overview-incident.png) | ![A new incident](docs/screens/alert.png) |
| ![The list of incidents](docs/screens/incidents.png) | ![The list of checks](docs/screens/checks.png) | ![Settings](docs/screens/settings.png) |
| ![An update](docs/screens/updating.png) | ![The languages](docs/screens/language.png) | ![Open incidents, in French](docs/screens/overview-incident-fr.png) |

Status: prototype. It runs in an emulator against a real SolidPing server. It also starts on the
real board, where the colours, the sound and the LED are still to be checked.

- The number of open incidents and of failing checks, a list of each, and the details of every line.
- Live over a permanent WebSocket. The screen says so when it is not live, and never shows green without proof.
- After a minute without news from the server, it plays a sound, takes the brightness of an incident, and the message and
  the light behind the display turn yellow. After 3 minutes, both turn violet.
  A setting also shows the seconds since the server was last heard, all the time.
- A new incident takes the whole screen and plays a sound, with its own volume in the settings.
- It plays the SolidPing signature when it is switched on, not after an update.
- It updates itself, and shows it with a light that flashes in three colours.
- Two brightness levels: normal, and while an incident is open or the connection is lost.
- In English, French, German, Spanish, Italian, Portuguese (Brazil), Polish or Dutch ([pictures](docs/screens/languages.png)).
- Something looks wrong? Hold two fingers on the screen to report it, with a picture.

## Boards

### Freenove ESP32-S3 Display 2.8"

[Freenove ESP32-S3 Display 2.8"](https://github.com/Freenove/Freenove_ESP32_S3_Display), the version with touch
(FNK0104B), for example [on Amazon](https://www.amazon.com/dp/B0FSQF6FKN). A plain ESP32 board that looks the same
does not work: the firmware needs the ESP32-S3. A speaker must be plugged into its speaker connector to hear anything.

### Waveshare ESP32-C6-LCD-1.47

| | | |
|---|---|---|
| ![All clear](docs/screens/small/overview-clear.png) | ![Open incidents](docs/screens/small/overview-incidents.png) | ![A new incident](docs/screens/small/alert.png) |
| ![Failing checks](docs/screens/small/checks.png) | ![The setup](docs/screens/small/setup-hotspot.png) | ![The approval](docs/screens/small/approve.png) |

[A smaller screen](https://www.waveshare.com/wiki/ESP32-C6-LCD-1.47) (1.47", 172x320) with an RGB light, no touch, no speaker,
4 MB of flash and no external memory, for example [on Amazon](https://www.amazon.com/dp/B0DS9VSD9W). The version with
touch is another board, which this firmware does not support. It has not run on a real board yet: the colours,
the light and the way up are still to be checked.

- Its BOOT button is the only control: a press closes an alert or shows the next page (overview, open incidents, checks,
  about), and holding it for 5 seconds opens the setup.
- It is set up from a phone, on a page that it serves itself, in English.
- It makes no sound, reports no problem with a picture, and shows the first 6 lines of a list, then how many there are.

## Flash

- From a browser (Chrome or Edge): open <https://esp32-display.solidping.io> and select Install. When the next version is
  being tested, the page offers it too.
- From a terminal, with [uv](https://docs.astral.sh/uv/): take `solidping-display-fnk0104.bin` (or `-c6lcd147.bin`) from the last release, or
  build it with `make build` or `make build BOARD=c6lcd147` (only needs Docker), then
  `scripts/flash.sh /dev/cu.usbmodem1101 dist/solidping-display-fnk0104.bin`. The settings are kept.

If the board is not found, hold its BOOT button while plugging it in.

## Set it up

On the Waveshare board: scan the QR code of the screen with your phone, which joins the open Wi-Fi network of the display
(`SolidPing-XXXX`). A page opens, or go to `http://192.168.71.1`: choose your network, type its password and save. The network
of the display closes by itself. To change something later, hold the BOOT button for 5 seconds: the page also has the language, the
brightness, the updates, and turns the picture upside down. The rest is as below, from the approval on.

On the screen of the Freenove board: choose the language (Settings, Language changes it later) and the Wi-Fi network, type its password, keep `https://solidping.io` or type the address of your
own server. The display then shows a QR code: open it on a phone, check the code and approve. Choose "No expiration"
there, otherwise the display asks again after 90 days.

On the Wi-Fi network it is called `solidping-display-fnk0104-xxxx` or `solidping-display-c6lcd147-xxxx`, where `xxxx` is the end of its MAC address: Settings, About (the last page of the Waveshare board)
shows the name to look for in the list of your router. A router that already knows the display may keep the old name until it
joins again, or until you rename it there.

It only reads. Its access can be revoked from SolidPing, among the API tokens. Tested with SolidPing 0.78.

## Report a problem

Only on the Freenove board.

![Report a problem](docs/screens/report.png)

Hold two fingers on the screen for 2 seconds, then touch what is wrong. Nothing to type. It does not work on the
screens that show a password or the code that approves the display.

This sends to your SolidPing server, which opens an issue in the repository it is configured with:

- the picture of the screen, as you see it on the report page. It can show names of checks, addresses in an error
  message and the name of the Wi-Fi. On solidping.io the issue is private, but the link of the picture in it works
  without signing in until the server deletes the picture (90 days by default);
- the status of the display (version, memory, server, organization, address on the network...), without the approval
  code nor the Wi-Fi name field;
- the last 100 lines of its log, where the system can name the Wi-Fi network. Never a password nor a token.

When the display is signed in, the report is in the name of the person who approved it. A self-hosted server takes
reports only when its operator configured a repository (`SP_APP_GITHUB_ISSUES_TOKEN` and `SP_APP_GITHUB_REPO`), and
they go there. A report that cannot be sent is kept and sent when the server answers again, unless the display
restarts first.

## Updates

Five minutes after its start, then every day or as often as you choose, the display looks for a new release on
<https://esp32-display.solidping.io>. It installs it when nobody has touched the screen for a minute, in its second
application slot, and restarts. The screen shows the progress, and the light behind the display goes blue, cyan, white.
The display keeps a new version once it ran for 10 minutes without a restart and could look for updates itself. When it
restarts before, or cannot look within 20 minutes, it goes back to the previous version, tries the new one once more,
then waits for the next release.

Settings, Updates (the setup page of the Waveshare board) sets how often: every hour, 6, 12, 24, 48 or 96 hours, up to a quarter longer so that all displays do not
ask at the same time, or only when you ask. "Update now" looks at once. Updates are signed (Ed25519): the display refuses
a file that the release key did not sign, for its model and its version.

### Test versions

A new version is first a pre-release on GitHub, which only the displays with Settings, Updates, "Test versions" on
install. Once it is tested, it becomes a release, with the same file. A display that got it early keeps it. When you turn
test versions off, the display stays on its version until a newer release.

### Health reports

With "Health reports" (off by default, turned on with test versions, and you can turn it off again), the display says how
it does 5 minutes after its start, then every 4 hours, to <https://usage.solidping.io>
([install-pings](https://github.com/fclairamb/install-pings)). A report holds:

- a random number, created for the first report, to tell the displays apart
- the version, the model, and whether the display installs test versions
- why it started last, for how long it has run, and whether it is connected to its server
- how many times it crashed on this version, how many times it installed it, and the version that it gave up, if any
- the least free memory it had

It never holds the name of your network, an address, your server, an incident or a check.

## Develop

| Command | |
|---|---|
| `make build` | The firmware, in `dist/`. `BOARD=c6lcd147` for the Waveshare board |
| `make screens` | Every screen as a PNG in `build-host/screens/`, drawn on the computer by the code of the display. In every language, with an error for a text that does not fit |
| `make test` | Unit tests, then the firmware in QEMU against a real SolidPing server, driven by touches |

`scripts/remote.py` takes pictures of a display, touches it and opens its report page, for tests. Over USB it works with any display: whoever
holds the cable holds the display. Over the network it needs a test build, `make build TEST=1`, which anyone on the
network can see and touch: never leave one in use.

```bash
scripts/remote.py /dev/cu.usbmodem1101 shot screen.png tap 100 60 wait 1 shot details.png
scripts/remote.py http://192.168.1.42 status log
```

What each screen shows and why: [docs/ui.md](docs/ui.md). The texts are in `ui/strings.def`, one column for each language: corrections are welcome.

## License

[AGPL-3.0](LICENSE). The font is [Inter](https://rsms.me/inter/) (OFL), the icons are [Lucide](https://lucide.dev) (ISC).
