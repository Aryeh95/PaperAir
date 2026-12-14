"""
Parametric 3D-Printable Enclosure for:
  - Seeed Studio 4.26" ePaper Panel (105.88 x 62.00 x 1.10 mm, active 92.60 x 56.90 mm)
  - Seeed Studio XIAO ePaper Display Board EE05 (52.16 x 25.00 mm)
  - Sensirion SEN66 Environmental Sensor (55.20 x 25.60 x 21.51 mm)
  - Sensirion SFA40 Formaldehyde Breakout (17.2 x 15.0 mm)
  - Adafruit 6331 SEN6X Breakout (25.40 x 17.78 mm)

Fasteners (per CNC Kitchen Dimensions & Design Guidelines):
  - Main shell (4x): CNC Kitchen M3x5.7 heat-set inserts (hole D2=4.0 mm, depth 6.8 mm, boss OD 8.0 mm)
  - Internal PCBs & retainers (14x): CNC Kitchen M2x3 heat-set inserts (hole D2=3.2 mm, depth 4.2 mm, boss OD 6.0 mm)
  - SEN66: Tool-less snap-fit integrated directly from Sensirion's SEN6x_Example_Retainer.STEP

Form Factor:
  - 15-degree backward-tilted desktop air quality monitor (parallelogram profile, 100% support-free print)
  - Thermal baffle isolating lower sensor chamber (SEN66 + SFA40) from upper ESP32-S3 (EE05) chamber
  - Direct flush rear airflow ports for SEN66 (exact Sensirion retainer geometry) and SFA40 membrane grill
  - Recessed rear-left USB-C cable bay + 2 external top button plungers for EE05 user keys
"""

import math
import os
import cadquery as cq

# Outputs go next to this script (stl/, step/). The reference models it reads are not in the
# repository: put them in ref/ next to this script, or point PAPERAIR_REF_DIR at their folder.
OUT_DIR = os.path.dirname(os.path.abspath(__file__))
REF_DIR = os.environ.get("PAPERAIR_REF_DIR", os.path.join(OUT_DIR, "ref"))
SEN6X_RETAINER_STEP = os.path.join(REF_DIR, "SEN6x_Example_Retainer.STEP")   # Sensirion's example retainer
os.makedirs(OUT_DIR, exist_ok=True)

# =============================================================================
# 1. GLOBAL PARAMETERS (mm & degrees)
# =============================================================================
TILT_DEG = 15.0
TAN_TILT = math.tan(math.radians(TILT_DEG))

# Outer front-face dimensions (Enclosure local coords: X=width, Y=height, Z=depth from rear=0 to front=TOTAL_D)
OUTER_W = 136.0
OUTER_H = 84.0
WALL_T = 2.6
REAR_WALL_T = 2.4
FRONT_WALL_T = 1.6     # Sleek front bezel lip (matches Seeed's 1.45 mm shadow-free look)

REAR_D = 32.0          # Rear housing depth (Z = 0 .. 32)
FRONT_D = 8.0          # Front bezel depth (Z = 32 .. 40)
TOTAL_D = REAR_D + FRONT_D
CORNER_R = 4.0

# Lip / alignment step at split plane Z = REAR_D
LIP_H = 1.6
LIP_CLEAR = 0.25

# CNC Kitchen Insert Specs (exact from Poster_Dimensions-Guidlines.pdf)
M3_STD_HOLE_D = 4.0
M3_STD_DEPTH = 6.8     # L=5.7 + 1.1 mm
M3_BOSS_OD = 8.0       # >= 4.0 + 2*1.6 = 7.2 mm
M3_CLEAR_D = 3.4       # M3 screw clearance hole
M3_CSK_D = 6.4         # M3 90-deg countersink outer dia (DIN 7991 / ISO 10642, 45-deg print-friendly wall)
M3_CSK_DEPTH = (M3_CSK_D - M3_CLEAR_D) / 2.0   # 1.50 mm exact 45-deg taper

M2_SHORT_HOLE_D = 3.2
M2_SHORT_DEPTH = 4.2   # L=3.0 + 1.2 mm
M2_BOSS_OD = 6.0       # >= 3.2 + 2*1.3 = 5.8 mm
M2_CLEAR_D = 2.3

# Main 4 M3 screw locations (clear of panel, EE05, and SEN66 retainer; inside both front & rear cross-sections)
MAIN_M3_PTS = [
    (-62.0,  14.5),
    ( 62.0,  36.0),
    (-62.0, -25.0),
    ( 62.0, -25.0),
]

# =============================================================================
# 2. COMPONENT DIMENSIONS & PLACEMENT (Enclosure Local Coords)
# =============================================================================
# 4.26" ePaper Panel (from EE05_4_26.step)
PANEL_W = 105.88
PANEL_H = 62.00
PANEL_T = 1.10
PANEL_TOL = 0.15       # snug per-side clearance (+0.30 mm total) -> zero play
PANEL_POCKET_W = PANEL_W + 2 * PANEL_TOL
PANEL_POCKET_H = PANEL_H + 2 * PANEL_TOL
PANEL_POCKET_D = 1.45

# Active display window (92.60 x 56.90) centered at (0, 0) on front face!
# Margins on panel: left=2.55, right=10.73 -> panel center shifts +4.09 mm in X
WIN_W = 92.60
WIN_H = 56.90
PANEL_CX = (10.73 - 2.55) / 2.0   # +4.09 mm
PANEL_CY = 0.0

# Display retainer plate M2x3 insert locations (in Front Bezel)
DISP_RET_PTS = [
    (-56.0,  25.0),
    (-56.0, -14.0),
    ( 35.0,  36.0),
    (-35.0,  36.0),
    (  0.0, -34.5),
]

# SEN66 (55.20 x 25.60 x 21.51) — Lower-Left of Rear Housing, integrated SEN6x_Example_Retainer.STEP
SEN66_W = 55.20
SEN66_H = 25.60
SEN66_D = 21.51
SEN66_X0 = -56.0
SEN66_Y0 = -18.5
SEN66_RET_PLATE_T = 3.0  # Sensirion retainer plate thickness (flush at Z = 0 .. 3.0)

# Adafruit 6331 SEN6X Breakout (25.40 x 17.78) — Lower-Center-Right
BRK_W = 25.40
BRK_H = 17.78
BRK_X0 = 6.0
BRK_Y0 = -15.5
BRK_STANDOFF_H = 4.5
BRK_HOLES = [
    (BRK_X0 + 2.54,  BRK_Y0 + 2.54),
    (BRK_X0 + 2.54,  BRK_Y0 + 15.24),
    (BRK_X0 + 22.86, BRK_Y0 + 2.54),
    (BRK_X0 + 22.86, BRK_Y0 + 15.24),
]

# Sensirion SFA40 Breakout (17.2 x 15.0) — Lower-Right, flush at Z = REAR_WALL_T
SFA_W = 17.2
SFA_H = 15.0
SFA_TOL = 0.35
SFA_X0 = 37.5
SFA_Y0 = -14.5
# Metal sensor cap sits on left side of PCB (relX 0.8..10.8, relY 1.5..13.5);
# solder pads on right side (relX 13.5..17.2). Clamp presses on right side / rim.
SFA_CLAMP_PT = (SFA_X0 + SFA_W + 4.0, SFA_Y0 + SFA_H / 2.0)

# Seeed Studio EE05 Board (52.16 x 25.00) — Upper-Left, USB-C flush at left (-X) outer wall!
# (Connects to 4.26" panel via Seeed's included 24-pin FPC coupler + extension ribbon)
EE05_W = 52.16
EE05_H = 25.00
EE05_X0 = -66.35       # USB-C nose at X = -67.87 -> 0.13 mm flush with outer left face (-68.00)!
EE05_Y0 = 19.5         # +Y edge at +44.5 (right below slanted top wall for button plungers!)
EE05_STANDOFF_H = 4.5
EE05_HOLES = [
    (EE05_X0 + 23.00, EE05_Y0 + 2.00),
    (EE05_X0 + 23.07, EE05_Y0 + 23.00),
    (EE05_X0 + 50.16, EE05_Y0 + 2.00),
    (EE05_X0 + 50.16, EE05_Y0 + 23.00),
]
# Tactile buttons on +Y edge of EE05 (relX = 38.66 and 44.52, relZ = 2.36 above PCB bottom)
EE05_BTN_XS = [EE05_X0 + 38.66, EE05_X0 + 44.52]
EE05_BTN_Z = REAR_WALL_T + EE05_STANDOFF_H + 2.36   # ~9.26 mm from rear outer face
EE05_USBC_Y = EE05_Y0 + 12.40                       # 31.90 mm (exact center of 8.94 mm USB-C shell)
EE05_USBC_Z = REAR_WALL_T + EE05_STANDOFF_H + 4.37  # 11.27 mm (exact center of USB-C tongue & 3.20 mm shell)

# Horizontal Thermal Baffle separating lower sensor zone from upper EE05 zone
BAFFLE_Y = 16.2
BAFFLE_H = 24.0        # height from inner rear floor (Z = REAR_WALL_T .. 26.4)


# =============================================================================
# 3. HELPER: SLANTED PARALLELOGRAM PRISM (15 deg tilted desk-standing profile)
# =============================================================================
def slanted_prism(w, h, z0, z1, r=CORNER_R):
    """
    Create a rounded-rectangle prism from z0 to z1 whose top and bottom faces
    are horizontal when the enclosure is tilted back by TILT_DEG.
    At Z = TOTAL_D (front face), Y is centered at 0: [-h/2, +h/2].
    At any Z, Y shifts by +(TOTAL_D - Z) * tan(TILT_DEG).
    """
    y_shift_0 = (TOTAL_D - z0) * TAN_TILT
    y_shift_1 = (TOTAL_D - z1) * TAN_TILT
    wp = (
        cq.Workplane("XY")
        .workplane(offset=z0)
        .center(0, y_shift_0)
        .rect(w, h)
        .workplane(offset=(z1 - z0))
        .center(0, y_shift_1 - y_shift_0)
        .rect(w, h)
        .loft(ruled=True)
    )
    if r > 0:
        wp = wp.edges("not (<Z or >Z)").fillet(r)
    return wp


def add_insert_boss(base, x, y, z_start, height, od, hole_d, hole_depth, from_top=True):
    """Add a cylindrical boss from z_start to z_start+height with an insert hole."""
    boss = (
        cq.Workplane("XY")
        .workplane(offset=z_start)
        .center(x, y)
        .circle(od / 2.0)
        .extrude(height)
    )
    base = base.union(boss)
    if from_top:
        hole = (
            cq.Workplane("XY")
            .workplane(offset=z_start + height - hole_depth)
            .center(x, y)
            .circle(hole_d / 2.0)
            .extrude(hole_depth + 0.5)
        )
    else:
        hole = (
            cq.Workplane("XY")
            .workplane(offset=z_start - 0.5)
            .center(x, y)
            .circle(hole_d / 2.0)
            .extrude(hole_depth + 0.5)
        )
    return base.cut(hole)


# =============================================================================
# 4. BUILD PART 1: REAR HOUSING (Main Body)
# =============================================================================
def build_rear_housing():
    # Outer shell Z = 0 .. REAR_D
    outer = slanted_prism(OUTER_W, OUTER_H, 0.0, REAR_D, r=CORNER_R)
    # Inner cavity Z = REAR_WALL_T .. REAR_D + 1
    inner = slanted_prism(
        OUTER_W - 2 * WALL_T,
        OUTER_H - 2 * WALL_T,
        REAR_WALL_T,
        REAR_D + 1.0,
        r=max(1.0, CORNER_R - WALL_T),
    )
    body = outer.cut(inner)

    # Alignment recess lip at Z = REAR_D - LIP_H .. REAR_D (receives Front Bezel tongue)
    lip_step = slanted_prism(
        OUTER_W - WALL_T + LIP_CLEAR,
        OUTER_H - WALL_T + LIP_CLEAR,
        REAR_D - LIP_H,
        REAR_D + 1.0,
        r=max(1.2, CORNER_R - WALL_T / 2.0),
    )
    body = body.cut(lip_step)

    # --- 4x Main Corner M3 Screw Bosses (through-bolted from rear into Front Bezel) ---
    for x, y in MAIN_M3_PTS:
        pillar = (
            cq.Workplane("XY")
            .workplane(offset=0.0)
            .center(x, y)
            .circle(M3_BOSS_OD / 2.0)
            .extrude(REAR_D - LIP_H)
        )
        body = body.union(pillar)
        thru = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(x, y)
            .circle(M3_CLEAR_D / 2.0)
            .extrude(REAR_D + 2.0)
        )
        # 90-deg countersink at Z = 0 (45-deg taper from Ø6.4 -> Ø3.4 mm: zero mid-air overhangs!)
        csk = (
            cq.Workplane("XY")
            .workplane(offset=0.0)
            .center(x, y)
            .circle(M3_CSK_D / 2.0)
            .workplane(offset=M3_CSK_DEPTH)
            .circle(M3_CLEAR_D / 2.0)
            .loft(ruled=True)
        )
        body = body.cut(thru).cut(csk)

    # --- SEN66 Integrated Snap-Fit Retainer (from Sensirion SEN6x_Example_Retainer.STEP) ---
    # Rotate 180 deg around X so outer plate sits flush at Z=0..3.0 and snap-fit clips extend into +Z (Z=3..17)
    ret_raw = cq.importers.importStep(SEN6X_RETAINER_STEP)
    ret_oriented = (
        ret_raw
        .rotate((0, 0, 0), (1, 0, 0), 180)
        .translate((0, SEN66_H, SEN66_RET_PLATE_T))
    )
    # Trim oversized reference flange to a clean 3.5 mm border around the SEN66 footprint (clears all clips)
    ret_trim_box = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(SEN66_W / 2.0, SEN66_H / 2.0)
        .rect(SEN66_W + 7.0, SEN66_H + 7.0)
        .extrude(25.0)
    )
    ret_trimmed = ret_oriented.intersect(ret_trim_box).translate((SEN66_X0, SEN66_Y0, 0.0))

    # Cut matching window out of rear wall so the retainer's exact air ports open cleanly to Z=0
    ret_patch_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(SEN66_X0 + SEN66_W / 2.0, SEN66_Y0 + SEN66_H / 2.0)
        .rect(SEN66_W + 6.6, SEN66_H + 6.6)
        .extrude(REAR_WALL_T + 2.0)
    )
    body = body.cut(ret_patch_cut).union(ret_trimmed)

    # Add 2 thin protective crossbars flush on outer face (Z=0..1.4) across the 20.74 mm fan outlet
    fan_cx, fan_cy = SEN66_X0 + 42.40, SEN66_Y0 + 12.80
    bar1 = (
        cq.Workplane("XY")
        .workplane(offset=0.0)
        .center(fan_cx, fan_cy)
        .rect(22.0, 1.4)
        .extrude(1.4)
    )
    bar2 = (
        cq.Workplane("XY")
        .workplane(offset=0.0)
        .center(fan_cx, fan_cy)
        .rect(1.4, 22.0)
        .extrude(1.4)
    )
    body = body.union(bar1).union(bar2)

    # --- Adafruit 6331 SEN6X Breakout: 4x M2x3 Standoffs ---
    for bx, by in BRK_HOLES:
        body = add_insert_boss(
            body, bx, by, REAR_WALL_T, BRK_STANDOFF_H,
            M2_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=True
        )

    # --- SFA40 Formaldehyde Breakout: Membrane Vent Grill + Locating Pocket + M2x3 Boss ---
    # Metal cap is 13.0 x 10.0 x 2.4 mm; yellow membrane sits inside it.
    # Make vent window 7.5 x 9.5 mm so the steel cap rim seats cleanly at Z=REAR_WALL_T while exposing 100% of membrane!
    sfa_win_cx = SFA_X0 + 5.8
    sfa_win_cy = SFA_Y0 + 7.5
    sfa_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(sfa_win_cx, sfa_win_cy)
        .rect(7.5, 9.5)
        .extrude(REAR_WALL_T + 2.0)
    )
    body = body.cut(sfa_cut)
    for dy in (-2.2, 2.2):
        rib = (
            cq.Workplane("XY")
            .workplane(offset=0.0)
            .center(sfa_win_cx, sfa_win_cy + dy)
            .rect(8.5, 1.0)
            .extrude(1.1)
        )
        body = body.union(rib)

    sfa_pw = SFA_W + 2 * SFA_TOL
    sfa_ph = SFA_H + 2 * SFA_TOL
    sfa_cx = SFA_X0 + SFA_W / 2.0
    sfa_cy = SFA_Y0 + SFA_H / 2.0
    sfa_wall_t = 1.6
    # Total SFA40 stack height: 2.4 mm metal cap + 1.6 mm PCB = 4.0 mm -> pocket wall 5.2 mm tall
    sfa_p_out = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(sfa_cx, sfa_cy)
        .rect(sfa_pw + 2 * sfa_wall_t, sfa_ph + 2 * sfa_wall_t)
        .extrude(5.2)
    )
    sfa_p_in = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T - 0.5)
        .center(sfa_cx, sfa_cy)
        .rect(sfa_pw, sfa_ph)
        .extrude(6.0)
    )
    sfa_wire_gap = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(SFA_X0 + SFA_W + sfa_wall_t, sfa_cy)
        .rect(sfa_wall_t * 3.0, 12.0)
        .extrude(6.0)
    )
    body = body.union(sfa_p_out.cut(sfa_p_in).cut(sfa_wire_gap))

    # M2x3 boss height = 4.0 mm (matches exact back of SFA40 PCB at Z = REAR_WALL_T + 4.0!)
    body = add_insert_boss(
        body, SFA_CLAMP_PT[0], SFA_CLAMP_PT[1], REAR_WALL_T, 4.0,
        M2_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=True
    )

    # --- Internal Horizontal Thermal Baffle Wall (Y = BAFFLE_Y) ---
    # Starts at X = -58.0 so it meets the (-62.0, 14.5) M3 boss cleanly without encroaching on its screw hole
    baffle = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(3.5, BAFFLE_Y)
        .rect(OUTER_W - 2 * WALL_T - 9.0, 1.8)
        .extrude(BAFFLE_H)
    )
    wire_notch = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T + BAFFLE_H - 6.0)
        .center(20.0, BAFFLE_Y)
        .rect(10.0, 4.0)
        .extrude(7.0)
    )
    body = body.union(baffle.cut(wire_notch))

    # --- Seeed EE05 Board: 4x M2x3 Standoffs ---
    for bx, by in EE05_HOLES:
        body = add_insert_boss(
            body, bx, by, REAR_WALL_T, EE05_STANDOFF_H,
            M2_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=True
        )

    # --- Flush Left-Wall Interior Relief + Tight USB-C Cutout ---
    # Local 1.3 mm inner relief pocket lets EE05 PCB edge sit at X=-66.35 (leaving 1.3 mm outer wall)
    # so the USB-C metal shell sits 0.13 mm flush with the outer left face (-68.00)!
    ee05_wall_relief = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T + EE05_STANDOFF_H - 0.5)
        .center(-65.65, EE05_Y0 + EE05_H / 2.0)
        .rect(2.1, EE05_H + 1.2)
        .extrude(8.5)
    )
    body = body.cut(ee05_wall_relief)

    # Tight 9.85 x 4.15 mm rounded slot (0.45 mm clearance around the 8.94 x 3.20 mm USB-C shell)
    usbc_cut = (
        cq.Workplane("YZ")
        .workplane(offset=-OUTER_W / 2.0 - 2.0)
        .center(EE05_USBC_Y, EE05_USBC_Z)
        .slot2D(9.85, 4.15)
        .extrude(WALL_T + 4.0)
    )
    body = body.cut(usbc_cut)

    # --- Upper Passive Heat Exhaust Vent Slots ---
    for vx in (-35, -25, -15, -5, 5, 15, 25, 35):
        slot = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(vx, 47.0)
            .rect(6.0, 2.4)
            .extrude(REAR_WALL_T + 2.0)
        )
        body = body.cut(slot)

    # --- 2x Top Wall Button Plunger Guide Holes (aligned with EE05 +Y tactile buttons) ---
    for btn_x in EE05_BTN_XS:
        btn_hole = (
            cq.Workplane("XZ")
            .workplane(offset=-56.0)
            .center(btn_x, EE05_BTN_Z)
            .circle(2.25)
            .extrude(16.0)
        )
        body = body.cut(btn_hole)

    # --- Debossed Top-Face Button Labels: "REFRESH  (o) (o)  PAGE" ---
    # Local plane on the 15-deg slanted top outer face, right-side-up when viewed from the front (+Z)
    rad = math.radians(TILT_DEG)
    top_y_btn = OUTER_H / 2.0 + (TOTAL_D - EE05_BTN_Z) * TAN_TILT
    top_plane = cq.Plane(
        origin=(0.0, top_y_btn, EE05_BTN_Z),
        xDir=(1.0, 0.0, 0.0),
        normal=(0.0, math.cos(rad), math.sin(rad)),
    )
    lbl_refresh = (
        cq.Workplane(top_plane)
        .workplane(offset=0.2)
        .center(EE05_BTN_XS[0] - 4.5, 0.0)
        .text("REFRESH", fontsize=4.6, distance=-0.75, font="Arial", kind="bold", halign="right", valign="center")
    )
    lbl_page = (
        cq.Workplane(top_plane)
        .workplane(offset=0.2)
        .center(EE05_BTN_XS[1] + 4.5, 0.0)
        .text("PAGE", fontsize=4.6, distance=-0.75, font="Arial", kind="bold", halign="left", valign="center")
    )
    body = body.cut(lbl_refresh).cut(lbl_page)

    return body


# =============================================================================
# 5. BUILD PART 2: FRONT BEZEL
# =============================================================================
def build_front_bezel():
    outer = slanted_prism(OUTER_W, OUTER_H, REAR_D, TOTAL_D, r=CORNER_R)

    tongue = slanted_prism(
        OUTER_W - WALL_T - LIP_CLEAR,
        OUTER_H - WALL_T - LIP_CLEAR,
        REAR_D - LIP_H + 0.2,
        REAR_D + 0.5,
        r=max(1.0, CORNER_R - WALL_T / 2.0),
    )
    bezel = outer.union(tongue)

    inner_cav = slanted_prism(
        OUTER_W - 2 * WALL_T,
        OUTER_H - 2 * WALL_T,
        REAR_D - LIP_H - 1.0,
        TOTAL_D - FRONT_WALL_T,
        r=max(1.0, CORNER_R - WALL_T),
    )
    bezel = bezel.cut(inner_cav)

    web = slanted_prism(
        OUTER_W - 2 * WALL_T + 1.0,
        OUTER_H - 2 * WALL_T + 1.0,
        TOTAL_D - FRONT_WALL_T - 1.8,
        TOTAL_D - FRONT_WALL_T + 0.2,
        r=max(1.0, CORNER_R - WALL_T),
    )
    bezel = bezel.union(web)

    # Visible 4.26" display aperture (92.60 x 56.90 mm, centered at (0,0) on front face!)
    win_back = (
        cq.Workplane("XY")
        .workplane(offset=TOTAL_D - FRONT_WALL_T - 2.5)
        .rect(WIN_W, WIN_H)
        .extrude(FRONT_WALL_T + 3.5)
    )
    win_bevel = (
        cq.Workplane("XY")
        .workplane(offset=TOTAL_D - FRONT_WALL_T)
        .rect(WIN_W, WIN_H)
        .workplane(offset=FRONT_WALL_T + 0.2)
        .rect(WIN_W + 2 * FRONT_WALL_T, WIN_H + 2 * FRONT_WALL_T)
        .loft(ruled=True)
    )
    bezel = bezel.cut(win_back).cut(win_bevel)

    # Recessed ePaper panel pocket on back of front face (snug +0.15 mm/side)
    panel_pocket = (
        cq.Workplane("XY")
        .workplane(offset=TOTAL_D - FRONT_WALL_T - 2.0)
        .center(PANEL_CX, PANEL_CY)
        .rect(PANEL_POCKET_W, PANEL_POCKET_H)
        .extrude(2.0)
    )
    bezel = bezel.cut(panel_pocket)

    # Rounded corner relief pockets (Ø2.4 mm dogbones) so sharp 90° glass corners never snag or stress
    for sx in (-1, 1):
        for sy in (-1, 1):
            relief = (
                cq.Workplane("XY")
                .workplane(offset=TOTAL_D - FRONT_WALL_T - 2.0)
                .center(PANEL_CX + sx * PANEL_POCKET_W / 2.0, PANEL_CY + sy * PANEL_POCKET_H / 2.0)
                .circle(1.2)
                .extrude(2.0)
            )
            bezel = bezel.cut(relief)

    # FPC ribbon relief notch on +X edge of panel pocket
    fpc_notch = (
        cq.Workplane("XY")
        .workplane(offset=TOTAL_D - FRONT_WALL_T - 2.2)
        .center(PANEL_CX + PANEL_POCKET_W / 2.0 + 1.5, -1.5)
        .rect(5.0, 32.0)
        .extrude(2.4)
    )
    bezel = bezel.cut(fpc_notch)

    # --- 4x Main Corner M3x5.7 Heat-Set Insert Bosses ---
    for x, y in MAIN_M3_PTS:
        boss_z0 = REAR_D - LIP_H
        boss_h = (TOTAL_D - FRONT_WALL_T) - boss_z0
        bezel = add_insert_boss(
            bezel, x, y, boss_z0, boss_h,
            M3_BOSS_OD, M3_STD_HOLE_D, M3_STD_DEPTH, from_top=False
        )

    # --- 4x Display Retainer Plate M2x3 Insert Bosses ---
    for x, y in DISP_RET_PTS:
        boss_z0 = TOTAL_D - FRONT_WALL_T - 4.4
        boss_h = 4.4
        bezel = add_insert_boss(
            bezel, x, y, boss_z0, boss_h,
            M2_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=False
        )

    bezel = bezel.edges(">Z").chamfer(1.0)
    return bezel


# =============================================================================
# 6. BUILD PART 3: DISPLAY RETAINER PLATE
# =============================================================================
def build_display_retainer():
    # Main plate stays cleanly inside slanted inner walls (Y in [-35.5, +39.0]), prints flat on Z=0
    plate = (
        cq.Workplane("XY")
        .center(0.0, 1.75)
        .rect(121.0, 74.5)
        .extrude(1.8)
        .edges("|Z")
        .fillet(3.0)
    )
    # Small local tab for the 5th bottom-center M2 screw at (0, -34.5), flat-trimmed clear of slanted wall
    bot_tab = (
        cq.Workplane("XY")
        .center(0.0, -34.5)
        .rect(7.0, 4.4)
        .extrude(1.8)
    )
    plate = plate.union(bot_tab)

    # Raised 3.10 mm backing pad on the +Z (panel-facing) side:
    # Leaves an exact 1.30 mm cavity (4.40 - 3.10) for the 1.10 mm ePaper glass (0.20 mm clearance, zero rattle!)
    backing_pad = (
        cq.Workplane("XY")
        .workplane(offset=1.8)
        .center(PANEL_CX, PANEL_CY)
        .rect(PANEL_W - 1.4, PANEL_H - 1.4)
        .extrude(3.10)
        .edges("|Z")
        .fillet(1.5)
    )
    plate = plate.union(backing_pad)

    for sx in (-1, 1):
        trim = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(sx * 62.0, -25.0)
            .circle(6.0)
            .extrude(8.0)
        )
        plate = plate.cut(trim)
    for tx, ty in ((-62.0, 14.5), (62.0, 36.0)):
        trim_u = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(tx, ty)
            .circle(6.0)
            .extrude(8.0)
        )
        plate = plate.cut(trim_u)

    fpc_slot = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(57.5, -1.5)
        .rect(10.0, 32.0)
        .extrude(8.0)
    )
    plate = plate.cut(fpc_slot)

    center_win = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(PANEL_CX - 2.0, 0.0)
        .rect(72.0, 38.0)
        .extrude(8.0)
    )
    plate = plate.cut(center_win)

    for x, y in DISP_RET_PTS:
        h = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(x, y)
            .circle(M2_CLEAR_D / 2.0)
            .extrude(8.0)
        )
        plate = plate.cut(h)

    return plate


# =============================================================================
# 7. BUILD PART 4: SFA40 RETAINER CLIP
# =============================================================================
def build_sfa40_retainer():
    # Flat 2.4 mm retainer bar sitting flush on the 4.0 mm boss and clamping the back of the SFA40 PCB!
    arm = (
        cq.Workplane("XY")
        .center(-4.5, 0.0)
        .rect(15.0, 7.0)
        .extrude(2.4)
        .edges("|Z")
        .fillet(2.0)
    )
    hole = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(0.0, 0.0)
        .circle(M2_CLEAR_D / 2.0)
        .extrude(5.0)
    )
    return arm.cut(hole)


# =============================================================================
# 9. BUILD PART 6: EXTERNAL TOP BUTTON PLUNGERS (2x)
# =============================================================================
def build_button_plunger():
    flange = cq.Workplane("XY").circle(3.2).extrude(1.2)
    shaft = cq.Workplane("XY").workplane(offset=1.2).circle(1.95).extrude(6.2)
    btn = flange.union(shaft).edges(">Z").fillet(0.6)
    return btn


# =============================================================================
# 10. GENERATE & EXPORT ALL PARTS + FULL ASSEMBLY
# =============================================================================
if __name__ == "__main__":
    print("Building Rear Housing (with integrated SEN6x_Example_Retainer)...")
    rear = build_rear_housing()
    print("Building Front Bezel...")
    front = build_front_bezel()
    print("Building Display Retainer Plate...")
    disp_ret = build_display_retainer()
    print("Building SFA40 Retainer Clip...")
    sfa40_ret = build_sfa40_retainer()
    print("Building Button Plunger...")
    btn = build_button_plunger()

    parts = {
        "01_rear_housing": rear,
        "02_front_bezel": front,
        "03_display_retainer": disp_ret,
        "04_sfa40_retainer": sfa40_ret,
        "05_button_plunger_x2": btn,
    }

    stl_dir = os.path.join(OUT_DIR, "stl")
    step_dir = os.path.join(OUT_DIR, "step")
    os.makedirs(stl_dir, exist_ok=True)
    os.makedirs(step_dir, exist_ok=True)

    # Remove superseded part files if present
    for old_name in ("04_sen66_retainer", "05_sfa40_retainer", "06_button_plunger_x2"):
        for folder, ext in ((stl_dir, ".stl"), (step_dir, ".step")):
            p = os.path.join(folder, old_name + ext)
            if os.path.exists(p):
                os.remove(p)

    for name, solid in parts.items():
        cq.exporters.export(solid, os.path.join(stl_dir, f"{name}.stl"), tolerance=0.05, angularTolerance=0.1)
        cq.exporters.export(solid, os.path.join(step_dir, f"{name}.step"))
        bb = solid.val().BoundingBox()
        print(f"  Exported {name}: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm")

    # Export complete positioned CAD assembly (STEP)
    assy = cq.Assembly(name="EE05_SEN66_SFA40_Enclosure")
    assy.add(rear, name="rear_housing", color=cq.Color(0.22, 0.25, 0.30, 1.0))
    assy.add(front, name="front_bezel", color=cq.Color(0.88, 0.89, 0.91, 1.0))
    assy.add(
        disp_ret,
        name="display_retainer",
        loc=cq.Location(cq.Vector(0, 0, TOTAL_D - FRONT_WALL_T - 4.4 - 1.8)),
        color=cq.Color(0.45, 0.55, 0.65, 1.0),
    )
    assy.add(
        sfa40_ret,
        name="sfa40_retainer",
        loc=cq.Location(cq.Vector(SFA_CLAMP_PT[0], SFA_CLAMP_PT[1], REAR_WALL_T + 4.0)),
        color=cq.Color(0.85, 0.45, 0.20, 1.0),
    )
    for i, bx in enumerate(EE05_BTN_XS, 1):
        loc = cq.Location(cq.Vector(bx, EE05_Y0 + EE05_H + 0.3, EE05_BTN_Z)) * cq.Location(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), -90)
        assy.add(btn, name=f"button_plunger_{i}", loc=loc, color=cq.Color(0.85, 0.30, 0.25, 1.0))

    assy.save(os.path.join(OUT_DIR, "EE05_SEN66_SFA40_Full_Assembly.step"))
    print(f"\nAll exports saved to: {OUT_DIR}")
