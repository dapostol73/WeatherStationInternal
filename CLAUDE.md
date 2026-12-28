# CLAUDE.md

Indoor weather station firmware: Arduino Mega 2560 (8 KB RAM, 256 KB flash), a parallel TFT with
touch, and an ESP8266 running AT firmware on `Serial3` for WiFi. C++ on the Arduino framework, built
with PlatformIO. There are currently no tests and no CI.

## Build

```
pio run -e mega_nt35510              # default environment
pio run -e mega_ili9488
pio run -e mega_nt35510 -t upload    # needs the board
pio device monitor                   # 115200 baud, needs SERIAL_LOGGING
```

- `src/UserSettings.h` is required and gitignored. Copy `src/UserSettings.Example.h` and fill it in.
  Never commit it, and never paste real keys into comments or tests.
- To log over serial, uncomment `-D SERIAL_LOGGING` in the environment's existing `build_flags`.
- `upload_port = COM[7]` is a valid PlatformIO pattern, but it is specific to one machine.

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
- `src/NetworkManager.*`: ESP AT setup, picks the strongest known SSID, connects.
- `src/ApplicationHelper.*`: touch zones, clock and time zone.
- `src/ApplicationSensor.*`: indoor sensors with calibration offsets, ThingSpeak reads.
- `lib/OpenWeatherMap`, `lib/CanadianHyrdographicService`: streaming JSON clients.
- `lib/HTTPTimeClient`: gets the time from an HTTP `Date` header.
- `lib/LCDWIKI_TOUCH`: vendored touch driver; per-display calibration is in `cali_para.h`.

Flow: a timer or touch sets an `update*` flag, `updateData()` fetches (blocking) into global structs,
and frame callbacks draw from those structs. Frames redraw only when the carousel changes frame.

## Conventions and traps

- `now()` returns **local** time. API timestamps (`dt`, `eventDate`) are **UTC**. Convert before
  comparing or displaying them.
- On AVR, `int` is 16 bits and `long` is 32. Widen before multiplying.
- RAM is tight. Keep strings in flash (`F()`, `PSTR`, `PROGMEM`), avoid new `String` copies, and
  compare RAM/flash figures from `pio run` before and after a change.
- Use `snprintf`/`strlcpy` for anything that comes from the network.
- Misspelled identifiers (`Hyrdographic`, `Avialable`, `Querry`) are used across files. Rename them
  only in a dedicated commit.

---

# Improvement plan

Written 2026-12-28 against commit `eda5efd`; line numbers refer to that commit. The bugs were found by
reading the code. None has been reproduced on a device, and the project was not compiled, because
PlatformIO was not installed on the machine. Delete items as they are finished.

## Phase 0: baseline

- [ ] **Revoke the OpenWeatherMap key** in the comment at `OpenWeatherMapForecast.cpp:41`, if it is
      real, then remove the comment. It is in git history, so deleting the line is not enough.
- [ ] Install PlatformIO, build both environments, and record RAM/flash use here.
- [ ] Pin the `atmelavr` platform version so builds are repeatable.

## Phase 1: bugs

Write a failing test first wherever Phase 2 makes that possible.

High: wrong data on screen, or memory corruption
- [ ] **Clock jumps backwards** (`HTTP_TIME_CLIENT` only). `HTTPTimeClient::getEpochTime()` returns the
      last fetched value without adding elapsed time, and `updateSystemTime()` passes it to `setTime()`
      on every refresh. A refresh 23 minutes after a fetch sets the clock back 23 minutes. Return
      `epochTime + (millis() - lastUpdate) / 1000`. May explain the TODO at `ApplicationHelper.cpp:160`.
- [ ] **Out-of-bounds read** at `main.cpp:473`. `i < HOURLY_MAX_FORECASTS || !found` never stops at the
      end of the array; it should be `&&`. Reachable after a failed fetch. Also skip the slot rotation
      entirely when the fetch failed.
- [ ] **West is missing from `WIND_DIR`** (`DisplayWeather.h:89`). `WD13` was left out, so W shows as
      WNW, WNW as NW, NW as NNW, and NNW reads a null pointer.
- [ ] **UTC used as local time.** Forecast headers (`DisplayWeather.cpp:814-825`) and tide times
      (`:868-873`) print UTC hours. `main.cpp:466` compares local `now()` with a UTC timestamp, and
      `main.cpp:419` formats local time with a `Z` suffix for the tide query. Keep a UTC clock and
      convert only for display.
- [ ] **Failed requests count as success.** The clients never check the HTTP status or whether any data
      was parsed, so a 401 or an empty reply shows green.
- [ ] **Tide height overflow.** `height[6]` (`DisplayWeather.cpp:875`) is too small for `10.00m` or
      `-0.50m`. Tides over 10 m do occur in the Bay of Fundy.

Medium
- [ ] Tides are missing from the update condition at `main.cpp:357-359`, so they wait for another
      refresh. On reconnect, `main.cpp:349` sets `tidesHiLoUpdated` where it should set `updateTidesHiLo`.
- [ ] Update flags are cleared even when a fetch fails, so the next try is 23 to 125 minutes away. Add a
      short retry with backoff. `updateSuccessed` is stored but never read.
- [ ] Fetches still run while WiFi is down, until the 5-minute reconnect check. Gate on the connection.
- [ ] Noon and midnight tides print as `0:xx` (`hour % 12`, `DisplayWeather.cpp:871`).
- [ ] `TEMP_HOT_COLOR` is unreachable in metric (`:512-519`; test `> 26` before `> 16`). In imperial,
      the `temperature > 65` guard (`:524`) skips the cold and cool colours.
- [ ] The SHT3x reader sets `IsUpdated = true` even when the reading is NaN (`ApplicationSensor.cpp:153`).
      In the BME280 and DHT readers a later good value hides an earlier failure. Humidity offsets can
      exceed 100%, so clamp.
- [ ] Unbounded `strcpy` from JSON into `icon[4]`, `main[16]`, `description[32]`, `cityName[32]` and
      others. Long or translated text overflows. `ssidInfo[34]` overflows for SSIDs over 22 characters.
- [ ] `colorLerp` takes `int8_t alpha` for 0-255 values and overflows 16-bit `int`. Changing only the
      parameter type makes the overflow worse; use `uint8_t` with `uint16_t` maths.

Low
- [ ] `sprintf_P` uses `header` as both source and destination (`DisplayWeather.cpp:821`).
- [ ] `DisplayControl::update()` narrows elapsed time to `int8_t`, which wraps after slow draws.
- [ ] `lib/OpenWeatherMap/library.json` has the tide library's name.
- [ ] The unused `HAVE_SERIAL1` block does not compile (missing semicolon, `main.cpp:36`). Remove it.

## Phase 2: local testing without hardware

1. **Compile checks.** Build both environments with the example settings. Add `#error` checks for the
   flag rules above.
2. **Unit tests on the PC.** Add `[env:native]` (`platform = native`, Unity) and run
   `pio test -e native`. On Windows this needs a GCC such as MinGW on the PATH. Move logic into files
   with no Arduino includes, taking the time as a parameter:

   | Extract | Cases to cover |
   |---|---|
   | HTTP date parsing, elapsed time | leap years, bad month, clock keeps advancing, `millis()` rollover |
   | Hourly slot rotation | first run, normal shift, no later slot, failed fetch |
   | Interval timers, retry | first run, rollover, backoff |
   | Wind direction | all 16 points, 359 degrees |
   | Temperature/humidity colours, 12-hour time | each threshold, noon, midnight |
   | Tide date parsing and formatting | negative, 10 m and over, short strings |
   | Touch zones, `colorLerp`, sensor calibration | edges, alpha 0/128/255, NaN, over 100% |

   Use fixed-width types: `long` is 64-bit on Linux, which breaks the `LONG_MIN` timer trick.
3. **JSON client tests.** Save real responses (keys removed) in `test/fixtures/` and feed them through
   the listeners with a small stub for `String` and `F()`. Include a 401 body, a truncated body, long
   descriptions and empty tides.
4. **CI.** GitHub Actions: native tests plus both firmware builds on each push.
5. **Hardware checklist.** Keep a short manual list for display, touch, sensors and WiFi reconnect.

## Phase 3: code paths

- [ ] **One HTTP/JSON fetch function.** The same `doUpdate()` loop is copied in four clients. The shared
      one should check the status, stop at `Content-Length`, handle chunked replies and bound the time.
- [ ] **Remove the idle wait.** Requests use keep-alive and then poll 100 times at 25 ms, adding about
      2.5 s each. That counter also never resets, so a slow reply can be cut short.
- [ ] **One ThingSpeak request, not five.** Each `readFloatField` is a separate request, only the last
      status is checked, and only temperature and humidity are displayed. Try `readMultipleFields`.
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

Phase 0, then the native test setup, then the High bugs with tests, then the README. After that, the
Medium bugs and the shared fetch function, and the remaining refactors last.
