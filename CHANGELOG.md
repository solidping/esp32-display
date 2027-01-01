# Changelog

## [0.13.0](https://github.com/solidping/esp32-display/compare/v0.12.0...v0.13.0) (2027-01-01)


### Features

* receive nothing while no check changes ([#39](https://github.com/solidping/esp32-display/issues/39)) ([5aa6232](https://github.com/solidping/esp32-display/commit/5aa623218b4a8df1b2bf30fb8146ed717f7bff8b))

## [0.12.0](https://github.com/solidping/esp32-display/compare/v0.11.0...v0.12.0) (2026-12-31)


### Features

* A second, smaller board is supported: the Waveshare ESP32-C6-LCD-1.47 (1.47", 172x320, no touch, no speaker). It shows the same data and alerts as the Freenove display, with the light and the signed updates. You set it up from a phone, through its own Wi-Fi network and a QR code. Its BOOT button closes an alert or shows the next page, and opens the setup again when held for 5 s. It has not run on a real board yet: the colours, the light and the way up are still to be checked ([#37](https://github.com/solidping/esp32-display/issues/37)) ([54a7a9e](https://github.com/solidping/esp32-display/commit/54a7a9e9c3fadb34eef7888af98daa120b4e8875))

## [0.11.0](https://github.com/solidping/esp32-display/compare/v0.10.0...v0.11.0) (2026-12-31)


### Features

* install test versions early, and report how the display does ([#35](https://github.com/solidping/esp32-display/issues/35)) ([d4208e0](https://github.com/solidping/esp32-display/commit/d4208e062e386ef2201b4d11e4e8eb261be8854d))

## [0.10.0](https://github.com/solidping/esp32-display/compare/v0.9.0...v0.10.0) (2026-12-30)


### Features

* The display calls for attention as soon as the connection is lost. After 60 s without news from the server, it plays a new sound once, goes to the brightness of an incident until the server is heard again, and the light behind it blinks yellow, then violet after 3 minutes as before. The sound follows the sound switch and the volume of the settings ([#32](https://github.com/solidping/esp32-display/issues/32)) ([51730eb](https://github.com/solidping/esp32-display/commit/51730ebfd31bb453305a69afe2f50e12b86a52a2))

## [0.9.0](https://github.com/solidping/esp32-display/compare/v0.8.0...v0.9.0) (2026-12-30)


### Features

* Choose how often the display looks for updates. In Settings, Updates, "Automatic" now opens a list: when you ask, or every 1, 6, 12, 24 (default), 48 or 96 hours. It replaces the on/off switch: a display with automatic updates on keeps its daily look, and one with them off stays off ([#30](https://github.com/solidping/esp32-display/issues/30)) ([97da920](https://github.com/solidping/esp32-display/commit/97da92079c3f56c15aa4f519131f61173297fc85))

## [0.8.0](https://github.com/solidping/esp32-display/compare/v0.7.0...v0.8.0) (2026-12-30)


### Features

* A lost connection is easier to see. After 3 minutes without news from the server, the message turns violet on every page that shows monitoring data, and the light behind the display blinks violet. The yellow warning after 60 s stays, and the light now waits for the 3 minutes too. A display switched on while the server does not answer also blinks after 3 minutes. A new setting, Settings, SolidPing, Show last contact, off by default, shows in the top bar of the overview the seconds since the server was last heard ([#28](https://github.com/solidping/esp32-display/issues/28)) ([6233729](https://github.com/solidping/esp32-display/commit/62337298a698abdc4d06178d4116c598c072ffc9))

## [0.7.0](https://github.com/solidping/esp32-display/compare/v0.6.0...v0.7.0) (2026-12-29)


### Features

* The display speaks eight languages: English, French, German, Spanish, Italian, Portuguese (Brazil), Polish and Dutch. A new display asks for the language first. A display already in use stays in English until you change it in Settings, Language ([#24](https://github.com/solidping/esp32-display/issues/24), [#27](https://github.com/solidping/esp32-display/issues/27)) ([f3cb402](https://github.com/solidping/esp32-display/commit/f3cb402a860d7fb5f8aa3aa3158d1c1c06d58486), [966312c](https://github.com/solidping/esp32-display/commit/966312c69815845102fbc6ac0dde26e9c594b7b1))
* When a check stops reporting, the overview names it and says for how long there has been no data. Touch it to open the check, or the list when several are silent. The page of the check says how often it should run, and whether its agent is offline ([#25](https://github.com/solidping/esp32-display/issues/25)) ([966312c](https://github.com/solidping/esp32-display/commit/966312c69815845102fbc6ac0dde26e9c594b7b1))

## [0.6.0](https://github.com/solidping/esp32-display/compare/v0.5.0...v0.6.0) (2026-12-29)


### Features

* Report a problem from the display: hold two fingers on the screen for 2 seconds, then touch what is wrong. The report goes to your SolidPing server with a picture of the screen, the status of the display and the end of its log. If it cannot be sent, it is kept and sent when the server answers again, unless the display restarts first ([#22](https://github.com/solidping/esp32-display/issues/22)) ([e9e532d](https://github.com/solidping/esp32-display/commit/e9e532df95c01a0b78b50d03754210da2fe95ba3))

## [0.5.0](https://github.com/solidping/esp32-display/compare/v0.4.0...v0.5.0) (2026-12-27)


### Features

* The display plays the SolidPing signature when it is switched on, as the logo appears. It follows the sound switch and the volume of the settings, and stays silent when the display restarts after an update or a crash ([#19](https://github.com/solidping/esp32-display/issues/19)) ([3dc0af9](https://github.com/solidping/esp32-display/commit/3dc0af9fdd07b331a3e6fb9d1f79da2d662b2ab3))

## [0.4.0](https://github.com/solidping/esp32-display/compare/v0.3.1...v0.4.0) (2026-12-27)


### Features

* A new alert plays the SolidPing sounds instead of plain beeps: three descending notes, twice, for a red alert, and two rising notes for an orange one. The red alert now lasts 3.6 s instead of about 1.1 s. The volume setting does not change ([#17](https://github.com/solidping/esp32-display/issues/17)) ([434cf39](https://github.com/solidping/esp32-display/commit/434cf39525868c602c607d8731abf087bde151d6))

## [0.3.1](https://github.com/solidping/esp32-display/compare/v0.3.0...v0.3.1) (2026-12-26)


### Bug Fixes

* Settings, About still shows the server version after a restart, and follows the updates of the server ([#11](https://github.com/solidping/esp32-display/issues/11)) ([af9579b](https://github.com/solidping/esp32-display/commit/af9579bb9851d1694029496f8f7b5492808b1b32))
* `scripts/remote.py` reads the status of a display over USB again, whatever its firmware version ([#13](https://github.com/solidping/esp32-display/issues/13)) ([5eaf415](https://github.com/solidping/esp32-display/commit/5eaf41561042b0a14a84f7602d59a7f13978981f))

## [0.3.0](https://github.com/solidping/esp32-display/compare/v0.2.0...v0.3.0) (2026-12-26)


### Features

* The display has a recognizable name on the network, such as `solidping-display-fnk0104-a71c`, instead of `espressif`. Settings, About shows it too ([#10](https://github.com/solidping/esp32-display/issues/10)) ([4166d72](https://github.com/solidping/esp32-display/commit/4166d72516bcfbbfd06dd2ce45eb3afc18967ed1))

## [0.2.0](https://github.com/solidping/esp32-display/compare/v0.1.0...v0.2.0) (2026-12-26)


### Features

* The start screen shows the name SolidPing under the logo ([#3](https://github.com/solidping/esp32-display/issues/3)) ([fbb3168](https://github.com/solidping/esp32-display/commit/fbb31680ec1224ab17569c99822c25027c74d8b5))


### Dependencies

* The firmware is built with LVGL 9.6.1 ([#7](https://github.com/solidping/esp32-display/issues/7)) ([f6bb2bf](https://github.com/solidping/esp32-display/commit/f6bb2bff95dc2bda6bfa379b15ae00b52668fcbf))

## 0.1.0 (2026-12-24)


### Features

* status display for the Freenove ESP32-S3 2.8 inch screen ([#1](https://github.com/solidping/esp32-display/issues/1)) ([cdcf31b](https://github.com/solidping/esp32-display/commit/cdcf31b26afb81361545522e1bca28223aaf5cd9))
