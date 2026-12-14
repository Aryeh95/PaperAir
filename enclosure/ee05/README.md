# EE05 + 4.26" ePaper + SEN66 + SFA40 Compact 15° Wedge Enclosure

Compact **119 × 84 mm** (Seeed-matched slim bezels) 15°-tilted, support-free 3D-printable desktop wedge enclosure for PaperAir running on the **Seeed Studio XIAO ePaper Display Board EE05** with:

- Seeed Studio 4.26" ePaper panel (`GDEQ0426T82`, 800×480) + included 24-pin FPC coupler & extension ribbon
- Adafruit 6331 SEN6x Breakout (upper zone beside EE05)
- Sensirion SEN66 (lower zone, tool-less snap-fit integrated directly from Sensirion's `SEN6x_Example_Retainer.STEP`)
- Sensirion SFA40 formaldehyde breakout (lower zone, face-down over a dedicated open rear membrane grill)

## Printable Parts (`stl/` and `step/`)

| File | Qty | Print Orientation | Supports |
| :--- | :---: | :--- | :---: |
| `01_rear_housing` | 1 | Back face down (`Z = 0`) | None |
| `02_front_bezel` | 1 | Front face down | None |
| `03_display_retainer` | 1 | Flat back down (`Z = 0`) | None |
| `04_sfa40_retainer` | 1 | Flat | None |
| `05_button_plunger_x2` | 2 | Flange down | None |

> **Material tip:** PETG, ABS, or ASA is recommended for `01_rear_housing` so the integrated SEN66 snap-fit clips flex cleanly without delaminating.

## Hardware BOM (CNC Kitchen Heat-Set Inserts)

- **4× M3×5.7 inserts** (`Ø4.0 mm` hole, `6.8 mm` depth) in `02_front_bezel` + **4× M3×30–35 mm flat-head (countersunk, DIN 7991 / ISO 10642) screws** from the rear
- **13× M2×3 inserts** (`Ø3.2 mm` hole, `4.2 mm` depth) + **M2×5–6 mm screws**:
  - 4× in `02_front_bezel` for `03_display_retainer`
  - 4× in `01_rear_housing` for the EE05 board
  - 4× in `01_rear_housing` for the Adafruit 6331 breakout
  - 1× in `01_rear_housing` for `04_sfa40_retainer`

## Controls (Top Face)

- **REFRESH** (left button, `KEY2` / GPIO3): Short press forces a full screen refresh; hold 3 s to toggle the Wi-Fi setup hotspot.
- **PAGE** (right button, `KEY3` / GPIO8): Switches between the Main screen and the 24-hour Trends page.

## Regenerating the parts

`build_enclosure.py` (CadQuery) writes `stl/` and `step/` next to itself. It needs Sensirion's
`SEN6x_Example_Retainer.STEP`, which isn't in this repository: put it in `enclosure/ee05/ref/`
(ignored by git) or set `PAPERAIR_REF_DIR` to its folder. `export_full_assembly.py` also reads the
panel, SEN66, breakout, EE05 and insert models from the same folder, for a full assembly STEP
that stays out of git.

## Flashing Firmware

```bash
pio run -e ee05 -t upload
```
