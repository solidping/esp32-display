# AGENTS.md

Agent instructions for every coding agent. `CLAUDE.md` is a one-line `@AGENTS.md` stub: edit this file.

Firmware (C, ESP-IDF, LVGL) of a status display for SolidPing (`../solidping`). What it does and how to use it: `README.md`.

## Layout

- `ui/`: the interface. Plain C and LVGL, no ESP-IDF: it also builds on a computer (`sim/`). It reaches the board only
  through `ui/plat.h`. `docs/ui.md` is its spec: change both together.
- `main/`: the board, the network and the server. `board.c` holds what is specific to the board, `board_qemu.c` and
  `wifi_qemu.c` replace it in the emulator. `link.c` keeps the connection to the server.
- `sim/`: the interface with made-up data, for `make screens` and for a web page.

## Rules

- The task of the interface holds the state lock while LVGL runs: a `plat_*` call never blocks.
- The WebSocket only says that something changed: refetch over REST. Never green without a live connection.
- Never log a Wi-Fi password, a token or the remote access code.
- Remote access is off by default and always asks for its code. The network never gets a command that the screen does not offer.
- Text from the server or the network goes through `textContent` in `main/remote.html`, never `innerHTML`.
- Never copy code from Freenove's repository: its license (CC BY-NC-SA) does not allow it here.
- Fonts hold a limited set of characters: `scripts/fonts.sh` makes them.
- Never name a real company: use `acme`. PR titles are conventional commits.

## Commands

- `make build`, `make screens` (look at the PNG of every screen you change), `make test-unit`, `make test`. Need Docker, except `screens` and `test-unit`.
- `make build BOARD=qemu && test/qemu.sh`, then `scripts/remote.py` to drive the emulator by hand.
- Releasing: merge the `chore(release): vX.Y.Z` PR of release-please. Never set the version by hand.
