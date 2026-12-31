# SolidPing display: UI spec
320x240 landscape (the displays without touch: section 9), RGB565, LVGL 9.6, single touch (a second finger only reports a problem, 5.8). Coordinates are absolute `x, y, w, h` in px unless marked "rel" (relative to the parent). Text sits in a box: align it vertically to the **middle** of the box height. Every width below was measured with Inter, and the main screens were drawn once at 1:1.

## 1. Principles
1. **Three distances.** 3 m: a number, its colour, its icon. 1.5 m: which check. 40 cm: everything else.
2. **One solid colour block means one thing:** an open incident nobody has acknowledged. All other states use a tint or a neutral panel.
3. **Green needs proof.** Green shows only while the server is being heard. Blind = grey and yellow, then violet, never green.
4. **Colour never works alone:** each status also has an icon and a word.
5. **Positions do not move.** Incidents are always above (or left of) failing checks.
6. **Read-only.** "Dismiss" closes an alert on this screen, nothing else.
7. **Cheap redraws.** No screen transitions (`LV_SCR_LOAD_ANIM_NONE`), no gradients, no shadows. Update a label only when its text changes.

## 2. Navigation
```
Overview ─ tap incidents panel ─> Open incidents ─ tap row ─> Incident #42
         ─ tap failing panel ───> Failing checks ─ tap row ─> Check
         ─ tap silent panel ────> Not reporting ── tap row ─> Check   (only one: straight to Check)
         ─ tap gear ────────────> Settings ─> Sound | Brightness | Language | Wi-Fi | SolidPing | Updates | About
Alert (over anything) ─ Details ─> Incident #43     (back from there: Overview)
                      ─ View all > Open incidents   (back from there: Overview)
Two fingers for 2 s (from almost anywhere) ─> Report a problem ─ reason ─> what became of it ─> back where it was
Setup: Language > Choose a network > Password > Connecting > Server > Approve access > Overview
```

- Back: chevron at top left, hit area 0,0,56,44. It returns one level. No swipe gesture.
- Idle: after **120 s** without a touch, every screen returns to the overview, except setup. A report (5.8) is dropped after the same 120 s, also in setup. A field being typed in Settings (Wi-Fi, server) waits 300 s, then is dropped. Remote touches count as touches.
- The all-clear hero is not tappable. Its two tiles are.

## 3. Tokens
### Colours
From the dashboard's `.dark` block. Use the **Code** column: these values lose nothing when LVGL truncates to RGB565 (the raw ones shift, and the background loses all its red).

| Token | Raw | Code | Role |
|---|---|---|---|
| `bg` | #060A13 | **#080810** | Screen |
| `panel` | #141C2A | **#101C29** | Cards, rows (dashboard `--secondary`: `--card` is invisible on this LCD) |
| `line` | #1F293A | **#212839** | Separators, function keys |
| `input` | #2A354A | **#29344A** | Text field, keys, slider track, pressed panel |
| `fg` | #EDF2F9 | **#EFF3F7** | Main text |
| `muted` | #92A0B1 | **#94A2B5** | Secondary text, idle icons (6.6:1 on panel) |
| `primary` | #57A8FF | **#5AAAFF** | Slider, focus border |
| `primary_fill` | #2867E4 | **#2965E7** | Main button, switch on (white text) |
| `down` | #F14D4C | **#EF4D4A** | Down: icon, number, word |
| `down_fill` | err 80% | **#C64142** | Solid incident block (white text, 5.0:1) |
| `down_tint` | err 20% | **#311821** | Quiet incident or failing panel |
| `degraded` | #FD8537 | **#FF8639** | Degraded; also the solid block (`bg` text, 8.3:1) |
| `degraded_tint` | 20% | **#392418** | Quiet version |
| `warn` | #F5C761 | **#F7C763** | Warning, validating, "not live" text and icon |
| `warn_tint` | 20% | **#312C10** | "Not live" strip |
| `lost` | | **#B58AFF** | Connection lost: text and icon |
| `lost_tint` | | **#211442** | Connection lost: bar, hero and strip |
| `ok` | #45BA50 | **#42BA52** | Up, all clear, live dot |
| `ok_tint` | 14% | **#102418** | All-clear hero |
| `white` | | **#FFFFFF** | Text on `down_fill` and `primary_fill`, QR background |
| logo | #F9296B | bitmap only | Boot and About only. Never on the overview, where it would read as red |

"No data" uses `warn`, with the clock icon. The dashboard shows it in grey, but from 3 m grey reads as "nothing to see".

### Type (Inter)
| Style | px / weight | Box h | Use |
|---|---|---|---|
| `num` | 72 Bold, glyphs `0-9k+` | 56 | The two counts |
| `xl` | 28 SemiBold | 34 | Hero words, alert name, codes |
| `lg` | 20 SemiBold | 24 | Titles, names, keys |
| `md` | 16 Medium | 20 | Body, row names, buttons |
| `sm` | 14 Medium | 18 | Secondary lines. Nothing smaller |

Extra glyphs: `· … – “ ” „ • €`, and the accented letters of Latin languages. Set the 20 px icon font as fallback of `lg` (needed by the keyboard). In user data, drop emoji and variation selectors and replace any other missing glyph with `?`.

### Shape
Screen margin 8, gap between cards 4 (lists) or 8 (overview), card padding 12. Radius: cards and buttons 8, keys and fields 6. Pressed: background `input`, on solid blocks 80% opacity. Panels have no border unless stated.

### Icons (Lucide, `lucide.ttf` of the npm package `lucide-static` has them all)
Two sizes: **20** (all) and **64** (`circle-check circle-dashed clock wifi-off cloud-off key-round circle-x log-out`).

| Meaning | Icon | Meaning | Icon |
|---|---|---|---|
| Down | `circle-x` | Up, resolved | `circle-check` |
| Degraded | `triangle-alert` | Warning | `circle-alert` |
| Validating, no checks | `circle-dashed` | No data | `clock` |
| SLO burn | `flame` | Declared by a person | `megaphone` |
| Acknowledged | `check-check` | New incident | `bell-ring` |
| No Wi-Fi | `wifi-off` | Server unreachable | `cloud-off` |
| Not signed in | `key-round` | Show password | `eye` (`eye-off` = hide) |
| Sound (settings row), sound off | `volume-2`, `volume-x` | Brightness | `sun` |
| Settings, About | `settings`, `info` | Server | `server` |
| Back, open, close | `chevron-left`, `chevron-right`, `x` | Rescan | `refresh-cw` |
| Wi-Fi strength | `wifi` ≥ -60 dBm, `wifi-high` ≥ -70, `wifi-low` ≥ -80, `wifi-zero` | Protected | `lock` |
| Shift, erase | `arrow-big-up`, `delete` | Sign out | `log-out` |
| Language | `languages` | The current one | `check` |

## 4. Shared rules
**Tone.** Red: incident of kind `check`, or severity critical/major; check `down`. Orange: kind `degraded` or `slo_burn`, or severity minor; check `degraded`. A group takes its worst tone.

**Words.** Incident: `Down`, `Degraded`, `SLO burn`; declared: `Critical`, `Major`, `Minor`. Check: `Down`, `Degraded`, `Validating`, `Warning`, `No data`.

**Name of an incident:** `checkName`, otherwise `title`.

**Durations:** `<1 min`, `12 min`, `3 h 5 min`, `2 d 4 h`, and from 14 days `16 d`. No seconds, except for the last contact (5.1). Recompute every 15 s. Add "ago" only where written here.

**Counts:** 0-999 as is, then `1k+` … `9k+`. Singular when 1: `open incident`, `failing check`.

**Failing** = enabled checks down + degraded. Validating, warning and no data are never in that number: they appear as a short note on the overview and in a second section of the checks list. **Silent** = no data: nothing measures the check any more, which does not say that the service is down. Alone, they get their own panel on the overview (state D). Disabled and pending checks never appear.

**Order.** Incidents: not acknowledged first, then newest first. Checks: down, degraded, most recent change first; then no data, validating, warning.

**Truncation:** `LV_LABEL_LONG_MODE_DOTS` with a fixed height of one line, unless "wrap" is written.

**Header** (all screens but the overview, alert and messages): 0,0,320,40. Back icon 14,10,20,20. Title `lg` `fg` 44,8,216,24. Optional right text `lg` `muted`, right edge at 312. Content starts at y 44 and is 196 high.

**Languages.** English, French, German, Spanish, Italian, Portuguese (Brazil), Polish and Dutch: those of the dashboard that the fonts can write. This spec quotes the English texts.
- Every text of the interface is in `ui/strings.def`, one column for each language, with the words of the dashboard where they fit. What comes from the server (names, regions, reasons, messages, types) is shown as it is, and a report is always in English.
- Plurals have up to three forms (one, few, many). Zero is singular in French and Portuguese.
- A language is written in itself in the list (`Français`), whatever the current one.
- `make screens` draws every screen in every language and fails when a text that fits in English is cut, leaves its panel or covers another one. A text too long gets a shorter wording, not a smaller font.
- To add one: a column in `ui/strings.def`, its name in `ui/lang.c`, and at the **end** of `language_t`, whose number is saved. Cyrillic, Chinese, Japanese and Korean need fonts first.

## 5. Screens
### 5.1 Overview
**Top bar** 0,0,320,40, no background:

| Element | Box | Style |
|---|---|---|
| Live dot | 12,16,8,8 circle | `ok` |
| Text | 26,11,210,18 | `sm` `muted`: `Live · {organization name}` |
| Last contact | 228,11,36,18, or 200,11,36,18 when sound is off | `sm` `muted`, right-aligned: `12 s`, only with the setting `Show last contact` (5.5). The text before it gets shorter |
| Sound off | 244,10,20,20 | `volume-x` `muted`, only when sound is off |
| Gear | 286,10,20,20, hit 272,0,48,42 | `settings` `muted` |

**State A, all clear** (0 open incidents, 0 failing, 0 no data):

```
┌ ● Live · acme                      ⚙ ┐
│┌────────────────────────────────────┐│  hero  8,44,304,120  ok_tint
││  (✓)   All systems                 ││  icon  28,72,64,64   circle-check ok
││  64px  operational                 ││  xl    108,56,196,34 and 108,90,196,34
││        128 checks up · 3 warnings  ││  sm    108,128,196,18 muted
│└────────────────────────────────────┘│
│┌────────────────┐┌─────────────────┐ │  tiles 8,172,148,64 and 164,172,148,64  panel
││ 0            › ││ 0             › │ │  xl    rel 12,6,100,34 fg; chevron rel 120,12
││ Open incidents ││ Failing checks  │ │  sm    rel 12,40,124,18 muted
```

Hero third line: `{up} checks up`, plus one note at most, the first that is not zero: `· 2 validating`, `· 3 warnings` (`· 1 warning`). When both do not fit: `125 up · 3 warnings`.

Hero variants (same boxes, `panel` background, `muted` icon):

| Case | Icon | Lines | Third line |
|---|---|---|---|
| No check in the organization | `circle-dashed` | `No checks yet` | `Add a check in SolidPing.` at y 96 |

**State B, incidents open:** big panel at y 44 for incidents, small panel at y 172 for failing checks.
**State D, no incident, nothing failing, but silent checks:** big panel at y 44 in place of the hero, the two tiles stay. Not when the data is not live (6.1).
**State C, failing checks, no incident:** small panel at y 44 for incidents (`0`), big panel at y 116 for failing checks.

Big panel, 8,Y,304,120, whole surface tappable:

| Element | rel to panel | Style |
|---|---|---|
| Number | 12,6,auto,56 | `num` |
| Label | X,10,auto,24 | `lg`, X = 12 + number width + 12 |
| Second line | X,36,auto,18 | `sm` |
| Chevron | 276,24,20,20 | |
| Icon of the first row | 12,68,20,20 | that row's icon |
| Name of the first row | 40,66,252,24 | `lg`, dots |
| Its line | 40,92,252,18 | `sm`, `Down · 12 min · Paris` (check: `Down · 12 min · http`) |

Small panel, 8,Y,304,64: number rel 12,4, label rel X,8 `lg`, second line rel X,36 `sm`, chevron rel 276,22. Without a second line the label goes to rel X,20.

| Panel | Label | Second line |
|---|---|---|
| Incidents | `open incidents`; from 100, or when it does not fit: `incidents` | `2 not acknowledged` or `All acknowledged`; above 50: `50 listed`; at 0: none |
| Failing | `failing checks`; from 100, or when it does not fit: `failing` | `of 128`, plus one note: `· 1 no data`, else `· 2 validating`, else `· 3 warnings`; no note when it does not fit |
| Silent | `not reporting`; from 100, or when it does not fit: `silent` | `20 checks up` |

The first row of the silent panel: `clock`, the name, `No data for 3 h 5 min · Paris-1`. The time counts from the last result (from the creation without any), not from when the server noticed. The place is the agent of the check, else its region when it has only one, else the type of the check.

| Panel look | Background | Number and icon | Text |
|---|---|---|---|
| Incidents, one or more not acknowledged (or more than 50) | solid `down_fill` / `degraded` | white / `bg` | white / `bg` |
| Incidents, all acknowledged | `down_tint` / `degraded_tint`, 1 px border in the tone | tone | `fg`, second lines `muted` |
| Failing, big | tint and border as above | tone | same |
| Silent | `warn_tint`, 1 px border `warn` | `warn` | `fg`, second lines `muted` |
| Failing or incidents, small | `panel` | tone; `muted` at 0 | same |

Widths checked: 3 digits (141) put the label at x 173 on screen, `incidents` ends at 262, the chevron starts at 284. The first row does not rotate through the others: the number says there are more.

### 5.2 Lists
Header: `Open incidents` or `Failing checks`, right text = the count. Vertical flex list in 0,44,320,196, pad 0 8, gap 4, scrollbar 3 px `line` at the right edge. Row w 304, h 56 (3.3 rows visible, the cut row shows that it scrolls):

| Element | rel | Style |
|---|---|---|
| Status icon | 12,18,20,20 | tone |
| Name | 44,8,248,20 (w 220 with the ack icon) | `md` `fg` |
| Line | 44,30,248,18 (same) | `sm` `muted` |
| Acknowledged | 272,18,20,20 | `check-check` `muted`, incidents only |

- Incident line: `Down · 12 min · Paris`. Declared: `Major · 25 min · declared`. Region left out when absent.
- Check line: `Down · 12 min · http`. Without data: `No data for 3 h 5 min · Paris-1`, as on the overview.
- `Not reporting`: the silent checks alone, same rows. Empty: `All checks report`.
- Checks, second section: a label row h 32, `sm` `muted`, x 8: `Also worth a look · 4`, then rows with `warn` icons. Omitted when empty.
- Over 50: last row h 44, `sm` `muted`, centred: `10 more in SolidPing`.
- Empty: icon `circle-check` 64 `ok` at 128,84 and `md` centred at y 160: `No open incidents` / `No failing checks`. With a second section: a 44 px row with the 20 px icon and the same text, then the section. When not live, the icon is `clock` in `muted`, never the green check.

### 5.3 Details (one template for both)
Header `Incident #42` or `Check`. Scrolling column 0,44,320,196, text x 16, w 288. Blocks from the top, 8 px apart, first at rel y 8:

1. Status, h 24: icon 16, word `lg` in the tone at x 44, then 8 px and `for 12 min` `md` `muted`.
2. Name `lg` `fg`, wrap, up to 4 lines (80 characters fit in 4).
3. Message `md` `fg`, wrap, up to 10 lines then dots. Incident: `details.failure_reason`. Check: `lastResult.output`; `Loading…` in `muted` meanwhile, `Could not load the message.` on failure. Block omitted when empty. Check without data: never the last message, which is about the past, but `No result, although it should run every 5 min. The service itself may be fine.`, then, when the check has one agent, `Its agent Paris-1 is offline.`, `… was revoked.` or `Its agent was deleted.`
4. 1 px `line` separator.
5. Rows h 28: label `sm` `muted` 16,w 112; value `md` `fg` x 132, w 172, dots (`Regions` wraps). Absent values: row omitted. 16 px of empty space at the end.

| Incident rows | Check rows |
|---|---|
| `Started` 12 min ago | `Last checked` 1 min ago |
| `Acknowledged` 8 min ago, or Not yet | `Last result` Timeout (up, warning, down, timeout, error) |
| `Escalated` 5 min ago | `Response time` 5.2 s (below 1 s: 240 ms) |
| `Failures` 7 | `Target` api.acme.com |
| `Region` Paris | `Type` http |
| `Source` Declared by a person | `Every` 1 min |
| | `Regions` Paris, Kansas City |

### 5.4 New incident alert
**Full alert**, 0,0,320,240 on `lv_layer_top`, solid `down_fill` with white text, or `degraded` with `bg` text:

```
 [bell] New incident                           icon 16,10  lg 44,8,196,24
 Paris - Base de                               xl 16,44,288,68 wrap 2 lines
 données
 (x) Down · Paris · #43                        icon 16,120  md 44,120,260,20
 connect tcp 10.0.4.12:5432: connection        sm 16,146,288,36 wrap 2 lines, dots
 refused after 3 attempts
 [   Dismiss   ]  [   Details   ]              8,188,148,44 and 164,188,148,44  md
```

Name needing more than 2 lines in `xl`: use `lg`, 3 lines (72 px, y 44-116), dots. No region: drop it. No reason: leave the space empty. `Dismiss` is an outline (1 px, text colour). `Details` is filled with the text colour, its label in `bg` (red alert) or `fg` (orange alert). For a reopened incident the title is `Incident reopened`.

**Several:** title `3 new incidents`, or `3 reopened`; rows at y 48, 80, 112, 144 (icon 16; name `md` 44,w 260, dots). From 5, the fourth row is `and 9 more`. Buttons `Dismiss` / `View all`.

**Banner**, 0,0,320,44 on `lv_layer_top`, same colours: icon 14,12; text `md` 44,12,196,20 `New incident: {name}` or `3 new incidents`; `x` icon 286,12, hit 272,0,48,44. Shown 10 s. Tapping the text opens what `Details` / `View all` would, except over a keyboard, where any tap on the banner only closes it.

### 5.5 Settings
Header `Settings`. List like 5.2, rows h 52: icon rel 12,16 `muted`; label `md` rel 44,7,h 20; value `sm` `muted` rel 44,27,w 216,h 18; chevron rel 272,16.

| Row | Value |
|---|---|
| `Sound` | `On, 50%` / `Off` |
| `Brightness` | `40%, 100% in an incident` |
| `Language` | `English` |
| `Wi-Fi` | `acme-office` |
| `SolidPing` | `solidping.io · acme` |
| `Updates` | `Every 24 hours` / `When you ask` / `Not in this build` |
| `About` | `Version 1.0.0` |

**Sound.** Card 8,48,304,52: `Sound` `md` at x 20, switch 248,60,52,28; the whole card toggles. Card 8,104,304,88: `Level` at 20,114, value `50%` right-aligned to 300,114; slider track 24,158,272,8, knob 28 px, touch band 44 px (`lv_obj_set_ext_click_area` 18). Off: slider card at 40% opacity and inert. Note `sm` `muted` 16,200,288,18: `Played once when you let go of the slider.`

**Brightness.** Two cards like the level card: 8,48,304,88 `Normal`; 8,144,304,88 `While an incident is open` (label y 154, track y 198).

**Language.** List like 5.2, rows h 44, gap 4: name `md` rel 12,12,248,20; `check` `primary` rel 272,12 on the current one. A touch applies it, saves it and goes back to Settings.

**Wi-Fi.** Rows as in 5.3 from y 48: `Network`, `Signal` (Strong ≥ -60, Good ≥ -70, Weak), `Address`. Button 8,188,304,44 `Change network`: opens the setup list with a back arrow. The current network is kept until the new one has worked.

**SolidPing.** Rows: `Server`, `Organization`, `Connection` (`Live`, `Every 30 s`, `Not live`). Card 8,132,304,52 like the one of the sound: `Show last contact`, off by default. Button 8,188,304,44, `panel` background, `down` text: `Sign out`. It opens a message (5.7): `log-out`, `Sign out of acme?`, `This display shows nothing until someone approves it again. Your checks keep running.`, `Cancel` / `Sign out` (`down_fill`). Wi-Fi is kept. Changing the server = sign out, then setup from the server step.

**Updates.** The running version `sm` `muted` at the right of the title, 208,12,96. Two lines of the list above. At 8,40: `clock`, `Automatic`, value `Every 24 hours`. It opens a list like the one of the languages: `When you ask`, `Every hour`, `Every 6 hours`, 12, 24 (default), 48, 96, scrolled to the current one. A touch applies it, saves it and goes back. At 8,96: `flask-conical`, `Test versions`, value `On` or `Off` (default). Below, `sm` `muted` 16,152,288: `Installed when nobody uses the display.` (nothing when not automatic), then the last result: `Looking for a new version…`, `This is the latest version.`, `Version 1.1.0 could not be installed.` (also when it was installed twice before and did not work), `No answer from the update site.` Button 8,192,304,44 `Update now`, hidden while it looks. A test build shows only `This build does not update itself. Install a new version over USB.`

**Test versions.** Two switch cards, each with two lines of `sm` `muted` under it. At 8,44: `Test versions`, `New versions before everyone gets them. They may not work well.` At 8,142: `Health reports`, `To SolidPing: version, uptime, crashes, memory. Not your network or checks.` Both off by default. Turning the test versions on turns the reports on; the reports turn off alone.

**About.** Logo 48x48 at 16,52; `SolidPing display` `lg` 76,54; under it, at 76,80, its name on the network, `sm` muted
(`solidping-display-fnk0104-a71c`), to find it in the list of a router. Rows from y 108: `Version`, `Address`, `Uptime`, `Free memory` (`5.1 MB`), `Server version`. Scrolls.

### 5.6 Setup
**Language.** The first screen of a new display: the list of 5.5, without back (title at x 16) nor check. A touch opens the networks, whose back arrow returns here.

**Choose a network.** `refresh-cw` at 286,10, hit 272,0,48,44. Rows h 44, gap 4: signal icon rel 12,12 `fg`; name `md` rel 44,12,w 204; `lock` rel 272,12 `muted`. Strongest first, one row per name. Enterprise networks: 40% opacity, `lock` replaced by `sm` `Not supported` (name w 140), not tappable. Last row: `Other network…` (keyboard for the name, then for the password). While scanning: spinner 40 px at 140,100, `Looking for networks…` `md` centred y 156. Nothing found, `md` `muted` wrap 16,60,288: `No network found. This display only sees 2.4 GHz networks.` and button 8,188,304,44 `Search again`.

**Keyboard screen** (password, network name, server address):

| Element | Box | Style |
|---|---|---|
| Header | 0,0,320,40, back as usual | title in `md`, 44,10,264,20 |
| Field | 8,41,260,36 (w 304 without the eye) | `md`, `input`, 1 px `primary` border, one line, scrolls |
| Show/hide | 286,49,20,20, hit 272,40,48,40 | `eye` / `eye-off`, password only, hidden by default, last character shown 1 s |
| Keyboard | 0,80,320,160 | 4 rows of 40 px, 20 units of 16 px |

Button matrix: `pad_all` 2, `pad_row` and `pad_column` 4, key radius 5, `lg`, popovers on. Keys `input`, function keys `line`, `OK` `primary_fill`. Digits in brackets are widths in units; other keys are 2; `_` is a hidden spacer (`LV_BUTTONMATRIX_CTRL_HIDDEN`).

```
lower    q w e r t y u i o p         | _(1) a s d f g h j k l _(1) | shift(3) z x c v b n m delete(3) | 123(3) - space(8) . OK(5)
upper    same in capitals; one letter, then back to lower; two taps on shift lock it (shift key in primary_fill)
symbols1 1 2 3 4 5 6 7 8 9 0         | @ # $ _ & - + ( ) /         | #+=(3) * " ' : ; ! ? delete(3)   | abc(3) , space(8) . OK(5)
symbols2 1 2 3 4 5 6 7 8 9 0         | ~ ` | ^ [ ] { } < >         | 123(3) _(4) % = \ _(4) delete(3) | abc(3) , space(8) . OK(5)
address  the last row of lower becomes: 123(3) : / - . .com(4) OK(5)
```

Letter keys are 32x40 px (5.8x7.2 mm), under the 36 px floor: ten letters across 320 px leave no choice. All printable ASCII is there. Replace the default `lv_keyboard` event callback with your own (it matches on `LV_SYMBOL_*` texts). `delete` repeats when held. `OK` is disabled (40%) under 8 characters for a password, and on an empty field.

Titles: `Password for {network}`, `Network name`, `Server address`. Error: the title turns `down` and reads `Wrong password for {network}`; the text is kept and shown in clear; the first key press restores the title.

**Connecting:** message screen with a 40 px spinner instead of the icon, `Connecting to acme-office` and `Cancel`. 20 s limit.

**Server.** Header `SolidPing server`, back to the networks. Card 8,48,304,56: `md` `https://solidping.io` 20,66,280,20. Note `sm` `muted` 16,116,288,36: `Running your own SolidPing? Change the address.` Buttons 8,188,148,44 `Change` (`panel`) and 164,188,148,44 `Continue` (`primary_fill`). Without a scheme, add `https://`.

**Approve access:**

| Element | Box | Content |
|---|---|---|
| Header | title `Approve access` | back = server step |
| QR | white 8,48,148,148, radius 4 | `verification_uri_complete`, centred, 3 px per module (41 modules at most, so links up to about 100 characters; 2 px beyond) |
| Line 1 | 164,48,148,18 `sm` `muted` | `Scan, or open` |
| Address | 164,66, wrap, 2 lines at most, `sm` `fg` | `solidping.io/d/device` (no scheme; allow breaks after `/` and `.`) |
| Line 2 | below, `sm` `muted` | `and enter this code.` |
| Advice | 164,142,148,54 `sm` `warn` wrap, one line higher when it needs four | `Pick “No expiration”, or this display stops after 90 days.` |
| Code | 8,202,240,34 `xl` `fg` | `K7QF-2MXP` |
| Waiting | spinner 20 px at 288,209 | |

Poll every `interval` seconds (5). A code lives 15 min: when it expires, ask for a new one and replace the code and the QR in place, without a message. If that request fails: the "Server unreachable" message of 5.7.

### 5.7 Message screen (template)
No header. Icon 64 `muted` at 128,12. Title `lg` centred 16,84,288,24. Text `md` `muted` centred, wrap 3 lines, 16,114,288,60. One button 8,188,304,44 `primary_fill`, or two: 8,188,148,44 `panel` and 164,188,148,44 `primary_fill`.

| Case | Icon | Title | Text | Buttons |
|---|---|---|---|---|
| Network gone or no answer (setup) | `wifi-off` | `Cannot join {network}` | `It does not answer. Move closer, or choose another network.` | `Networks` / `Try again` |
| Server unreachable (setup) | `cloud-off` | `Cannot reach the server` | `{address} does not answer. Check the address.` | `Change address` / `Try again` |
| Not a SolidPing server | `cloud-off` | `Not a SolidPing server` | `{address} answers, but it is not SolidPing.` | `Change address` / `Try again` |
| Approval refused | `circle-x` | `Access refused` | `Someone refused this display in SolidPing.` | `Try again` |
| Token revoked or expired | `key-round` | `Not signed in` | `The access of this display expired or was revoked. It shows nothing until you connect it again.` | `Connect again` (goes to Approve access) |

**Updating:** the only screen that nothing but an alert can cover, and that no touch leaves. Bands 0,0,320,8 and 0,232,320,8, `refresh-cw` 64 px at 128,24 and the bar all take the colour of the LED (6.6) and change with it. `Updating to version 1.1.0` `lg` centred y 100, bar 32,140,256,12 on `input`, `42%` `md` centred y 160, `Keep it plugged in. It restarts by itself.` `sm` `muted` centred y 186. An automatic update starts only after 60 s without a touch (10 min when the display is not signed in). When it fails, the display opens Settings, Updates, which says so.

**Boot:** logo 96x96 at 112,20; `SolidPing` `xl` centred 8,120,304,34; `md` `muted` centred y 168: `Connecting to acme-office…`, then `Loading…`. After 30 s add a button 8,188,304,44 `Change network` or, when Wi-Fi is up, `Open settings`. Keep retrying for ever: after a power cut the router starts slower than the display. Never fall back to setup alone.

### 5.8 Report a problem

**Gesture:** two fingers held for 2 s, anywhere. The panel reports how many fingers are down: the hold counts from the second one.
- The picture is the screen as it is **when the second finger comes**.
- From then on LVGL sees no finger until all are lifted: what is under them is not clicked (a slider or a list that moved under the first finger may keep its position). Lifting can pass through one finger for a reading: that is not a touch.
- A finger lifted before 2 s gives up. An alert on screen is closed, as by `Dismiss`, before the page opens.
- Ignored on the password, access approval and update screens, and on the report page and its result. The console command `report` (6.8) does the same as the gesture.

**Page**, over the current one. Back returns to it and drops the report.

| Element | Box | Content |
|---|---|---|
| Header | 0,0,320,40 | back, `Report a problem` |
| Picture | 8,48,160,120 | the picture at half size, 1 px `line` border |
| Note | 8,176,160,54 `sm` `muted` wrap | `Sends this picture, the status and the log.` |
| Reasons | 176,48 / 95 / 142 / 189, 136x44, `md`, `panel` | `Looks wrong`, `Wrong data`, `Not responding`, `Other` |

A touch on a reason sends: there is no `Send` button and nothing to type. The reasons ignore touches for the first 600 ms. Then the message screen (5.7), one button `Close`, which returns to the page before the report:

| Case | Icon | Title | Text |
|---|---|---|---|
| Sending | spinner | `Sending the report` | |
| 201 | `circle-check` | `Report sent` | `Thank you.` |
| No Wi-Fi, no server, HTTP 5xx | `cloud-off` | `Not sent yet` | `The display sends it when the server answers again.` |
| 404 | `circle-x` | `Not available` | `This SolidPing server does not take reports.` |
| 429 or 413 | `circle-x` | `Not sent` | `The server takes no more reports for now. Try again later.` |
| Anything else | `circle-x` | `Not sent` | `The server refused the report.` |

One report at a time. One that could not be sent stays in memory, and is sent again when the connection to the server comes back, or after a minute. A new one replaces it, signing out drops it, and a restart loses it.

## 6. Behaviour
### 6.1 Is the data live?
`last_ok` = last time the server was heard (websocket frame or ping, or a successful request).

| State | When | Overview | Lists and details |
|---|---|---|---|
| Live | socket open and `last_ok` < 60 s | green dot, `Live · acme` | nothing |
| Polling | socket refused for good (close code 4404, live updates disabled on the server): fetch every 30 s | `muted` dot, `Every 30 s · acme` | nothing |
| Reconnecting | socket lost, `last_ok` < 60 s | dot and text `warn`, `Reconnecting · acme` | nothing |
| **Not live** | `last_ok` ≥ 60 s | below | strip |
| **Lost** | `last_ok` ≥ 3 min | the same in violet | the same strip in violet |
| Not signed in | HTTP 401 or 403 on a request, or close code 4403 | message screen at once | message screen at once |

The server pings every 25 s. Close the socket after 40 s of silence, reconnect after 1, 2, 5, 10, then every 30 s, and fetch everything on each connection and on `resync`. While the socket is down, also try a plain fetch every 30 s.

Not live, overview:
- The top bar gets a `warn_tint` background 0,0,320,40. Icon 12,10 (`wifi-off` or `cloud-off`), text `sm` `warn` 40,11,196,18: `No Wi-Fi · 12 min old` or `No server · 12 min old`. The gear stays, in `warn`. The sound icon is hidden.
- It was all clear: hero in `panel`, icon 64 `muted` (same as the bar), `xl` `Not live` at 108,56, then `sm` `muted` wrap 108,96,196,36 `Last update 12 min ago. All systems were operational.` Tiles show `–`.
- There was a problem: same panels, but all in `panel` with numbers and icons `muted`, no border, second line `last known`.

Lost: what is `warn` on `warn_tint` becomes `lost` on `lost_tint` (bar, gear, strip). The hero gets `lost_tint`, its icon and `Not live` in `lost`. The sound, the brightness and the LED of a lost connection: 6.4 to 6.6.

Last contact, when the setting is on: the seconds since `last_ok`, changed every second, until the display is not live. They go back to 0 at least every 25 s (30 s when polling): a number that moves proves that the display is alive, one that goes back to 0 that the server is. Only this label is drawn again. Off by default, because a number that changes all day draws the eye.

Not live, lists and details: strip 0,212,320,28 `warn_tint`, icon 12,216, text `sm` `warn` 40,217,264,18 `Not live · data is 12 min old`. The scrolling area shrinks to h 168. Settings show no strip, since they show no monitoring data.

### 6.2 Which incidents ring
- The first fetch after a boot or a sign-in is the baseline: no alert, the overview shows it.
- **New** = number higher than the highest number seen. **Reopened** = lower number, absent from the previous fetch, and the previous total was 50 or less. Both alert, for every kind.
- Incidents opened while the display was offline alert on reconnection, in one alert.

### 6.3 Alert state machine
```
IDLE ── new incident(s) ─┬─ finger down, or a touch in the last 15 s,
                         │  or keyboard / setup screen open ─────────> BANNER (10 s) ─> IDLE
                         └─ otherwise ───────────────────────────────> FULL (60 s) ───> IDLE
```

- FULL or BANNER already up, more arrive: add them, refresh the text in place, restart the timer. Order newest first.
- Buttons ignore touches for the first 600 ms. Taps outside the buttons do nothing.
- Over the report page and its result (5.8), a new incident shows a banner, never a full alert.
- Dismiss or timeout: back to what was underneath. Nothing is lost, the overview stays solid red.
- An incident of the alert gets acknowledged: remove it. Gets resolved: remove it too; if it was the last one, title `Resolved`, `circle-check`, background `panel`, button `Dismiss` only, closes after 10 s.
- An alert never opens over a message screen about access or over a sign-out question: banner instead.

### 6.4 Sound
- One sound per alert, at most one every 30 s whatever arrives. Never repeated.
- Red: G5, D5, B flat 4 (784, 587, 466 Hz), 150 ms apart, 1.8 s with its tail, twice. Orange: G5, C6 (784, 1047 Hz), 300 ms apart, once. A wooden mallet, computed by `main/chime.c`.
- Level 10 to 100 by 10, mapped to -36…0 dB. Release of the slider plays the red sound once. Turning the switch on plays it too. Default: on, 50%.
- Start: the SolidPing signature, G4, D5, G5 (392, 587, 784 Hz) 300 ms apart, then B5 (988 Hz) 600 ms later, 3.6 s with its tail, once, when the logo appears. Same switch and level. Only when the display is switched on: silent after an update or a crash, which come at any hour.
- Connection lost: the signature backwards, B5, G5, D5 (988, 784, 587 Hz) 300 ms apart, 2.4 s with its tail, once, when the display is not live (`last_ok` ≥ 60 s, yellow). Same switch and level. Not again when it turns violet, nor before the server was heard again. During an update, a refused access or the setup: not until the display is back on another page.
- No sound for a resolved incident, nor when the connection comes back.

### 6.5 Backlight
- Values 5 to 100 by 5, defaults 40 (normal) and 100 (incident), PWM duty = 1% + 99% x (value/100)^2.2. 5% must stay readable in a dark room: raise the 1% if it is not on the real board.
- Incident level while at least one incident is open, acknowledged or not. Not live (`last_ok` ≥ 60 s): incident level too, until the server is heard, except during an update, a refused access or the setup. Failing checks alone: normal level.
- Changes ramp over 400 ms. Dragging a slider applies its value at once, whatever the state; 1.5 s after release, ramp to the level that applies.
- Full alert: the backlight dips to 40% and back twice in 800 ms, then stays at the incident level.
- A setting is written to flash 1 s after the last change.

### 6.6 LED (behind the board, seen as a glow)
PWM scaled by the current screen brightness. First match wins:

| Case | LED |
|---|---|
| Update being installed, no alert on screen | blue #0000FF, cyan #00FFFF, white #FFFFFF, 0.5 s each |
| Connection lost (`last_ok` ≥ 3 min, or 3 min on the start screen without an answer), not signed in | violet #6000FF, 1 s on, 3 s off |
| Not live (`last_ok` ≥ 60 s) | yellow #FFB000, 1 s on, 3 s off |
| Alert on screen | tone, pulsing 1 s |
| Incident not acknowledged | red #FF0000 / orange #FF5000, steady |
| All acknowledged, or failing checks only | tone at 25% |
| All clear, setup | off |

Blue, cyan and white mean nothing else. Half a second each: faster is a risk for people with photosensitive epilepsy.

### 6.7 Live updates while someone looks
- Match rows by uid and change labels in place. Never rebuild a list.
- List at the top: stays at the top. List scrolled: add or subtract the height of rows inserted or removed above, so that the row being read does not move.
- Finger down or list still moving: hold the update until 500 ms after it stops.
- Details of an incident that gets resolved: the page stays. Status becomes `circle-check` `ok` `Resolved` `after 14 min`, rows freeze. Back shows the list without it.
- Details of a check that recovers: status `circle-check` `ok` `Up`, `for <1 min`, page stays. Deleted (404): `muted` `This check no longer exists.` in the message block.
- The websocket only says that something changed: refetch the counts and the list concerned, at most once per second.
- It asks for the creations, deletions, edits and status changes of checks, and for the incidents, never for the runs that change nothing: while nothing changes, only pings come. The page of a check follows the runs of that check while it is open. Everything is read again once an hour in case a message was lost, every 5 minutes with a server before 0.81, which announces every run.

### 6.8 Tests from a computer
- `scripts/remote.py` shows the screen and touches it: over USB on any display, over the network on a test build only (`make build TEST=1`), where nothing asks for a code. Nobody else gets a remote view: no page, no setting. Its command `report` opens the report page as two fingers do (the emulator has one finger).
- A remote touch and a finger at once: the finger wins.
- A test build says so in Settings and About: `Version 1.0.0-test`.

## 7. Mockups to render
Organization `acme`, 128 checks unless stated.

1. `overview-clear`: 125 up, 3 warnings.
2. `overview-incident`: 3 open (2 not acknowledged), first `Paris - Base de données`, Down, 12 min, Paris; 12 failing, 1 no data; sound off.
3. `overview-incident-acked`: 1 open, acknowledged, `Checkout API`, Degraded, 3 h 5 min; 1 failing.
4. `overview-extreme`: 128 incidents, 1204 failing (`1k+`) of 3000.
5. `overview-failing`: 0 incidents, 88 failing of 3000, 12 no data, first an 80-character name.
6. `overview-no-data`: 0 incidents, 0 failing, 1 no data, 20 up. `overview-no-data-many`: 12 no data, 116 up. `check-no-data`, `checks-no-data`: what a tap on each opens.
7. `overview-heard`: the setting is on, heard 12 s ago. `overview-offline-short`: No server, 1 min old, yellow. `overview-offline-clear`: No Wi-Fi, 12 min old, was all clear.
8. `overview-offline-incident`: No server, 4 min old, 3 incidents, 12 failing.
9. `incidents-list`: 60 open, in this order: down, SLO burn, degraded (acknowledged), declared minor `Slow checkout for some customers` (acknowledged).
10. `incident-detail`: #42 `Paris - Base de données`, `connect tcp 10.0.4.12:5432: connection refused after 3 attempts`, 7 failures.
11. `incident-detail-resolved-offline`: #42 resolved after 14 min, with the "Not live" strip.
12. `checks-list`: 2 failing, then `Also worth a look · 4` (1 validating, 2 warnings, 1 no data), scrolled to show the section.
13. `check-detail`: `api.acme.com /health`, down, `expected status 200, got 503 Service Unavailable`, 5.2 s.
14. `alert-single`: #43, red, same data as 10.
15. `alert-burst`: 12 new, orange.
16. `alert-banner`: over the check details of 13.
17. `settings-brightness`: 40% and 100%.
18. `setup-password`: `acme-office`, lower-case keyboard, 10 characters, last one visible.
19. `setup-approve`: `K7QF-2MXP`, `solidping.io/d/device`.
20. `updating`: version 1.1.0, 42%.

## 8. Choices the owner may want to overrule
1. Sound is on at 50% out of the box.
2. The sound plays once per alert, never repeats until someone reacts.
3. No sound when an incident is resolved, or when the connection comes back.
4. An acknowledged incident keeps the incident brightness, as decided: with a long one, the room stays lit all night. The alternative is "while an incident is not acknowledged".
5. No quiet hours: the display knows no time zone.
6. A check without data removes the green "All systems operational". One forgotten heartbeat is enough.
7. Warnings and validating checks keep the screen green, with a note.
8. Degraded is orange here (yellow in the dashboard), so that it differs from a warning at a distance.
9. The alert closes by itself after 60 s. After a recent touch it is only a banner.
10. Back to the overview after 2 minutes without a touch.
11. The approval page of the server preselects 90 days, so the display asks people to pick "No expiration". Better: have the server preselect it for a display.
12. The logo is absent from the overview, because its crimson reads as red from afar.
13. A display that already runs stays in English after the update that brings the languages, until someone changes it in Settings.

## 9. Small displays
320x172 landscape, no touch, no sound, one button (`ui/small.c`). Same tokens, icons, words and rules as above, except what this section says.

**The button.** A press (under 1 s, on release) closes an alert, otherwise shows the next page: overview, each open incident, failing checks, checks worth a look, checks without data, about, and the overview again. A page without anything to show is skipped. `2/5` at the top right says where one is. On a message screen, a press tries again. Holding it for 5 s opens the setup from anywhere. After 120 s without a press, back to the overview.

**Bar** 0,0,320,26: dot and `Live · {organization}` `sm` `muted`, or the title of the page `md`; the page number `sm` at the right. Not live: `warn_tint` or violet, with the age of the data, as 6.1.

**Overview.** The worst thing: panel 8,26,304,108 with the number `num`, its label, then the last item. Under it, one line for the other subject. All clear, no check yet, not live: one panel 8,26,304,138, icon 64 at the left, words at the right.

**Lists.** 3 checks a page, 40 px each, on two lines: name `md`, state `sm`. Never a scroll: `37 more in SolidPing` when there are more.

**Alert** (6.3): the whole screen, name on at most 2 lines, state, reason. No buttons, no `Details`: the next press after the one that closes it shows the incident.

**Setup.** The display opens a Wi-Fi network without password and shows its QR code (148x148 at 12,12); the page `main/portal.html` asks for the rest. Then the approval (5.6): QR code at the left; address, code and the note about the expiration at the right. The network closes 4 s after the page said that it worked, or after 10 min without use when the display was already set up. Meanwhile the display stays connected.

**Left out:** sound, report of a problem, brightness and language on the screen (they are on the setup page), and the seconds since the server was heard.
