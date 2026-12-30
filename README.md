# PaperAir

An air quality display for the living room, on the **Seeed Studio XIAO ePaper Display Board EE05** (4.26" 800×480 e-paper panel) or the **M5Stack PaperDIY** (4.7" 960×540 e-paper panel).
The EE05 version has its own [sensor board](hardware/ee05_sensor_board) and [3D-printed enclosure](enclosure/ee05), and is the one to build if you're starting from scratch.

Most air monitors show a wall of numbers. PaperAir says in plain words whether to do anything,
shows the reading behind that advice large with its last 24 hours, plots three more readings
beside it, and keeps the rest in a quiet line along the bottom. Which readings get a plot, and how
far back the plots go, is set on the settings page.

![Open a window: CO₂ has been building for about 2 hours](preview/ee05/co2.png)

| | |
|---|---|
| ![The air is fresh](preview/ee05/fresh.png) | ![Run the air purifier](preview/ee05/particles.png) |
| ![Keep the windows shut](preview/ee05/smoke_outside.png) | ![24-hour trends](preview/ee05/trends.png) |

These pictures come from the EE05 optical desktop simulator (`preview/ee05_sim/sim_ee05.py`), which
runs the same 800×480 drawing code and five grey levels as the device and models the
4.26" panel's measured reflectances (`measured_426_custom.json`). The PaperDIY's 960×540
versions are in [`preview/`](preview).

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
| Smoke outside | Keep the windows shut. | outdoor AQI above 150 |
| A little above usual | The air is fine. | CO₂ 800, PM2.5 9, HCHO 40, VOC 150, NOx 20 |
| Otherwise | The air is fresh. | |

Outdoor air changes the advice. When it's smoky outside, "Open a window" becomes "Air out briefly".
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

They're all in [`lib/air/src/advice.h`](lib/air/src/advice.h) if you'd like to change them.

## Hardware

- **Seeed Studio XIAO ePaper Display Board EE05** (XIAO ESP32-S3 Plus, 16 MB flash, 8 MB octal PSRAM) + **Seeed 4.26" 800×480 e-paper panel** (Good Display `GDEQ0426T82`), or **M5Stack PaperDIY** (K159-B, 4.7" 960×540).
- **PaperAir EE05 B2B Sensor Carrier** ([`hardware/ee05_sensor_board/`](hardware/ee05_sensor_board)): custom 2-layer PCB (single-sided JLCPCB Economic PCBA) that plugs into the XIAO ESP32-S3 Plus 30-pin B2B header with a dedicated 3.3 V 500 mA sensor LDO, 4.7 kΩ I2C pull-ups, JST-GH socket for the SEN66, and 1×4 header for the SFA40. *(Alternatively, wire an Adafruit 6331 breakout to the EE05 D4/D5 extension port and build with `-DEE05_EXT_I2C`.)*
- **Sensirion SEN66**: PM1 to PM10, CO₂, VOC and NOx index, temperature and humidity.
- **Sensirion SFA40** (optional): formaldehyde. PaperAir finds it at startup. Without one, the
  formaldehyde reading and its chart are left out.

Both sensors share the board's I2C bus:

| EE05 (B2B Carrier, default) | EE05 (`-DEE05_EXT_I2C`) | PaperDIY | SEN66 | SFA40 |
|---|---|---|---|---|
| 3V3 (`U1` LDO, `GPIO16` EN) | 3V3 | 3V3 | VDD | VDD |
| GND | GND | GND | GND | GND |
| GPIO17 (SDA) | GPIO5 (D4 / SDA) | G41 (SDA) | SDA | SDA |
| GPIO18 (SCL) | GPIO6 (D5 / SCL) | G42 (SCL) | SCL | SCL |

The addresses don't clash (SEN66 `0x6B`, SFA40 `0x5D`). The SEN66 has a fan and a CO₂ sensor, so it draws more current than most I2C parts—power it from a 3.3 V supply rail (the B2B carrier's dedicated LDO or a 3.3 V supply pin), not a GPIO.

Pull-ups: both the B2B carrier (4.7 kΩ) and the PaperDIY already have them. If using `-DEE05_EXT_I2C` on the EE05's D4/D5 header, provide external pull-ups (e.g., an Adafruit SEN6x breakout's 10 kΩ ones or 4.7 kΩ to 3.3 V).

### The screen

New numbers appear at most once a minute; new advice and button presses show straight away.

- **EE05:** an update takes about a second and doesn't flash. The driver
  ([`src/epd_ee05.cpp`](src/epd_ee05.cpp)) uses its own waveforms for five solid greys and only
  drives the pixels that changed. Once an hour, or when you press **REFRESH**, a full
  black-and-white refresh clears any ghosting.
- **PaperDIY:** the same schedule, using M5GFX's own grey refresh.

### Enclosures

EE05:
- **15° desktop enclosure** ([`enclosure/ee05/`](enclosure/ee05)) (recommended): 119×84 mm, prints
  without supports, and holds the panel, the EE05, the sensor carrier and both sensors. USB-C is on
  the left, **REFRESH** and **PAGE** are on top, and the sensors breathe through the back. It needs
  heat-set inserts (4× `M3×5.7`, 11× `M2×3`); its README has the full parts list and assembly notes.
- **Back for Seeed's frame** ([`enclosure/`](enclosure), `make_ee05_case.py`): an earlier design, one
  printed back behind the frame from Seeed's EN05 kit, for an SEN6x breakout instead of the carrier.

PaperDIY ([`enclosure/`](enclosure)):
- **A saddle** (recommended) for a PaperDIY in M5Stack's own case, with the sensors in a foot behind it.
- **A slim frame** for the bare PaperDIY board and panel.
- **A desk stand** for a PaperDIY in M5Stack's case.

## Setting it up

1. Install [PlatformIO](https://platformio.org/install) (the VS Code extension or the command line).
2. Connect the board by USB and run `pio run -e ee05 -t upload` (or `pio run -e paperdiy -t upload` for PaperDIY). Use `pio device monitor` to watch the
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
screen, the red LED on the back and how often the screen refreshes.

### The web page

On your network, open **http://paperair.local/** (or the IP address from the serial log) and sign
in with the web password. It shows what the screen shows plus more: every reading with a good /
elevated / high mark and a sparkline, a 24-hour chart of any reading (tap a tile; hover for the
value at a time; 1 h to 24 h ranges with the watch and act levels shaded), the outdoor AQI, and the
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

The JSON API above still works too, for anything that would rather poll.

### Updating over Wi-Fi

Once it's on the wall you don't need the cable. After a `git pull`, either

- `pio run -e ee05-ota -t upload` (or `paperdiy-ota` for PaperDIY) sends the new firmware to `paperair.local` with the web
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
minutes, or when the **REFRESH** button (`KEY2` on the EE05, `G3` on the PaperDIY) is held for 3
seconds (hold it again, or wait 15 minutes, to
close it). While it is open the screen says how to reach it.

### Buttons

| EE05 (Top Label) | PaperDIY | Does |
|---|---|---|
| `KEY3` / GPIO8 (**PAGE**) | `G4` | Switch between the main page and the 24-hour trends. The trends page goes back by itself after 2 minutes. |
| `KEY2` / GPIO3 (**REFRESH**) | `G3` | A full refresh to clear any ghosting (one also happens every hour). Held for 3 seconds: open or close the setup hotspot. |

The 24-hour history is saved to flash every 5 minutes and comes back after a restart or a power
cut, with a gap for the time it was off.

### If the SEN66 stops answering

PaperAir keeps trying to start it again. On the EE05's sensor carrier it also turns the sensors'
power off and on after a minute without readings, then waits longer between each try. The SFA40 is on
the same supply, so formaldehyde takes about 10 minutes to come back after that.

### Temperature offset

Once the SEN66 is in its enclosure, compare its temperature with a thermometer for an hour. Put the
adjustment in the settings page (or `kTemperatureOffsetC` in `config.h`, for example `-2.0` if it
reads 2 °C warm). Humidity is corrected to match.

## Outdoor air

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
pio run -e preview -t exec            # redraw the PaperDIY's 960x540 preview/*.png (needs SDL2)
python tools/make_fonts.py            # regenerate the fonts after changing a size (needs pillow and fonttools)
```

| Folder | Holds |
|---|---|
| `lib/air` | Plain C++ with no hardware: AQI, EPA correction, humidity compensation, PurpleAir and AirNow parsing, the 24-hour history and its save format, the Sensirion protocol checks, and the advice. It's all tested on a PC. |
| `lib/ui` | The screens, drawn with M5GFX into an 800×480 (EE05) or 960×540 (PaperDIY) canvas. The device and desktop simulators share this code. |
| `src` | The device: the EE05 panel driver (`epd_ee05`), sensor drivers, Wi-Fi and outdoor air, buttons, and refresh scheduling. |
| `preview` | Desktop previews and the self-contained EE05 optical panel simulator (`preview/ee05_sim/`). |
| `hardware` | The EE05 sensor carrier: KiCad files, and what JLCPCB needs to make it. |
| `enclosure` | The printable cases and the scripts that make them. |
| `diag` | Test programs: the EE05 grey-level test card and the PaperDIY diagnostics. |

## Licence

The code is under the MIT licence; see [LICENSE](LICENSE).

The fonts are [Fraunces](https://github.com/undercasetype/Fraunces) and
[Manrope](https://github.com/googlefonts/manrope), under the SIL Open Font License 1.1. Their
licence texts are in [`fonts/`](fonts). The bitmap versions in `lib/ui/src/fonts` are made from
them with `tools/make_fonts.py` and carry the same licence.
