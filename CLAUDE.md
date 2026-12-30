# CLAUDE.md

Indoor weather station firmware: Arduino Mega 2560 (8 KB RAM, 256 KB flash), a parallel TFT with
touch, and an ESP8266 running AT firmware on `Serial3` for WiFi. C++ on the Arduino framework, built
with PlatformIO. There is no CI.

## Build

```
pio run -e mega_nt35510              # default environment
pio run -e mega_ili9488
pio run -e mega_nt35510 -t upload    # needs the board
pio device monitor                   # 115200 baud, needs SERIAL_LOGGING
pio test -e native                   # unit tests on the PC, needs GCC on the PATH
```

- `src/UserSettings.h` is required and gitignored. Copy `src/UserSettings.Example.h` and fill it in.
  Never commit it, and never paste real keys into comments or tests.
- To log over serial, uncomment `-D SERIAL_LOGGING` in the environment's existing `build_flags`.
- VS Code installs `pio` in `~/.platformio/penv/Scripts`, which may not be on the PATH.
- `upload_port = COM[3]` is a valid PlatformIO pattern, but it is specific to one machine.

| | `mega_nt35510` | `mega_ili9488` |
|---|---|---|
| Display | 800x480, 16-bit bus | 480x320, 8-bit bus |
| Indoor sensor | SHT3x | BME280 |
| Extra frame | ThingSpeak outdoor sensor | Canadian tides |
| Time source | NTP | `HTTPTimeClient` |
| Time zone | Pacific (fixed UTC-7) | Atlantic (with DST) |

Flag rules, none of which the code enforces yet:
- Exactly one sensor: `SHT_3X`, `BME_280` or `DHT_22`.
- Exactly one of `TIMEZONE_PACIFIC` or `TIMEZONE_ATLANTIC`.
- `THINGSPEAK_SENSOR` and `CANADIAN_TIDES` cannot be combined.
- Tides need the ESP_ATMod firmware (for SSL). It has no UDP, so tides also need `HTTP_TIME_CLIENT`.
- The tides frame is only drawn on the ILI9488. On the NT35510 it is blank (TODO).

## Code map

- `src/main.cpp`: globals, `setup()`, `loop()` (touch, reconnect, interval timers), `updateData()`
  (all fetching) and the frame callbacks.
- `src/DisplayControl.*`: drawing primitives, text alignment, progress bar, frame carousel.
- `src/DisplayWeather.*`: weather icons and every screen layout. Each layout is written twice, under
  `#ifdef DISPLAY_ILI9488` / `#else`; change both.
- `src/NetworkManager.*`: ESP AT setup, picks the strongest known SSID, then joins the strongest access
  point with that SSID. Do not pass a `bssid` to `WiFi.begin()`: WiFiEspAT 2.0.0 formats it wrongly.
- `src/ApplicationHelper.*`: touch zones, clock, time zone, and calculations with no Arduino dependency
  (outside `#ifdef ARDUINO`), which `test/test_logic` runs on the PC. Put new calculations there.
- `src/ApplicationSensor.*`: indoor sensors with calibration offsets, ThingSpeak reads.
- `lib/OpenWeatherMap`, `lib/CanadianHyrdographicService`: streaming JSON clients.
- `lib/HTTPTimeClient`: gets the time from an HTTP `Date` header.
- `OpenWeatherMap`, `CanadianHyrdographicService` and `HTTPTimeClient` must stay independent: do not
  include `src/` headers or each other. The HTTP status check is repeated in each client on purpose.
- `lib/LCDWIKI_TOUCH`: vendored touch driver; per-display calibration is in `cali_para.h`.

Flow: a timer or touch sets an `update*` flag, `updateData()` fetches (blocking) into global structs,
and frame callbacks draw from those structs. Frames redraw only when the carousel changes frame.

## Conventions and traps

- `now()` returns **local** time. API timestamps (`dt`, `eventDate`) and the `*_FORECAST_HOURS` lists
  are **UTC**. Compare with `utcNow()`, display with `toLocalTime()`.
- A failed fetch keeps the old data and is retried after `FAILED_RETRY_SECS`. Fetches wait for WiFi.
- On AVR, `int` is 16 bits and `long` is 32. Widen before multiplying.
- WiFiEspAT `available()` only counts the current 64 byte piece. Never wait for it to reach a length; read
  until done with a timeout. The ThingSpeak library does wait, and fails with -304, so it is not used.
- RAM is tight. Keep strings in flash (`F()`, `PSTR`, `PROGMEM`), avoid new `String` copies, and
  compare RAM/flash figures from `pio run` before and after a change.
- Use `snprintf`/`strlcpy` for anything that comes from the network.
- Misspelled identifiers (`Hyrdographic`, `Avialable`, `Querry`) are used across files. Rename them
  only in a dedicated commit.

---

# Improvement plan

Delete items as they are finished.

## Phase 0: baseline

- [ ] **Revoke the OpenWeatherMap key** that used to be in a comment in `OpenWeatherMapForecast.cpp`, if
      it is real. The comment is gone but the key is still in git history.
- [ ] Pin the `atmelavr` platform version so builds are repeatable.

Size on 2026-12-29, without serial logging:

| | RAM (of 8192) | Flash (of 253952) |
|---|---|---|
| `mega_nt35510` | 3728 | 101376 |
| `mega_ili9488` | 4389 | 108340 |

## Phase 1: bugs

The bugs from the first review were fixed on 2026-12-28. Still to check on a device:
- [ ] Forecast and tide times match local time; the clock stays right between refreshes (ILI9488).
- [ ] West winds, thermometer colours and the faded parts of the snow icon look right.
- [ ] Status letters stay green with a valid key, turn red with a bad one, and recover by themselves.
- [ ] The frame carousel pace. Slow draws and fetches now count towards the 30 s per frame.

Open question: the daily forecast uses the 15:00 UTC entry, which is 8 AM Pacific and 11 AM or noon
Atlantic. A mid-afternoon entry would need a different hour per time zone.

## Phase 2: local testing without hardware

1. **Compile checks.** Build both environments with the example settings. Add `#error` checks for the
   flag rules above.
2. **More unit tests.** `[env:native]` and `test/test_logic` exist and cover timers, forecast
   selection and humidity. Still to extract and cover: wind
   direction names, tide date parsing and formatting, touch zones, sensor calibration.
   Use fixed-width types: `long` is 64-bit on Linux.
3. **JSON client tests.** Save real responses (keys removed) in `test/fixtures/` and feed them through
   the listeners with a small stub for `String` and `F()`. Include a 401 body, a truncated body, long
   descriptions and empty tides.
4. **CI.** GitHub Actions: native tests plus both firmware builds on each push.
5. **Hardware checklist.** Keep a short manual list for display, touch, sensors and WiFi reconnect.

## Phase 3: code paths

- [ ] **One fetch function inside `lib/OpenWeatherMap`.** Its clients copy the same `doUpdate()` loop. Keep
      the status check, stop at `Content-Length`, handle chunked replies and bound the time. The tides
      library keeps its own copy, so that the libraries stay independent.
- [ ] **Remove the idle wait.** Requests use keep-alive and then poll 100 times at 25 ms, adding about
      2.5 s each.
- [ ] **Less blocking.** With defaults, `connectWiFi()` can block for about 6 minutes at boot, and about
      40 s per reconnect, with touch dead. Make it a state machine polled from `loop()`.
- [ ] **Group each data source** (data, flag, interval, last attempt, status) in one struct, replacing
      the parallel globals and repeated blocks in `main.cpp`.
- [ ] **Layout structs per display** to replace duplicated `#ifdef` layouts, then add NT35510 tides.
- [ ] **Move calibration offsets** from `ApplicationSensor.cpp` into `UserSettings.h`, per location.
- [ ] **Library logging** ignores `SERIAL_LOGGING` and prints URLs containing the API key. Use one log
      macro and redact keys.
- [ ] **Remove unused code:** the `OneCall` client (never instantiated, targets the retired 2.5
      endpoint), `Icons/` (1.5 MB, not included by the firmware), Teko and CalibriLight fonts, and the
      `TFT_Touch` path. This mostly helps clarity; the linker probably drops most of it already.

## Phase 4: README

Rewrite in this order:
1. What it is, with a photo of each display version.
2. Parts list and wiring: Mega, display, touch pins (44, 50-53), sensor, ESP8266 on `Serial3`.
3. The two builds, using the table above, and which ESP firmware each needs.
4. ESP8266 flashing steps, including the one-time `RESET_ESPAT_MODULE` option.
5. Quick start: install PlatformIO, copy `UserSettings.Example.h`, get OpenWeatherMap / ThingSpeak /
   tide station IDs, set the COM port, build, upload.
6. Build flag reference with the allowed combinations.
7. Using it: touch zones (left, right, top centre) and the E/C/H/F status letters.
8. Troubleshooting, running tests, licence and credits.

Fix while there: it implies `HTTPTimeClient` replaced NTP everywhere (the default build uses NTP), and
its `build_flags = -D SERIAL_LOGGING` line would replace the required flags if pasted in as is.

## Suggested order

Device checks, then the README, JSON client tests and CI, the shared fetch function, and the remaining
refactors last.
