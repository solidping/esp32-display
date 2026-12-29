# Report a problem from the display

## Problem

When something looks wrong on a display, the only way to show it is a photo, or a computer plugged into its USB port.
SolidPing already takes bug reports with a screenshot (dashboard, Android agent): `POST /api/mgmt/report` stores the
picture and opens an issue in the repository the server is configured with. The display should use it.

## Proposal

Hold two fingers on the screen for 2 seconds. The display shows the picture it took and four reasons. Touching a reason
sends the report. Nothing else is asked: no text to type.

### 1. The gesture

- Two fingers down for 2 s, anywhere. Not five quick touches: each touch also acts on the page (the first one already
  leaves it), and typing a password is a series of quick touches.
- The picture is the one on screen **when the second finger is seen**, before the page can change.
- From then on LVGL sees no finger until all are lifted, so nothing under them is clicked. A slider or a list that moved
  under the first finger may keep its new position.
- `touch_read` already reads the number of points, and ignores it: `board_touch` returns it. The hold is measured in
  `main/screen.c`, in the task of the interface, which holds the lock.
- An alert on screen is closed, as by `Dismiss`, before the report page opens.
- Ignored on `PAGE_PASSWORD` and `PAGE_APPROVE` (a password, a code that gives access), `PAGE_INSTALLING`, and the
  report page itself.
- Checked on the real board on 2026-12-29: the FT6336U reported two points without a gap during three holds of 7.9, 6.8 and
  12.7 s. The second finger was seen up to 165 ms after the first, and lifting them can pass through one point for a reading:
  the hold is counted from the second finger, and LVGL must not take that last finger for a touch.

### 2. The page

New `PAGE_REPORT`, opened over the current page. Back returns to it and drops the report.

| Element | Box | Content |
|---|---|---|
| Header | 0,0,320,40 | back, `Report a problem` |
| Picture | 8,48,160,120 | the picture at half size, 1 px `line` border |
| Note | 8,176,160,54 `sm` `muted` wrap | `Sends this picture, the status and the log.` |
| Reasons | 176,48 / 95 / 142 / 189, 136 x 44, `md` | `Looks wrong`, `Wrong data`, `Not responding`, `Other` |

- The reasons ignore touches for the first 600 ms, like the buttons of an alert.
- A new incident shows a banner over this page, not a full alert. Without a touch for 120 s, the report is dropped.
- After a reason: the message screen (`docs/ui.md` 5.7) with a spinner, `Sending the report`, then one of:

| Case | Title | Text |
|---|---|---|
| 201 | `Report sent` | `Thank you.` |
| No Wi-Fi, no server, HTTP 5xx | `Not sent yet` | `The display sends it when the server answers again.` |
| 404: the server does not take reports | `Not available` | `This SolidPing server does not take reports.` |
| 429 or 413 | `Not sent` | `The server takes no more reports for now. Try again later.` |
| Anything else | `Not sent` | `The server refused the report.` |

One button, `Close`, returns to the page before the report.

### 3. What is sent

`POST {server}/api/mgmt/report`, `multipart/form-data`:

| Field | Value |
|---|---|
| `url` | `esp32-display://{page}`, for example `esp32-display://incidents` |
| `comment` | `Display: looks wrong ({page})`, the title of the issue |
| `org` | slug of the organization, left out when not signed in |
| `context` | JSON, below |
| `screenshot` | `screen.png`, `image/png`, 320x240 |

`context`:

- `userAgent`: `SolidPing display {version} ({board})`
- `build`: the version. `viewport`: `320x240`. `platform`: `ESP32-S3`.
- `recentErrors`: the status (`status_json`) as the first line, then the last 100 lines of the log. The server renders it
  as a block of code. `approvalCode` and `network` (name of the Wi-Fi) are taken out of the status.

With `Authorization: Bearer {token}` when the display is signed in: the report is then in the name of the person who
approved it, and does not count in the hourly limit of anonymous reports. The slug must go with it: without `org`, the
server files the report under its first organization.

The token goes to the configured server only: no redirect is followed, as in `main/api.c`.

### 4. Sending

- New `main/report.c`: the body is built in the external memory (PNG about 232 KB, not compressed, plus the text), then
  sent by a task of its own with its own `api_t`, so that live updates go on.
- `api_request` sends a string: it gets a variant for a body with a length and a content type.
- One report at a time. The one that could not be sent stays in memory, is tried again each time the connection to the
  server comes back, and is lost on a restart. A new report replaces it. Signing out drops it.
- `plat.h`: `plat_report(reason)`, which does not wait, and a step in the store for its result.

### 5. Tests and documentation

- Console: `report` opens the page as the gesture does, and `scripts/remote.py` gets the command. The emulator has one finger.
- `test/unit.c`: the text parts of the body, with quotes, line breaks and cut UTF-8 characters in the log.
- `test/e2e.py`: a report arrives, with its picture (`GET /api/v1/orgs/test/files`), and a report made while the server is
  away arrives once it is back. The test server needs `SP_APP_GITHUB_ISSUES_TOKEN` and `SP_APP_GITHUB_REPO` to take
  reports: made-up values, and `--add-host api.github.com:127.0.0.1` so that it never calls GitHub.
- `make screens`: the report page and `Report sent`.
- `docs/ui.md` (gesture, page, alert rule) and `README.md` (how to report, what is sent).

## Decisions

- **A touch on a reason sends.** No separate `Send` button: the picture is visible beside the reasons, and back cancels.
- **No typed message.** The keys are 5.8 x 7.2 mm and have no accents. Details can be added to the issue.
- **No server change.** The Android agent already sends reports of the same shape.
- **The picture is not blurred.** It can show names of checks, addresses in an error message, the name of the Wi-Fi. The
  person sees it before sending. On solidping.io the issue goes to a private repository, but the link of the picture in
  it works without signing in, until the server deletes the picture (90 days by default).
- **A self-hosted server** takes reports only when its operator configured a repository, and they go there.

## Out of scope

Typed text, drawing on the picture, reports that survive a restart, reports sent without a person asking (crashes).

## Acceptance criteria

- [ ] On the real board, two fingers held for 2 s open the page from the overview, a list, the details, the settings and
      an alert, with the picture of what was on screen before, and nothing is clicked.
- [ ] Typing quickly, scrolling and moving a slider with one finger never open it.
- [ ] It does not open on the password and access approval pages.
- [ ] A reason creates an issue with the picture, the page, the version, the status and the log, in the name of the person
      who approved the display. A display that is not signed in can report too.
- [ ] No token, Wi-Fi password, Wi-Fi name field or approval code in the text of the report.
- [ ] A report made while the server is unreachable is sent when it is back.
- [ ] A server that does not take reports gives a clear message.
- [ ] Live updates and alerts go on while a report is sent.
- [ ] `make test`, `make screens` and `make build` pass, and `docs/ui.md` and `README.md` are up to date.
