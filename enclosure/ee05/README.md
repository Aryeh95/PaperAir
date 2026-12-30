# EE05 + 4.26" ePaper + SEN66 + SFA40 Compact 15° Wedge Enclosure

Compact **119 × 84 mm** (Seeed-matched slim bezels) 15°-tilted, support-free 3D-printable desktop wedge enclosure for PaperAir running on the **Seeed Studio XIAO ePaper Display Board EE05** with:

- Seeed Studio 4.26" ePaper panel (`GDEQ0426T82`, 800×480) + included 24-pin FPC coupler & extension ribbon
- Custom **PaperAir EE05 B2B Sensor Carrier PCB** ([`../../hardware/ee05_sensor_board/`](../../hardware/ee05_sensor_board)) snapped directly onto the XIAO ESP32-S3 Plus 30-pin B2B header, anchored over two printed `4.24 mm` M2 spacers (`07_carrier_spacer_x2`)
- Sensirion SEN66 (lower zone, snug `55.10 × 25.50 mm` pocket with asymmetric corner radii + exact 5-aperture rear shroud/windows + bolt-down hold-down strap with 2× M2×3 inserts)
- Sensirion SFA40 formaldehyde breakout (lower zone, face-down over a dedicated open rear membrane grill)

![The enclosure from the front and the back, and exploded to show the parts inside](render.png)

## Printable Parts (`stl/` and `step/`)

| File | Qty | Print Orientation | Supports |
| :--- | :---: | :--- | :---: |
| `01_rear_housing` | 1 | Back face down (`Z = 0`) | None |
| `02_front_bezel` | 1 | Front face down | None |
| `03_display_retainer` | 1 | Flat back down (`Z = 0`) | None |
| `04_sfa40_retainer` | 1 | Flat | None |
| `05_button_plunger_x2` | 2 | Flange down | None |
| `06_sen66_retainer` | 1 | Flat (`Z = 0`, counterbores up) | None |
| `07_carrier_spacer_x2` | 2 | Flat (`Z = 0`) | None |

## Hardware BOM (CNC Kitchen Heat-Set Inserts)

Where to buy everything is in the [parts list](../../README.md#parts).

- **4× M3×5.7 inserts** (`Ø4.0 mm` hole, `6.8 mm` depth) in `02_front_bezel` + **4× M3×20 mm socket-head cap screws (DIN 912 / ISO 4762)** from the rear (recessed into `Ø6.4 mm` counterbores; `M3×20` button-head also fits)
- **11× M2×3 inserts** (`Ø3.2 mm` hole, `4.2 mm` depth):
  - 4× in `02_front_bezel` for `03_display_retainer` (`M2×5 mm` screws)
  - 4× in `01_rear_housing` for the EE05 board (`2× M2×10 mm` through the B2B carrier PCB, `07_carrier_spacer_x2`, and the EE05's top holes, next to the buttons + `2× M2×5 mm` in its bottom holes)
  - 2× in `01_rear_housing` for `06_sen66_retainer` (`M2×5 mm` screws)
  - 1× in `01_rear_housing` for `04_sfa40_retainer` (`M2×5–6 mm` screw)

## Assembly notes

![Inside the rear housing, seen from the front with its top edge at the bottom: the SFA40 and SEN66 with their retainers, their cables through the two baffle notches, and the carrier on the EE05](../../photos/inside.jpg)

- Plug the SEN66 cable into the carrier before screwing the carrier down, then lay it in the wide notch in the baffle, right below the socket.
- The SFA40's wires go through the narrower notch to the right of it.
- Trim the SFA40 wires' solder joints flush on the carrier: the display ribbon runs underneath.
- The sensors breathe through the back: leave a couple of centimetres between it and a wall.

## Controls (Top Face)

- **REFRESH** (left button, `KEY2` / GPIO3): Short press forces a full screen refresh; hold 3 s to toggle the Wi-Fi setup hotspot.
- **PAGE** (right button, `KEY3` / GPIO8): Switches between the Main screen and the 24-hour Trends page.

## Regenerating the parts

`build_enclosure.py` (CadQuery) is completely self-contained and writes `stl/` and `step/` next to itself. `export_full_assembly.py` optionally reads the panel, SEN66, breakout, EE05, and insert reference STEP models from `PAPERAIR_REF_DIR` to export a full assembly STEP (kept out of git).

## Flashing Firmware

```bash
pio run -e ee05 -t upload
```
