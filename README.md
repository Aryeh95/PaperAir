# PaperAir

An air quality display for the living room, built on the **Seeed Studio XIAO ePaper Display Board EE05** and
its 4.26" 800×480 e-paper panel, with its own [sensor board](hardware/ee05_sensor_board) and
[3D-printed enclosure](enclosure/ee05).

![PaperAir on a desk, showing "The air is fresh."](photos/front.jpg)

Most air monitors show a wall of numbers. PaperAir says in plain words whether to do anything,
shows the reading behind that advice large with its last 24 hours, plots three more readings
beside it, and keeps the rest in a quiet line along the bottom. Which readings get a plot, and how
far back the plots go, is set on the settings page.

![Open a window · CO₂ is rising](preview/ee05/co2.png)

| | |
|---|---|
| ![The air is fresh](preview/ee05/fresh.png) | ![Run the air purifier](preview/ee05/particles.png) |
| ![Keep the windows shut](preview/ee05/smoke_outside.png) | ![24-hour trends](preview/ee05/trends.png) |

These pictures come from the EE05 optical desktop simulator (`preview/ee05_sim/sim_ee05.py`), which
runs the same 800×480 drawing code and five grey levels as the device and models the
4.26" panel's measured reflectances (`measured_426_custom.json`).

## Pages and display settings

Press **PAGE** for 24-hour trends, last night's report and a side-by-side PM2.5 comparison.
**Settings → Display** has a layout preview, independent trend charts and three footer options.
The default footer includes temperature and humidity. Check the temperature offset after fitting the enclosure.

| Overnight report | Indoor and outdoor particles |
|---|---|
| ![Overnight](preview/ee05/morning.png) | ![Comparison](preview/ee05/compare.png) |
| ![Several active alerts](preview/ee05/multiple.png) | ![Optional sensor warming](preview/ee05/warming.png) |

**Settings → Air quality** has room presets, editable action levels and sleep hours in local time.
Changing a preset updates the form. Review those values and save to apply them.
The presets are display and alert preferences. They leave the urgent thresholds unchanged.
The overnight report uses available five-minute samples and shows coverage. A previous-night comparison
appears after two consecutive reports for the same sleep schedule. The clock must be synced.
If you change the sleep hours or CO₂ limit once that night has left the 24-hour history, the report keeps
the old ones until the next morning.

A solid bar marks an action and an inverted headline marks an urgent alert. The dotted area of each large
plot marks sleep hours. The small number after a slash is the action level. Arrows indicate a meaningful
change over 15–30 minutes of continuous readings. A rapid CO₂ drop is a sign of clearing air.
When several readings need attention the headline prioritizes one and the detail lists the others.

What changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## What it tells you

The headline is always one thing to do, most urgent first:

| Situation | Headline | Limit |
|---|---|---|
| CO₂ very high | Open a window now. | 1,500 ppm |
| Lots of fine particles | Run the air purifier. | PM2.5 35.5 µg/m³ |
| Formaldehyde high (with an SFA40) | Air out the room. | 80 ppb |
| Fine particles up | Run the air purifier. | PM2.5 15 µg/m³ |
| Strong smells or fumes | Air out the room. | VOC index 250 |
| Gas stove fumes | Turn on the kitchen fan. | NOx index 50 |
| CO₂ building up | Open a window. | 1,000 ppm |
| High outdoor AQI | Keep the windows shut. | outdoor AQI above 150 |
| A little above usual | The air is fine. | CO₂ 800, PM2.5 9, HCHO 40, VOC 150, NOx 20 |
| Otherwise | The air is fresh. | |

Outdoor air changes the advice. When outdoor AQI or particles are high, "Open a window" becomes "Air out briefly".
For indoor particles, it suggests opening a window only when the outside air is cleaner.

Advice appears as soon as a limit is passed, but the reading has to drop a little below the limit
before it goes away (CO₂ to 960 ppm for "Open a window", for example). That stops the headline
flipping back and forth. If the SEN66 reports a fault, such as a stuck fan, "The air is fresh" or
"The air is fine" becomes "Check the sensor."

Where the limits come from:
- **CO₂:** German Federal Environment Agency guidance.
- **PM2.5:** US EPA AQI breakpoints and the WHO 2021 24-hour guideline.
- **Formaldehyde:** Health Canada and the WHO.
- **VOC and NOx:** Sensirion's index scales.

The defaults are in [alerts.h](lib/air/src/alerts.h). [advice.h](lib/air/src/advice.h) turns the assessment into words.

## Hardware

- **Seeed Studio XIAO ePaper Display Board EE05** (XIAO ESP32-S3 Plus, 16 MB flash, 8 MB octal PSRAM) + **Seeed 4.26" 800×480 e-paper panel** (Good Display `GDEQ0426T82`).
- **PaperAir EE05 B2B Sensor Carrier** ([`hardware/ee05_sensor_board/`](hardware/ee05_sensor_board)): custom 2-layer PCB (single-sided JLCPCB Economic PCBA) that plugs into the XIAO ESP32-S3 Plus 30-pin B2B header with a dedicated 3.3 V 500 mA sensor LDO, 4.7 kΩ I2C pull-ups, JST-GH socket for the SEN66, and 1×4 header for the SFA40. *(Alternatively, wire an Adafruit 6331 breakout to the EE05 D4/D5 extension port and build with `-DEE05_EXT_I2C`.)*
- **Sensirion SEN66**: PM1 to PM10, CO₂, VOC and NOx index, temperature and humidity.
- **Sensirion SFA40** (optional): formaldehyde. PaperAir finds it at startup. Without one, the
  formaldehyde reading and its chart are left out. Once detected, the SFA40 reports **warming up** until
  valid data arrives, **out of range** for its status flag or **not responding** after 30 seconds
  without a reply. The dashboard and MQTT expose the same status. The firmware retries communication.
  A sensor that never responds at startup is indistinguishable from an absent sensor.

### Parts

**Disclosure:** links marked † are affiliate links (AliExpress and Seeed Studio). If you buy through them, this project's
author may earn a commission at no extra cost to you. The other links earn nothing.

| Part | Qty | Where | Get the right one |
|---|---|---|---|
| Seeed Studio EE05 board | 1 | [AliExpress †](https://s.click.aliexpress.com/e/_c3gbjVtI) · [Seeed †](https://www.seeedstudio.com/XIAO-ePaper-Display-Board-EE05-p-6755.html?sensecap_affiliate=CriJ13z&referring_service=link) | With the 24-pin FPC adapter and extension cable, which this build uses |
| 4.26" e-paper panel, 800×480 | 1 | [AliExpress †](https://s.click.aliexpress.com/e/_c3VUx4WU) · [Seeed †](https://www.seeedstudio.com/4-26-Monochrome-SPI-ePaper-Display-p-6398.html?sensecap_affiliate=CriJ13z&referring_service=link) | Black and white, `GDEQ0426T82`, bare panel with a 24-pin cable |
| Sensirion SEN66 | 1 | [Sensirion](https://sensirion.com/products/catalog/SEN66) | SEN66, not the SEN63C, SEN65 or SEN68 |
| SEN66 cable | 1 | [AliExpress †](https://s.click.aliexpress.com/e/_c3MarWRm) | Choose GH 1.25 mm, 6-pin, 100 mm, connectors on both ends, **opposite** direction. The other direction swaps SDA and SCL |
| SFA40 breakout (optional) | 1 | [AliExpress †](https://s.click.aliexpress.com/e/_c3fcLPo8) · [Sensirion](https://sensirion.com/products/catalog/SFA40) (sensor only) | Marked **SFA40 HCHO Sensor V2.0** on the back, about 17 × 15 mm, with four pads in a row: Vcc, Gnd, SDA, SCL (the same order as the carrier). The enclosure is shaped for it; others may not fit |
| Sensor carrier PCB | 1 | [Make it from these files](hardware/ee05_sensor_board) | |
| M3×5.7 heat-set inserts | 4 | [CNC Kitchen](https://cnckitchenus.store/products/heat-set-insert-m3-x-5-7-100-pieces) | Pack of 100 |
| M2×3 heat-set inserts | 11 | [CNC Kitchen](https://cnckitchenus.store/products/heat-set-insert-m2-x-3-100-pieces) | Pack of 100 |
| Screws | | | 4× M3×20, 9× M2×5 and 2× M2×10; [where each one goes](enclosure/ee05/README.md#hardware-bom-cnc-kitchen-heat-set-inserts) |

### Wiring

Both sensors share the board's I2C bus:

| Sensor carrier (default) | Extension port (`-DEE05_EXT_I2C`) | SEN66 | SFA40 |
|---|---|---|---|
| 3V3 (`U1` LDO, `GPIO16` EN) | 3V3 | VDD | VDD |
| GND | GND | GND | GND |
| GPIO17 (SDA) | GPIO5 (D4 / SDA) | SDA | SDA |
| GPIO18 (SCL) | GPIO6 (D5 / SCL) | SCL | SCL |

The addresses don't clash (SEN66 `0x6B`, SFA40 `0x5D`). The SEN66 has a fan and a CO₂ sensor, so it draws more current than most I2C parts—power it from a 3.3 V supply rail (the B2B carrier's dedicated LDO or a 3.3 V supply pin), not a GPIO.

Pull-ups: the B2B carrier already has them (4.7 kΩ). If using `-DEE05_EXT_I2C` on the EE05's D4/D5 header, provide external pull-ups (e.g., an Adafruit SEN6x breakout's 10 kΩ ones or 4.7 kΩ to 3.3 V).

### The screen

New numbers appear at most once a minute; new advice and button presses show straight away.

An update takes about a second and doesn't flash: the driver
([`src/epd_ee05.cpp`](src/epd_ee05.cpp)) uses its own waveforms for five solid greys and only drives
the pixels that changed. Once an hour, or when you press **REFRESH**, a full black-and-white refresh
clears any ghosting.

### Enclosure

| | |
|---|---|
| ![The back, with the vents and the sensor openings](photos/back.jpg) | ![Inside: the SFA40 and SEN66 above, the sensor carrier on the EE05 below](photos/inside.jpg) |

![The enclosure from the front and the back, and exploded to show the parts inside](enclosure/ee05/render.png)

The **15° desktop enclosure** ([`enclosure/ee05/`](enclosure/ee05)) is 119×84 mm, prints without
supports, and holds the panel, the EE05, the sensor carrier and both sensors. USB-C is on the left,
**REFRESH** and **PAGE** are on top, and the sensors breathe through the back. It needs heat-set
inserts (4× `M3×5.7`, 11× `M2×3`); its README has the full parts list and assembly notes.

An earlier design that reuses the frame from Seeed's EN05 kit is in [`enclosure/`](enclosure).

## Setting it up

1. Install [PlatformIO](https://platformio.org/install) (the VS Code extension or the command line).
2. Connect the board by USB and run `pio run -e ee05 -t upload`. Use `pio device monitor` to watch the
   log.
3. The screen says "Set me up" and PaperAir opens a Wi-Fi hotspot called **PaperAir-Setup**
   (password `paperair`). Join it with a phone; the settings page opens by itself (or go to
   http://192.168.4.1/). Pick your Wi-Fi, enter its password, and fill in:
   - a PurpleAir read key and the sensor index of a PurpleAir sensor near you, plus a backup if you
     like
   - an AirNow key and your ZIP code, used as the fallback
   - °F or °C, the 12/24-hour clock, the time zone, and a password for the web page
   - a static IP address if you want one (DHCP otherwise), and whether to roam on a mesh
     network (join the strongest access point, and move when the signal gets weak)
   - the main screen's plots: the big one (automatic: CO₂ until another reading needs attention,
     or a reading of your choice), the three beside it, and 6, 12 or 24 hours
   - whether CO₂ and the VOC index may change the advice

   Save, and PaperAir joins your network. Everything is kept in flash on the device, so a
   `git pull` and a new upload never touch it.

You can skip the hotspot by copying `include/secrets.example.h` to `include/secrets.h` and
filling it in before uploading; those become the defaults. `secrets.h` is ignored by git, so
none of it leaves your computer. [`include/config.h`](include/config.h) has the rest: flipping the
screen and how often it refreshes, among other things.

### The web page

On your network, open **http://paperair.local/** (or the IP address from the serial log) and sign
in with the web password. Tap a reading to chart it, then choose a time span or overlay another reading.
The dashed blue line uses its own scale for a different metric and the same scale for the previous day.
Hover or touch the chart for exact values. **Mark now** adds an event to this browser's local history
(up to 100 events). Above-target times are estimates based on interval averages. The newest five-minute
average updates with the dashboard. The page also shows outdoor air and the
device's state. Buttons refresh the screen, switch its page, download the history as CSV, and
restart. **Settings** changes everything the setup hotspot did, with a Wi-Fi scan, and can open the
hotspot again.

Other things on the network can read the same data, sending the web password as a bearer token:

```
curl -H "Authorization: Bearer <password>" http://paperair.local/api/now
curl -H "Authorization: Bearer <password>" http://paperair.local/api/history
```

`/api/now` has the readings, advice, outdoor air and device state; `/api/history` the 24 hours at
5-minute steps, oldest first. `/history.csv` is the same as a spreadsheet.

Longer ranges need a synced clock and accumulate on the device. The archive uses completed UTC intervals.
A partial interval averages the samples available. Missing intervals are gaps.

| Range | Interval | Endpoint |
|---|---|---|
| 7 days | 30 minutes | `/api/archive?interval=1800` |
| 30 days | 2 hours | `/api/archive?interval=7200` |
| 365 days | 1 day | `/api/archive?interval=86400` |

Each row contains CO₂, PM1, PM2.5, PM10, VOC, NOx, HCHO, temperature and humidity in that order.
The `end` field gives the Unix time at the end of the last interval. **Test saved connection** checks
the configured outdoor provider chain or sends a test message to the saved MQTT broker.

### Home Assistant

PaperAir talks to Home Assistant over MQTT and announces itself, so it shows up as a device with no
YAML to write:

1. In Home Assistant, install the **Mosquitto broker** add-on and add the **MQTT** integration.
2. Make a Home Assistant user for PaperAir (Settings → People → Users), for example `paperair`.
   Mosquitto accepts Home Assistant users as broker logins.
3. On PaperAir's settings page, under **Home Assistant**, enter Home Assistant's IP address as the
   broker, port 1883, and that user and password. Save.

Within a few seconds a **PaperAir** device appears under the MQTT integration with CO₂, PM1, PM2.5,
PM10, VOC and NOx index, formaldehyde (with an SFA40), temperature, humidity, indoor and outdoor
AQI, outdoor PM2.5, the advice headline, an **Air status** of `starting` / `no_sensor` / `fresh` /
`fine` / `act` / `urgent` for automations, a **Sensor fault** entity for the SEN66, and the Wi-Fi signal. Three buttons refresh the screen,
switch its page and restart it. Readings are sent every 30 seconds; if PaperAir goes offline its
sensors show as unavailable. The device card on the web page shows whether it is connected.

Discovery also includes a display page selector, 30-minute changes, consecutive minutes above each target,
outdoor data age, active alerts, ventilation advice and outdoor preference. For a fitted SFA40, see
**SFA40 status**. Use the device's existing `paperair/<id>` prefix for optional automation inputs.

| Topic suffix | Active payload |
|---|---|
| `/input/window` | `OPEN` |
| `/input/purifier` | `ON` |
| `/input/hvac` | `ON` |

Publish on change and at least every four minutes, without retaining the message.
Send `OFF` to clear. Inputs expire after five minutes. The page command accepts
`main`, `trends`, `morning` and `compare` on `/cmd` in addition to the existing commands.

### Updating over Wi-Fi

Once it's on the wall you don't need the cable. After a `git pull`, either

- `pio run -e ee05-ota -t upload` sends the new firmware to `paperair.local` with the web
  password (`PAPERAIR_PASSWORD=... ` in front if you changed it on the settings page, and
  `PAPERAIR_HOST=192.168.1.50` if mDNS doesn't resolve on your computer), or
- build with `pio run -e ee05`, then on the settings page choose `.pio/build/ee05/firmware.bin`
  under **Firmware** and press Install.

The settings and the 24-hour history stay. So does what the SEN66 has learnt about
VOCs, if it was off for less than 10 minutes. A new firmware runs as "not confirmed" until it has
answered a web request and run for half a minute (or run for five minutes); if it crashes or
restarts before that, the bootloader goes back to the previous one. The previous firmware stays in
the other flash slot, and **Boot the previous firmware** on the settings page gets it back at any
time.

### Setup mode

The hotspot opens by itself when there is no Wi-Fi saved, when joining keeps failing for 3
minutes, or when the **REFRESH** button (`KEY2`) is held for 3
seconds (hold it again, or wait 15 minutes, to close it). Initial and manual setup show instructions. During automatic recovery, the indoor advice stays visible and outdoor data expires after an hour.

### Buttons

| Button | Does |
|---|---|
| **PAGE** (`KEY3`, GPIO8) | Cycle through Main, Trends, Morning and Compare. Return to Main automatically after 2 minutes. |
| **REFRESH** (`KEY2`, GPIO3) | A full refresh to clear any ghosting (one also happens every hour). Held for 3 seconds: open or close the setup hotspot. |

The 24-hour history is saved to flash every 5 minutes and comes back after a restart or a power
cut, with a gap for the time it was off.

If the storage can't be read, the device card on the web page says so and offers **Format storage**.
It tries to read the storage again first and erases the saved history and archives only if that fails.
Settings are kept.

### If the SEN66 stops answering

After two minutes without an initial response, the display prompts you to check the cable. PaperAir keeps trying to start it again. With the sensor carrier it also turns the sensors'
power off and on after a minute without readings, then waits longer between each try. The SFA40 is on
the same supply, so formaldehyde takes about 10 minutes to come back after that.

### Temperature offset

Once the SEN66 is in its enclosure, compare its temperature with a thermometer for an hour. Put the
adjustment in the settings page (or `kTemperatureOffsetC` in `config.h`, for example `-2.0` if it
reads 2 °C warm). Humidity is corrected to match.

## Simulator checks

After building EE05, run `python preview/ee05_sim/sim_ee05.py --check` with NumPy and Pillow
installed to compare the rendered pages to the committed previews. Omit `--check` to regenerate them.
For the local web simulation, install Playwright, run `python -m playwright install chromium`
and then `python tools/sim_web.py`. Screenshots go to `.pio/web-preview/`. The build embeds
the files in `web/` with `tools/web_assets.py`. No separate filesystem upload is needed.

## Outdoor air

AirNow's overall AQI can be driven by ozone or PM10. Low particle levels alone cannot make high
overall AQI count as clean. AirNow PM2.5 is an estimate derived from its particle AQI.


PaperAir tries three sources in order:

1. The main PurpleAir sensor.
2. The backup PurpleAir sensor.
3. AirNow.

The first recent, sensible reading wins. PurpleAir readings get the US EPA correction
(Barkjohn et al. 2021, with the smoke extension used on the AirNow Fire and Smoke Map). PaperAir
skips a PurpleAir sensor when it:
- is marked as indoor
- hasn't reported for 30 minutes
- has two laser channels that disagree

Outdoor air is fetched every 10 minutes, which is about 4,300 PurpleAir requests a month.

## Working on it

```sh
pio test -e native                    # unit tests for the maths, parsing and advice
python preview/ee05_sim/sim_ee05.py   # redraw preview/ee05/*.png with the EE05 4.26" optical simulator
pio run -e ee05-testcard -t upload    # show the EE05 panel's grey levels, to measure or compare them
python tools/make_fonts.py            # regenerate the fonts after changing a size (needs pillow and fonttools)
```

| Folder | Holds |
|---|---|
| `lib/air` | Plain C++ with no hardware: AQI, EPA correction, humidity compensation, PurpleAir and AirNow parsing, the 24-hour history and its save format, the Sensirion protocol checks, and the advice. It's all tested on a PC. |
| `lib/ui` | The screens, drawn with M5GFX into an 800×480 canvas. The device and the desktop simulator share this code. |
| `src` | The device: the EE05 panel driver (`epd_ee05`), sensor drivers, Wi-Fi and outdoor air, buttons, and refresh scheduling. |
| `preview` | Pictures of the screens (`preview/ee05/`) and the simulator that draws them (`preview/ee05_sim/`). |
| `hardware` | The EE05 sensor carrier: KiCad files, and what JLCPCB needs to make it. |
| `photos` | Photos of a finished PaperAir. |
| `enclosure` | The printable cases and the scripts that make them. |
| `diag` | Test programs, such as the grey-level test card. |

## PaperDIY (end of life)

PaperAir started on the **M5Stack PaperDIY** (K159-B, 4.7" 960×540). That version is no longer
developed or tested, but its code and cases are still here for anyone who has built one:

- **Firmware:** `pio run -e paperdiy -t upload` over USB, or `paperdiy-ota` over Wi-Fi.
- **Wiring:** SDA to `G41`, SCL to `G42`, plus 3V3 and GND. The board has its own pull-ups.
- **Buttons:** `G4` is PAGE and `G3` is REFRESH.
- **Cases:** a saddle, a slim frame and a desk stand, in [`enclosure/`](enclosure).
- **Screens:** the 960×540 pictures are in [`preview/`](preview). `pio run -e preview -t exec` redraws
  them (needs SDL2).

## Licence

The code is under the MIT licence; see [LICENSE](LICENSE).

The fonts are [Fraunces](https://github.com/undercasetype/Fraunces) and
[Manrope](https://github.com/googlefonts/manrope), under the SIL Open Font License 1.1. Their
licence texts are in [`fonts/`](fonts). The bitmap versions in `lib/ui/src/fonts` are made from
them with `tools/make_fonts.py` and carry the same licence.
