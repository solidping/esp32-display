# AGENTS.md

Agent instructions for every coding agent. `CLAUDE.md` is a one-line `@AGENTS.md` stub: edit this file.

Firmware (C, ESP-IDF, LVGL) of a status display for SolidPing (`../solidping`). What it does and how to use it: `README.md`.

## Layout

- `ui/`: the interface. Plain C and LVGL, no ESP-IDF: it also builds on a computer (`sim/`). It reaches the board only
  through `ui/plat.h`. `docs/ui.md` is its spec: change both together.
- `main/`: the board, the network and the server. `board.c` (fnk0104) and `board_c6lcd147.c` hold what is specific to a board, `board_qemu.c` and
  `wifi_qemu.c` replace it in the emulator. `portal.c` serves the setup page (`portal.html`) to a phone. `link.c` keeps the connection to the server.
- A board is `boards/<id>.defaults`, over `sdkconfig.defaults` and `sdkconfig.defaults.<chip>`. `DISPLAY_SMALL` (`UI_SMALL` in `ui/`) is for the
  boards of 172x320 without touch nor external memory: `ui/small.c` replaces the pages of `monitor.c`, `settings.c`, `setup.c` and
  `report.c`, and what both share is in `ui/summary.c`. `ui/ui.c` and `ui/alert.c` serve both.
- `sim/`: the interface with made-up data, for `make screens` and for a web page.

## Rules

- The task of the interface holds the state lock while LVGL runs: a `plat_*` call never blocks.
- The WebSocket only says that something changed: refetch over REST. Never green without a live connection.
- Never log a Wi-Fi password or a token.
- Never break `main/update.c`, the partition table or the signature format: a display that cannot update needs USB.
- `main/remote.c` has no authentication: it is only in a test build (`TEST=1`), never in a release, in CI's `firmware-fnk0104` or on by default.
- The setup hotspot is open: `main/portal.c` answers only on it, wants the header of its own page, and never gives the saved password.
- The application of c6lcd147 must fit 0x1f0000 bytes, and its memory holds Wi-Fi, TLS and LVGL at once: no large buffer, check the free size that `make build` prints.
- Never copy code from Freenove's repository: its license (CC BY-NC-SA) does not allow it here.
- Fonts hold a limited set of characters: `scripts/fonts.sh` makes them.
- Renovate reads the `# renovate:` comments of the `Makefile`: keep each one right above its version. Its ESP-IDF and LVGL PRs are never
  merged automatically: try them on a real display first.
- Every text of the interface is in `ui/strings.def`, in every language. The number of a language is saved: a new one goes at the end of `language_t`.
- Never name a real company: use `acme`. PR titles are conventional commits.

## Commands

- `make build`, `make screens` (look at the PNG of every screen you change), `make test-unit`, `make test`. Need Docker, except `screens` and `test-unit`.
- `test/small.py` runs the interface of the small displays in QEMU, on an ESP32-S3 without external memory: QEMU has no ESP32-C6.
- `make build BOARD=qemu && test/qemu.sh`, then `scripts/remote.py` (console: port 8073, network: `http://127.0.0.1:8072`) to drive the emulator by hand.
- Releasing: merge the `chore(release): vX.Y.Z` PR of release-please. The version is then a pre-release, installed from <https://esp32-display.solidping.io>. Once it works on a real display of each model, `gh workflow run site.yml -f release=vX.Y.Z` releases it: every display in use installs it within a day by default. Never set the version by hand, and never remove the pre-release mark by hand: the site would not follow.
