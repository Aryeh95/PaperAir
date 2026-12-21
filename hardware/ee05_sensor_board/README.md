# PaperAir EE05 B2B Sensor Carrier (Rev 1.0)

Custom 2-layer sensor carrier PCB that snaps directly onto the **30-pin 0.4 mm B2B connector (`J3`)** of the **Seeed Studio XIAO ESP32-S3 Plus** on the **EE05 ePaper Display Board**, eliminating the Adafruit 6331 breakout and wiring harness while keeping **100% single-sided JLCPCB Economic PCBA** compatibility.

![Top F.Cu Layout](preview_top_fcu.png)
![Bottom B.Cu Layout](preview_bottom_bcu.png)

---

## Key Features

- **Direct 30-pin B2B Mate (`J1`):** Uses **Hirose `DF40HC(3.0)-30DS-0.4V(51)`** (LCSC `C531034`, 3.0 mm stack height — the exact receptacle Seeed uses on the XIAO ESP32-S3 Sense expansion board), verified pad-for-pad (`30/30` pins, `0.000 mm` offset) against Seeed's official `XIAO ESP32S3 Plus V1.1` and `XIAO ESP32S3 Exp. Board v1.0` CAD files.
- **100% Single-Sided JLCPCB Economic PCBA:** All SMD parts (`J1`, `J2`, `U1`, `C1`–`C5`, `R1`–`R3`) live on the **`Top` (`F.Cu`)** layer. When mounted onto the EE05, the carrier flips face-down (`180°` around X) so `J1` mates to the XIAO while `J2` overhangs cleanly past the `+X` edge of the EE05 PCB (below the 24-pin FPC ribbon, `0.0000 mm³` 3D interference with the EE05, rear housing, and display retainer).
- **Dedicated 500 mA Sensor LDO (`U1`):** `ME6211C33M5G-N` (SOT-23-5, LCSC `C82942`, high JLCPCB stock — drop-in pin-for-pin alternates: `TLV75533PDBVR` `C404027`, `RT9013-33GB` `C47773`, `AP2112K-3.3TRG1` `C51118`) powered from the XIAO's power-muxed `/VIN` rail (USB 5 V or LiPo `VBAT`), isolating the SEN66's ~350 mA fan/CO₂ measurement spikes from the XIAO + ePaper 3.3 V rail.
  - **Bulk + Local Decoupling:** `10 µF` input cap (`C1`), `2 × 10 µF` (`20 µF` total) bulk output caps (`C2`, `C3`), plus `2 × 100 nF` high-frequency bypass caps right at `J2` (`C4`) and `J3` (`C5`).
  - **Optional Firmware Power Control:** `U1.EN` is pulled HIGH to `VCC_3V3` via `100 kΩ` (`R3`) so sensors are **ON by default** with zero firmware setup, and wired to **`GPIO16`** so firmware can drive `GPIO16` LOW to hard power-cycle sensors or shut them off (`< 1 µA`) in deep sleep.
- **On-Board I²C Pull-Ups (`R1`, `R2`):** `4.7 kΩ` 0603 pull-ups on `SDA` and `SCL` with a cuttable solder jumper (`JP2`) in case external pull-ups are present.
- **SEN66 Socket (`J2`):** Genuine **JST `SM06B-GHS-TB(LF)(SN)`** (6-pin 1.25 mm right-angle JST-GH, LCSC `C133065`), matching Sensirion SEN66 & Adafruit 6331 pinout (`1=3V3, 2=GND, 3=SDA, 4=SCL, 5=GND, 6=3V3`).
- **SFA40 Header (`J3`, DNP):** Standard `1×4` `2.54 mm` plated through-hole header (`3V3, GND, SDA, SCL`) — **direct-solder the SFA40 breakout wires** into the holes or use a **right-angle** `2.54 mm` header on the visible top (`B.Cu`) side (`8.14 mm` vertical headroom to the display retainer inside the enclosure).
- **Mechanical Anchoring (`H1`, `H2`):** Two `2.50 mm` M2 mounting holes (matching the EE05's own `2.50 mm` M2 holes at `(23.07, 23.00)` and `(50.16, 23.00)` for `±0.25 mm` stress-free B2B float). Snap `J1` onto `J3` first, then bolt the carrier and EE05 down together over two **M2 × 4.2 mm spacers** (or nylon standoffs) with `M2 × 10 mm` screws so the 0.4 mm B2B connector takes zero mechanical stress.
- **Spare Test Pads (`TP1`–`TP3`):** `GPIO14`, `GPIO15`, and `GND` for debugging or future expansion.

---

## Pinout & Firmware Configuration

The EE05's default `GPIO5`/`GPIO6` I²C pins are not routed to the XIAO's 30-pin B2B connector (`J3`). This carrier routes I²C to two completely free, non-strapping ESP32-S3 GPIOs on the B2B connector:

| Signal | ESP32-S3 GPIO | B2B Pin (`J1`) | Notes |
| :--- | :--- | :--- | :--- |
| **`I2C_SDA`** | **`GPIO17`** | `J1.18` | `4.7 kΩ` pull-up (`R1`) → SEN66 `J2.3` & SFA40 `J3.3` |
| **`I2C_SCL`** | **`GPIO18`** | `J1.17` | `4.7 kΩ` pull-up (`R2`) → SEN66 `J2.4` & SFA40 `J3.4` |
| **`SENS_EN`** | **`GPIO16`** | `J1.19` | Optional LDO enable (`100 kΩ` pull-up `R3` to 3.3 V; always ON by default) |
| **`TP1`** | `GPIO14` | `J1.21` | Spare test pad |
| **`TP2`** | `GPIO15` | `J1.20` | Spare test pad |

The `ee05` firmware build (`src/epd_ee05.h`) uses these B2B carrier pins by default:
```cpp
constexpr uint8_t kPinSda    = 17;
constexpr uint8_t kPinScl    = 18;
constexpr int8_t  kPinSensEn = 16;  // asserted HIGH on startup
```
*(Add `-DEE05_EXT_I2C` to `platformio.ini` `build_flags` only if wiring sensors to the EE05 `GPIO5`/`GPIO6` extension header instead.)*

---

## Solder Jumpers

| Jumper | Default State | Function |
| :--- | :--- | :--- |
| **`JP1`** (`PWR_SEL`) | Pads `1–2` bridged (copper trace) | `1–2` = Dedicated `U1` 600 mA LDO (default). Cut `1–2` and solder-bridge `2–3` to power sensors directly from XIAO `VCC_3V3`. |
| **`JP2`** (`I2C_PU`) | Pads `1–2` bridged (copper trace) | `1–2` = On-board `4.7 kΩ` I²C pull-ups enabled (default). Cut trace between `1–2` to disable both pull-ups. |

---

## Bill of Materials (JLCPCB Economic PCBA)

| Designator | Value / MPN | Package | Qty | LCSC Part # | JLCPCB Tier |
| :--- | :--- | :--- | :---: | :--- | :--- |
| `J1` | `DF40HC(3.0)-30DS-0.4V(51)` | 30P 0.4 mm B2B | 1 | `C531034` | Extended ($3 fee) |
| `J2` | `SM06B-GHS-TB(LF)(SN)` | 6P 1.25 mm JST-GH | 1 | `C133065` | Extended ($3 fee) |
| `U1` | `ME6211C33M5G-N` *(alt: `TLV75533PDBVR` `C404027`)* | SOT-23-5 | 1 | `C82942` | Extended ($3 fee) |
| `C1, C2, C3` | `10 µF` 25 V X5R | 0805 | 3 | `C15850` | **Basic ($0)** |
| `C4, C5` | `100 nF` 50 V X7R | 0603 | 2 | `C14663` | **Basic ($0)** |
| `R1, R2` | `4.7 kΩ` 1% | 0603 | 2 | `C23162` | **Basic ($0)** |
| `R3` | `100 kΩ` 1% | 0603 | 1 | `C25803` | **Basic ($0)** |
| `J3` | 1×4 2.54 mm Header | PTH (1.0 mm drill) | 1 | *DNP* | Hand-solder wires/pins |

---

## Ordering on JLCPCB (Economic PCBA)

1. Upload [`production/paperair_ee05_b2b_gerbers.zip`](production/paperair_ee05_b2b_gerbers.zip).
   - **Layers:** 2 | **Thickness:** `1.6 mm` | **Surface Finish:** HASL (LeadFree) or ENIG (ENIG is nice for 0.4 mm pitch, though LeadFree HASL works fine on Economic).
2. Enable **PCB Assembly** → select **Economic** → **Top Side** only (all SMD parts are on `F.Cu`).
3. Upload [`production/BOM_jlcpcb.csv`](production/BOM_jlcpcb.csv) and [`production/CPL_jlcpcb.csv`](production/CPL_jlcpcb.csv).
4. **Always inspect JLCPCB's 3D Assembly Preview** before checkout to verify reel-rotation alignment on `J1` (`DF40HC`), `J2` (`SM06B-GHS-TB`, cable opening facing the board edge), and `U1` (`ME6211C33M5G-N`, 3-pin side on `-X`, Pin 1 top-left).

---

## Files in This Folder

- `DESIGN_REVIEW.md` — Complete independent design review packet (30-pin B2B audit table, thermal/electrical analysis, DRC metrics, and reviewer watch-items)
- `schematic.png` — Visual electrical schematic diagram
- `netlist.json` — Machine-readable netlist, BOM, pad XY coordinates, and DRC report
- `paperair_ee05_b2b.kicad_pro` / `.kicad_sch` / `.kicad_pcb` — Full editable KiCad 8 project
- `production/paperair_ee05_b2b_gerbers.zip` — RS-274X Gerbers (with vector silkscreen) + PTH/NPTH Excellon drill files
- `production/BOM_jlcpcb.csv` & `production/CPL_jlcpcb.csv` — JLCPCB SMT assembly files
- `paperair_ee05_b2b.step` — 3D STEP model (verified `0.0000 mm³` interference inside the EE05 enclosure)
- `generate_pcb.py` — Parametric generator & geometric DRC verifier
