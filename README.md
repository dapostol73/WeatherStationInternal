# WeatherStationInternal

Firmware for an indoor weather station: an Arduino Mega 2560 with a colour touch screen, an indoor
sensor, and an ESP8266 for WiFi. It cycles through these screens:

- **Current weather** and **forecasts** from [OpenWeatherMap](https://openweathermap.org/api): the next
  three 6-hour slots, and four days
- **Indoor and outdoor** temperature and humidity, with outdoor readings from a
  [ThingSpeak](https://thingspeak.mathworks.com) channel
- **High and low tides** from the Canadian Hydrographic Service

It shows either the outdoor sensor or the tides, depending on which version you build.

## Versions

| | `mega_nt35510` (default) | `mega_ili9488` |
|---|---|---|
| Display | NT35510, 800x480, 16-bit | ILI9488, 480x320, 8-bit |
| Indoor sensor | SHT3x | BME280 |
| Extra screen | Outdoor sensor (ThingSpeak) | Canadian tides |
| Time from | NTP | HTTP `Date` header |
| Time zone | Pacific, fixed at UTC-7 | Atlantic, with daylight saving |
| ESP8266 firmware | Espressif AT 1.7 | ESP_ATMod |

To mix features, see [Build flags](#build-flags).

## Hardware

- Arduino Mega 2560
- One of the displays above, with resistive touch
- SHT3x, BME280 or DHT22 sensor
- ESP8266, either separate or built into the Mega board

| Part | Mega pins |
|---|---|
| ESP8266 | `Serial3`: 14 (TX3) to ESP RX, 15 (RX3) to ESP TX, 115200 baud |
| SHT3x (0x44) or BME280 (0x76) | I2C: 20 (SDA), 21 (SCL) |
| DHT22 | 13 |
| Touch | CS 53, CLK 52, DIN 51, DOUT 50, IRQ 44 |
| Display control | DC 38, WR 39, CS 40, RST 41, RD 43 |
| Display data | D0-D7: 37 down to 30. D8-D15 (NT35510 only): 22 to 29 |

> The ESP8266 uses 3.3 V logic and the Mega uses 5 V. Unless your board already handles this, use a
> level shifter, and a 3.3 V supply that can power the ESP8266.

## Setup

### 1. Flash the ESP8266

| Version | Firmware |
|---|---|
| `mega_nt35510` | Espressif AT 1.7, from the [ESP8266 NonOS SDK](https://github.com/espressif/ESP8266_NONOS_SDK/tree/master/bin). See these [flashing notes](https://github.com/espressif/ESP8266_NONOS_SDK/issues/179#issuecomment-461602640). |
| `mega_ili9488` | [ESP_ATMod](https://github.com/dapostol73/ESP_ATMod). The tides service needs its modern SSL support. |

If the module won't connect after flashing, reset it to factory defaults once: uncomment
`#define RESET_ESPAT_MODULE` in `src/NetworkManager.h`, upload, let it start, then comment it out and
upload again.

### 2. Get the code

Install [PlatformIO](https://platformio.org/install), either the VS Code extension or the command line,
then:

```
git clone https://github.com/dapostol73/WeatherStationInternal.git
cd WeatherStationInternal
```

### 3. Add your settings

Copy `src/UserSettings.Example.h` to `src/UserSettings.h` and fill it in. Git ignores this file, so your
details stay private. You will need:

| Setting | Where to find it |
|---|---|
| WiFi name and password | 2.4 GHz networks only. Names are case-sensitive. |
| OpenWeatherMap app ID | [API keys](https://home.openweathermap.org/api_keys) in your account |
| OpenWeatherMap location | The city ID: the number at the end of the city's page address on openweathermap.org |
| ThingSpeak channel ID | Your channel's page. The channel must be public. The API keys are not used. |
| Tide station ID | The long `id`, not the 5-digit station code (see below) |

To find a tide station ID, look up the code on [tides.gc.ca](https://tides.gc.ca/en/stations), then open
this address with your code and copy the station's `id`:

```
https://api-iwls.dfo-mpo.gc.ca/api/v1/stations?code=00490
```

You can list several locations in `AppSettings`. At startup, the station uses the one with the strongest
WiFi signal.

The outdoor sensor screen expects these ThingSpeak fields: 1 temperature (°C), 2 humidity (%), 3 light,
4 pressure, 5 altitude. Only the first two are required and displayed.

### 4. Build and upload

Set `upload_port` and `monitor_port` in `platformio.ini` to your board's port, or remove both lines to
let PlatformIO detect it. Then:

```
pio run -e mega_nt35510 -t upload
```

Use `mega_ili9488` for the other version. If `pio` isn't found, use the PlatformIO buttons in VS Code, or
the full path: `~/.platformio/penv/Scripts/pio` on Windows, `~/.platformio/penv/bin/pio` elsewhere.

## Using it

The screens change about every 30 seconds. Touch areas:

| Touch | Action |
|---|---|
| Right side | Next screen |
| Left side | Previous screen |
| Top middle | Update everything now |

The letters at the top left are green if the last update worked and red if it didn't:

| Letter | Data | Updates every |
|---|---|---|
| E | Outdoor (external) sensor. Always red in the tides version. | 11 minutes |
| C | Current weather | 23 minutes |
| H | Hourly forecast | 65 minutes |
| F | Daily forecast | 125 minutes |

Tides update every 30 minutes and the indoor sensor every minute. A failed update keeps the old data and
is tried again after 5 minutes.

## Build flags

Set these under `build_flags` in `platformio.ini`. Uncomment or edit the existing lines; adding a second
`build_flags` entry would replace the required ones.

| Flag | Purpose |
|---|---|
| `DISPLAY_NT35510`, `DISPLAY_ILI9488` | Display. Choose one. |
| `SHT_3X`, `BME_280`, `DHT_22` | Indoor sensor. Choose one. |
| `TIMEZONE_PACIFIC`, `TIMEZONE_ATLANTIC` | Time zone. Choose one. Add others in `src/ApplicationHelper.cpp`. |
| `THINGSPEAK_SENSOR` | Outdoor sensor screen. Not with `CANADIAN_TIDES`. |
| `CANADIAN_TIDES` | Tides screen. Needs ESP_ATMod and `HTTP_TIME_CLIENT`, and is only drawn on the ILI9488. |
| `HTTP_TIME_CLIENT` | Gets the time over HTTP instead of NTP. Required with ESP_ATMod, which has no UDP. |
| `SERIAL_LOGGING` | Prints progress and errors over USB at 115200 baud. |

The code doesn't check these combinations.

The indoor sensors are corrected by fixed offsets that were measured for the original stations. Compare
yours with a thermometer and adjust the `*_TEMPOFFSET` and `*_HMDOFFSET` values in
`src/ApplicationSensor.cpp`.

## Troubleshooting

Turn on `SERIAL_LOGGING`, upload, and run `pio device monitor`. The log includes your WiFi
name, nearby networks and MAC address, but no passwords or keys.

| Problem | Try |
|---|---|
| `Communication with WiFi module failed!` | Check the ESP8266 wiring, power and firmware, and that it runs at 115200 baud. |
| `returned status 3` | The WiFi connection failed. Check the name, password and that the network is 2.4 GHz. |
| `incomplete response, status 401` | OpenWeatherMap rejected the app ID. New keys can take a while to start working. |
| `incomplete response, status 0` | No reply. Check the internet connection. |
| `Problem reading channel` | Check the ThingSpeak channel ID, that the channel is public, and that its latest entry has temperature and humidity. |
| Wrong time | Check the time zone flag, and use `HTTP_TIME_CLIENT` with ESP_ATMod. |
| Touches land in the wrong place | Adjust the calibration in `lib/LCDWIKI_TOUCH/cali_para.h`. |

## Development

The calculations in `src/ApplicationHelper.*` have unit tests that run on a PC. They need GCC on the PATH:

```
pio test -e native
```

[CLAUDE.md](CLAUDE.md) has a map of the code, its conventions and the list of planned improvements.

## Licence and credits

[MIT](LICENSE), copyright Demetrius Apostolopoulos. The code in `lib/` has its own licences:

- `OpenWeatherMap` is based on work by [ThingPulse](https://thingpulse.com) (MIT)
- `LCDWIKI_TOUCH` is the LCDWIKI touch driver

WiFi uses [WiFiEspAT](https://github.com/jandrassy/WiFiEspAT), and drawing uses
[Arduino_GFX](https://github.com/moononournation/Arduino_GFX).
