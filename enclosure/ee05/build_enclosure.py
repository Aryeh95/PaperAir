"""
Compact 15-Degree Wedge 3D-Printable Enclosure (119 x 84 mm, Seeed-matched slim bezels) for:
  - Seeed Studio 4.26" ePaper Panel (105.88 x 62.00 x 1.10 mm, active 92.60 x 56.90 mm)
  - Seeed Studio XIAO ePaper Display Board EE05 (52.16 x 25.00 mm) — flush left-side USB-C
  - Adafruit 6331 SEN6X Breakout (25.40 x 17.78 mm) — upper zone beside EE05
  - Sensirion SEN66 (55.20 x 25.60 x 21.30 mm) — lower zone, snug pocket + 2x M2x3 bolt-down strap
  - Sensirion SFA40 Formaldehyde Breakout (17.2 x 15.0 mm) — lower zone, open rear membrane grill

Fasteners (per CNC Kitchen Dimensions & Design Guidelines):
  - Main shell (4x): CNC Kitchen M3x5.7 heat-set inserts (hole D2=4.0 mm, depth 6.8 mm, boss OD 7.6 mm)
  - Internal PCBs & retainers (11x): CNC Kitchen M2x3 heat-set inserts (hole D2=3.2 mm, depth 4.2 mm, boss OD 6.0-6.2 mm)
  - Rear M3 holes: Deep recessed counterbores (Ø6.4 mm with 2-step support-free sequential bridges) sized for 4x identical M3x20 socket-head cap screws (DIN 912 / ISO 4762)

Form Factor:
  - 15-degree wedge profile: flat vertical rear wall (Z=0), flat horizontal desk base (Y=0) & top deck,
    15-deg tilted front face (~26 mm deep at top tapering to ~47.7 mm at the desk base)
  - 100% support-free printing (Rear Housing prints back-down; Front Bezel prints face-down)
  - Top face debossed "REFRESH  (o) (o)  PAGE" button labels for KEY2 (GPIO3) and KEY3 (GPIO8)
"""

import math
import os
import cadquery as cq

OUT_DIR = os.path.dirname(os.path.abspath(__file__))
os.makedirs(OUT_DIR, exist_ok=True)

# =============================================================================
# 1. GLOBAL PARAMETERS (mm & degrees)
# =============================================================================
TILT_DEG = 15.0
RAD = math.radians(TILT_DEG)
COS_T = math.cos(RAD)
SIN_T = math.sin(RAD)
TAN_T = math.tan(RAD)

# Front-face outer dimensions (matching Seeed EE05_4_26's 119.1 x 85.1 mm compact footprint!)
OUTER_W = 119.0
OUTER_H = 84.0
WORLD_H = OUTER_H * COS_T       # 81.138 mm vertical world height (desk Y=0 .. top Y=WORLD_H)
WALL_T = 2.6
REAR_WALL_T = 2.4
FRONT_WALL_T = 1.6              # Sleek front bezel lip (matches Seeed's 1.45 mm)
FRONT_D = 8.4                   # Uniform thickness of Front Bezel perpendicular to front face
TOP_TOTAL_D = 27.0              # Total depth at top (Y=WORLD_H): Z=0..27.0
BOT_TOTAL_D = TOP_TOTAL_D + WORLD_H * TAN_T   # 48.74 mm desk base depth (rock-solid!)
CORNER_R = 4.0

# Split plane between Rear Housing and Front Bezel lies FRONT_D behind the front face:
# Front face plane: (Y - WORLD_H) * sin(T) + (Z - TOP_TOTAL_D) * cos(T) = 0
#   => Z_front(Y) = TOP_TOTAL_D + (WORLD_H - Y) * tan(T)
# Split plane: Z_split(Y) = Z_front(Y) - FRONT_D / cos(T)
SPLIT_SHIFT_Z = FRONT_D / COS_T

def z_front_at(y):
    return TOP_TOTAL_D + (WORLD_H - y) * TAN_T

def z_split_at(y):
    return z_front_at(y) - SPLIT_SHIFT_Z

# Front-bezel local frame (origin at center of outer front face, w=0 at front face, -w goes inward!)
# World point P(u, v, w) = (u, WORLD_H/2 + v*cos(T) + w*sin(T), (TOP_TOTAL_D+BOT_TOTAL_D)/2 - v*sin(T) + w*cos(T))
FRONT_CY = WORLD_H / 2.0
FRONT_CZ = (TOP_TOTAL_D + BOT_TOTAL_D) / 2.0

def front_plane(w_offset=0.0):
    """CadQuery Plane parallel to the tilted front face, offset by w_offset along outward normal."""
    ox = 0.0
    oy = FRONT_CY + w_offset * SIN_T
    oz = FRONT_CZ + w_offset * COS_T
    return cq.Plane(origin=(ox, oy, oz), xDir=(1.0, 0.0, 0.0), normal=(0.0, SIN_T, COS_T))

# CNC Kitchen Insert Specs (exact from Poster_Dimensions-Guidlines.pdf)
M3_STD_HOLE_D = 4.0
M3_STD_DEPTH = 6.8     # L=5.7 + 1.1 mm
M3_BOSS_OD = 7.6       # >= 4.0 + 2*1.6 = 7.2 mm
M3_CLEAR_D = 3.4
M3_CBORE_D = 6.4       # Counterbore for M3 socket-head cap screw (DIN 912 Ø5.5 mm head) / button-head (Ø5.7 mm)
M3_CBORE_BOSS_OD = 9.6 # 1.60 mm radial wall around Ø6.4 mm counterbore
M3_SHANK_LEN = 14.8    # Uniform pillar length from counterbore seat to split plane -> 4x M3x20 SHCS = 5.2 mm insert engagement!
M3_BRIDGE_STEP = 0.25  # 2-step sequential bridge (0.25 + 0.25 mm) for support-free flat SHCS counterbore ceiling

M2_SHORT_HOLE_D = 3.2
M2_SHORT_DEPTH = 4.2   # L=3.0 + 1.2 mm
M2_BOSS_OD = 6.0       # >= 3.2 + 2*1.3 = 5.8 mm
M2_CLEAR_D = 2.3

# 4 Main M3 screw positions in World (X, Y) — all completely above/below the 62 mm panel!
# Top-left-center (0.0, 75.4) sits cleanly between EE05 (-5.7) and Adafruit 6331 (+10.0)
MAIN_M3_PTS = [
    (  0.0, 75.4),
    ( 52.5, 75.4),
    (-52.5,  5.8),
    ( 52.5,  5.8),
]

# =============================================================================
# 2. COMPONENT DIMENSIONS & PLACEMENT (World Coords: X=width, Y=up, Z=forward)
# =============================================================================
# 4.26" ePaper Panel (measured 105.30 x 62.40 x 1.10 mm; pocket 105.50 x 62.50 mm) in (u, v)
PANEL_W = 105.30
PANEL_H = 62.40
PANEL_T = 1.10
PANEL_POCKET_W = 105.50
PANEL_POCKET_H = 62.50

# Active display window (92.60 x 56.90 mm): panel has ~2.55 mm left margin, ~10.15 mm right (FPC) margin
WIN_W = 92.60
WIN_H = 56.90
PANEL_CU = 1.40        # Panel center shifted +1.40 mm -> pocket [-51.35, +54.15] inside ±56.90 inner wall
PANEL_CV = 0.80        # Tiny +0.80 mm upward shift so bottom tilted M3 bosses keep >=1.3 mm wall when trimmed for drop-in
WIN_CU = PANEL_CU - 3.80   # -2.40 mm (slim 10.8 mm left / 15.6 mm right bezels, matching Seeed!)
WIN_CV = PANEL_CV

# Display retainer plate M2x3 insert positions in Front-Bezel local (u, v)
DISP_RET_UVS = [
    (-30.0,  36.2),
    ( 28.0,  36.2),
    (-30.0, -36.2),
    ( 28.0, -36.2),
]

# --- UPPER ZONE (above thermal baffle at Y = 45.0 mm) ---
# Seeed EE05 Board (52.16 x 25.00 mm) — Upper-Left, USB-C flush at left (-X) outer wall (-59.5 mm)
EE05_W = 52.16
EE05_H = 25.00
EE05_X0 = -57.85       # USB-C nose at X = -59.37 -> 0.13 mm flush with -59.50 outer face!
EE05_Y0 = 50.0         # +Y edge at 75.0 (right below horizontal inner top wall at 78.5!)
EE05_STANDOFF_H = 4.5
EE05_HOLES = [
    (EE05_X0 + 23.00, EE05_Y0 + 2.00),
    (EE05_X0 + 23.07, EE05_Y0 + 23.00),
    (EE05_X0 + 50.16, EE05_Y0 + 2.00),
    (EE05_X0 + 50.16, EE05_Y0 + 23.00),
]
# Top-edge tactile buttons on EE05 (+Y edge): KEY2 (left = REFRESH), KEY3 (right = PAGE)
EE05_BTN_XS = [EE05_X0 + 38.66, EE05_X0 + 44.52]
EE05_BTN_Z = REAR_WALL_T + EE05_STANDOFF_H + 2.36    # 9.26 mm
EE05_USBC_Y = EE05_Y0 + 12.40                        # 62.40 mm
EE05_USBC_Z = REAR_WALL_T + EE05_STANDOFF_H + 4.37   # 11.27 mm

# Adafruit 6331 SEN6X Breakout (25.40 x 17.78 mm) — Upper-Center-Right, beside EE05!
BRK_W = 25.40
BRK_H = 17.78
BRK_X0 = 10.0          # X in [10.0, 35.4], leaves 21.5 mm on right for FPC coupler & ribbon!
BRK_Y0 = 51.0          # Y in [51.0, 68.8]
BRK_STANDOFF_H = 4.5
BRK_HOLES = [
    (BRK_X0 + 2.54,  BRK_Y0 + 2.54),
    (BRK_X0 + 2.54,  BRK_Y0 + 15.24),
    (BRK_X0 + 22.86, BRK_Y0 + 2.54),
    (BRK_X0 + 22.86, BRK_Y0 + 15.24),
]

# Horizontal Thermal Baffle separating lower sensor zone from upper MCU/breakout zone
BAFFLE_Y = 45.0
BAFFLE_H = 22.0        # Z = 2.4 .. 24.4 (clears front bezel split plane Z_split(45) = 28.0!)
NOTCH_X, NOTCH_W = 1.5, 15.0   # cable notch, X = -6..9
NOTCH_Z0 = 8.0                 # just below the bottom of the carrier's J2 socket
SFA_NOTCH_X, SFA_NOTCH_W = 22.0, 8.0   # SFA40 wires, X = 18..26
SFA_NOTCH_Z0 = 13.0                    # they leave the carrier's front face at Z = 14.25

# --- LOWER ZONE (below thermal baffle: SEN66 + SFA40 only!) ---
# Sensirion SEN66 (55.20 x 25.60 x 21.30 mm) — Lower-Left, snug locating pocket + 2x M2x3 horizontal strap
SEN66_W = 55.20
SEN66_H = 25.60
SEN66_D = 21.30           # Actual PS_CD_SEN6x_D1.STEP body height (front face to flat rear cap)
SEN66_TOL = -0.05         # Tightened by 0.50 mm total -> 55.10 x 25.50 mm pocket (snug ~0.15 mm/side fit on real 54.8x25.2 mm SEN66)
SEN66_X0 = -44.0          # X in [-44.0, +11.2], center X = -16.4 (clears bottom-left M3 boss at -52.5!)
SEN66_Y0 = 13.5           # Y in [13.5, 39.1], center Y = +26.3 (clears bottom M3 & baffle at 45.0!)
SEN66_CX = SEN66_X0 + SEN66_W / 2.0
SEN66_CY = SEN66_Y0 + SEN66_H / 2.0
SEN66_STRAP_Y = 20.5      # Horizontal strap Y=16.5..24.5 -> 5.3 mm completely clear of JST-GH connector (Y=29.8..35.3)!
SEN66_BOSS_OD = 6.2
SEN66_BOSS_H = SEN66_D - 0.25  # 21.05 mm above REAR_WALL_T -> 0.25 mm preload gap for zero vertical play
SEN66_BOSS_PTS = [
    (-49.2, SEN66_STRAP_Y),    # Left M2x3 boss (clears left wall -56.9, M3 boss at Y=8.0, and SEN66 -44.0)
    ( 16.2, SEN66_STRAP_Y),    # Right M2x3 boss (between SEN66 +11.2 and SFA40 pocket wall +21.05)
]

# Sensirion SFA40 Formaldehyde Breakout (measured 17.0 x 14.7 mm) — Lower-Right
# Official STEP_file_SFA40.stp: 10.00 x 13.00 mm sub-board (0.96 mm) + 8.03 x 9.63 mm sensor body (1.44 mm STEP / 1.90 mm caliper).
# Caliper stack-up: breakout PCB 1.0 mm + sub-board 0.9 mm = 1.9 mm; total to membrane = 3.8 mm.
# Sub-board rim rests flat on a Z = 3.40 mm platform around the 8.80 x 10.40 mm sensor window -> membrane hangs
# at Z = 1.50..1.96 mm (0.70+ mm clear of Z = 0.0..0.8 mm outer ribs), PCB back at Z = 5.30 mm, boss at Z = 5.15 mm.
SFA_W = 17.0
SFA_H = 14.7
SFA_TOL = 0.10         # 0.10 mm/side snug fit-tested pocket (17.20 x 14.90 mm, zero rattle)
SFA_X0 = 23.0          # PCB X in [23.0, 40.0], Y in [16.5, 31.2]
SFA_Y0 = 16.5
# Real breakout has the 10.0x13.0 mm SFA40 sub-board ~0.15 mm from the -X edge (away from +X wires),
# so its 8.01 mm raised metal cap starts ~1.15 mm from the -X edge -> center at SFA_X0 + 5.15 mm!
SFA_WIN_CX = SFA_X0 + 5.15
SFA_WIN_CY = SFA_Y0 + SFA_H / 2.0
SFA_PLAT_Z = 3.40      # Solid flat platform Z where the 10.0 x 13.0 mm SFA40 sub-board rests
SFA_PCB_T = 1.00       # Measured breakout PCB thickness
SFA_SUB_T = 0.90       # Measured sub-board thickness (breakout + sub-board = 1.90 mm)
SFA_PCB_BACK_Z = SFA_PLAT_Z + SFA_SUB_T + SFA_PCB_T    # 5.30 mm
SFA_BOSS_H = SFA_PCB_BACK_Z - 0.15 - REAR_WALL_T       # 2.75 mm above REAR_WALL_T (Z_top = 5.15 mm, 0.95 mm wall below insert)
SFA_CLAMP_PT = (SFA_X0 + SFA_W / 2.0, SFA_Y0 - 6.0)    # Bottom (-Y) edge (31.5, 10.5), 100% clear of +X wires!


# =============================================================================
# 3. HELPER: WEDGE SHELL PRISM & INSERT BOSSES
# =============================================================================
def wedge_solid(w, y0, y1, z_back, z_top_front, r=CORNER_R):
    """
    Create a 15-deg wedge solid in world coords:
      X in [-w/2, +w/2], Y in [y0, y1], Z from z_back to the 15-deg plane Z = z_top_front + (WORLD_H - Y)*tan(T).
    Extrudes the YZ trapezoidal cross-section along X and fillets the 4 front-to-back edges.
    """
    zt = z_top_front + (WORLD_H - y1) * TAN_T
    zb = z_top_front + (WORLD_H - y0) * TAN_T
    pts = [(y0, z_back), (y1, z_back), (y1, zt), (y0, zb)]
    solid = (
        cq.Workplane("YZ")
        .workplane(offset=-w / 2.0)
        .polyline(pts)
        .close()
        .extrude(w)
    )
    if r > 0:
        # Fillet the 4 long edges running parallel to Z/front-normal (the 4 outer corners of the monitor)
        solid = solid.edges("|X").fillet(0.0) if False else solid
    return solid


def rounded_wedge_prism(w, h_along_front, w_start, w_end, r=CORNER_R):
    """
    Build a rounded-rectangle prism in Front-Bezel local coords (u, v, w) where w=0 is the outer front face
    and -w goes inward toward the rear, then trim if needed.
    """
    wp = (
        cq.Workplane(front_plane(w_start))
        .rect(w, h_along_front)
        .extrude(w_end - w_start)
    )
    if r > 0:
        # Fillet the 4 corner edges running along the front normal
        wp = wp.edges(cq.selectors.DirectionSelector(cq.Vector(0, SIN_T, COS_T))).fillet(r)
    return wp


def wedge_outer_body(w, y0, y1, z_back, z_front_top_plane, r=CORNER_R):
    """
    Exact 15-deg wedge with rounded X-Y corners (radius r) extruded along Z and sliced cleanly
    by the 15-deg tilted front/split plane.
    """
    h = y1 - y0
    cy = (y0 + y1) / 2.0
    max_z = z_front_top_plane + (WORLD_H - y0) * TAN_T + 10.0
    block = (
        cq.Workplane("XY")
        .workplane(offset=z_back)
        .center(0.0, cy)
        .rect(w, h)
        .extrude(max_z - z_back)
        .edges("|Z")
        .fillet(r)
    )
    # Slice cleanly with a half-space box above the tilted plane
    # Front plane offset w_cut corresponds to z_front_top_plane
    w_cut = (z_front_top_plane - TOP_TOTAL_D) * COS_T
    cutter = (
        cq.Workplane(front_plane(w_cut))
        .rect(w + 40.0, OUTER_H + 40.0)
        .extrude(60.0)
    )
    return block.cut(cutter)


def add_z_insert_boss(base, x, y, z_start, height, od, hole_d, hole_depth, from_top=True):
    """Add a Z-axis cylindrical boss from z_start to z_start+height with an insert hole."""
    boss = (
        cq.Workplane("XY")
        .workplane(offset=z_start)
        .center(x, y)
        .circle(od / 2.0)
        .extrude(height)
    )
    base = base.union(boss)
    hz0 = (z_start + height - hole_depth) if from_top else (z_start - 0.5)
    hole = (
        cq.Workplane("XY")
        .workplane(offset=hz0)
        .center(x, y)
        .circle(hole_d / 2.0)
        .extrude(hole_depth + 0.5)
    )
    return base.cut(hole)


# =============================================================================
# 4. BUILD PART 1: REAR HOUSING (15-deg Wedge, Vertical Rear Wall Z=0)
# =============================================================================
def build_rear_housing():
    # Outer wedge from Z=0 to the 15-deg split plane
    outer = wedge_outer_body(OUTER_W, 0.0, WORLD_H, 0.0, TOP_TOTAL_D - SPLIT_SHIFT_Z, r=CORNER_R)
    # Inner cavity from Z=REAR_WALL_T past the split plane
    inner = wedge_outer_body(
        OUTER_W - 2 * WALL_T,
        WALL_T,
        WORLD_H - WALL_T,
        REAR_WALL_T,
        TOP_TOTAL_D + 5.0,
        r=max(1.0, CORNER_R - WALL_T),
    )
    body = outer.cut(inner)

    # --- 4x Main M3 Screw Pillars (deep recessed Ø6.4 mm counterbores for 4x identical M3x20 SHCS) ---
    # Set the pillar tips back 1.2 mm behind the split plane so the 15-deg slanted rim of the brass
    # M3x5.7 inserts (up to ~0.62 mm proud) and any melted PETG lip never prevent the outer seam closing flush.
    split_cutter = (
        cq.Workplane(front_plane(-FRONT_D - 1.2))
        .rect(OUTER_W + 40.0, OUTER_H + 40.0)
        .extrude(40.0)
    )
    for x, y in MAIN_M3_PTS:
        z_sp = z_split_at(y)
        z_end = z_sp + 4.0     # extend slightly past split plane, then trim flush to split plane!
        cbore_d = z_sp - M3_SHANK_LEN   # 5.04 mm (top) / 23.69 mm (bottom) -> uniform 14.80 mm shank to split plane
        pillar_upper = (
            cq.Workplane("XY")
            .workplane(offset=0.0)
            .center(x, y)
            .circle(M3_BOSS_OD / 2.0)
            .extrude(z_end)
        )
        pillar_lower = (
            cq.Workplane("XY")
            .workplane(offset=0.0)
            .center(x, y)
            .circle(M3_CBORE_BOSS_OD / 2.0)
            .extrude(cbore_d + 1.6)
        )
        # Keep pillar cleanly inside outer shell and flush at the 15-deg split plane
        pillar = pillar_upper.union(pillar_lower).cut(split_cutter).intersect(outer)
        body = body.union(pillar)

        # Support-free flat-bottomed SHCS counterbore via 2-step sequential bridge (no drill-out needed):
        #   Z = 0 .. cbore_d                      : Ø6.4 mm cylindrical counterbore
        #   Z = cbore_d .. cbore_d + 0.25         : 3.4 x 6.4 mm bridge slot
        #   Z = cbore_d + 0.25 .. cbore_d + 0.50  : 3.4 x 3.4 mm square bridge
        #   Z = cbore_d + 0.50 .. z_end           : Ø3.4 mm clearance bore
        cbore = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(x, y)
            .circle(M3_CBORE_D / 2.0)
            .extrude(cbore_d + 1.0)
        )
        bridge1 = (
            cq.Workplane("XY")
            .workplane(offset=cbore_d)
            .center(x, y)
            .rect(M3_CLEAR_D, M3_CBORE_D)
            .extrude(M3_BRIDGE_STEP)
        )
        bridge2 = (
            cq.Workplane("XY")
            .workplane(offset=cbore_d + M3_BRIDGE_STEP)
            .center(x, y)
            .rect(M3_CLEAR_D, M3_CLEAR_D)
            .extrude(M3_BRIDGE_STEP)
        )
        thru = (
            cq.Workplane("XY")
            .workplane(offset=cbore_d + 2.0 * M3_BRIDGE_STEP)
            .center(x, y)
            .circle(M3_CLEAR_D / 2.0)
            .extrude(z_end - cbore_d + 2.0)
        )
        body = body.cut(cbore).cut(bridge1).cut(bridge2).cut(thru)

    # --- SEN66 Airflow Cutouts (exact Sensirion SEN6x front-face apertures from PS_CD_SEN6x_D1.STEP) ---
    # 1. Bottom-right PM / optical-VOC window: 6.10 x 6.10 mm rounded square (R=1.00 mm) at (6.70, 6.30)
    sen_pm_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(SEN66_X0 + 6.70, SEN66_Y0 + 6.30)
        .rect(6.10, 6.10)
        .extrude(REAR_WALL_T + 2.0)
        .edges("|Z")
        .fillet(1.0)
    )
    # 2. Top-right PTFE filter / CO2-RH/T window: Ø5.10 mm circle (r=2.55 mm) at (6.70, 18.20)
    sen_rht_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(SEN66_X0 + 6.70, SEN66_Y0 + 18.20)
        .circle(2.55)
        .extrude(REAR_WALL_T + 2.0)
    )
    # 3. Exact 3-slot SEN66 fan grille matching PS_CD_SEN6x_D1.STEP front shroud:
    #    Concentric annulus (R_in=6.45 mm, R_out=9.80 mm) around (42.40, 12.80) minus 3 spokes at
    #    135 deg (6.94 mm wide arm), +15 deg (1.94 mm spoke), and -105 deg (1.94 mm spoke), R=0.55 mm fillets.
    fan_cx, fan_cy = SEN66_X0 + 42.40, SEN66_Y0 + 12.80
    sen_fan_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .circle(9.80)
        .circle(6.45)
        .extrude(REAR_WALL_T + 2.0)
    )
    for ang_deg, spoke_w in [(135.0, 6.94), (15.0, 1.94), (-105.0, 1.94)]:
        spoke = (
            cq.Workplane("XY")
            .workplane(offset=-1.5)
            .center(6.0, 0.0)
            .rect(12.0, spoke_w)
            .extrude(REAR_WALL_T + 3.0)
            .rotate((0, 0, 0), (0, 0, 1), ang_deg)
        )
        sen_fan_cut = sen_fan_cut.cut(spoke)
    sen_fan_cut = sen_fan_cut.edges("|Z").fillet(0.55).translate((fan_cx, fan_cy, 0.0))
    body = body.cut(sen_pm_cut).cut(sen_rht_cut).cut(sen_fan_cut)

    # Snug perimeter locating pocket (55.10 x 25.50 mm inner, 1.50 mm uniform walls, 7.0 mm tall above REAR_WALL_T)
    # Match exact PS_CD_SEN6x_D1.STEP asymmetric corner radii: R=4.30 mm on +X (fan) side, R=2.80 mm on -X (inlet) side!
    sen_pw = SEN66_W + 2.0 * SEN66_TOL
    sen_ph = SEN66_H + 2.0 * SEN66_TOL
    sen_wall_t = 1.50
    sen_wall_h = 7.0
    sen_r_fan = 4.30
    sen_r_inlet = 2.80
    sen_p_out = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(SEN66_CX, SEN66_CY)
        .rect(sen_pw + 2.0 * sen_wall_t, sen_ph + 2.0 * sen_wall_t)
        .extrude(sen_wall_h)
        .edges("|Z and >X").fillet(sen_r_fan + sen_wall_t)
        .edges("|Z and <X").fillet(sen_r_inlet + sen_wall_t)
    )
    sen_p_in = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T - 0.5)
        .center(SEN66_CX, SEN66_CY)
        .rect(sen_pw, sen_ph)
        .extrude(sen_wall_h + 1.0)
        .edges("|Z and >X").fillet(sen_r_fan)
        .edges("|Z and <X").fillet(sen_r_inlet)
    )
    body = body.union(sen_p_out.cut(sen_p_in))

    # Reinforcing buttress rib connecting left SEN66 M2 boss (X=-49.2) to left inner wall (X=-56.9)
    sen_left_rib = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(-53.2, SEN66_STRAP_Y)
        .rect(7.6, 2.2)
        .extrude(14.0)
    )
    body = body.union(sen_left_rib)

    # 2x M2x3 heat-set insert bosses flanking SEN66 at Y=20.5 (clear of top-half JST-GH connector!)
    for sx, sy in SEN66_BOSS_PTS:
        body = add_z_insert_boss(
            body, sx, sy, REAR_WALL_T, SEN66_BOSS_H,
            SEN66_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=True
        )

    # --- SFA40 Formaldehyde Breakout (Lower-Right): Raised Sub-Board Platform + Exact Sensor Window + M2x3 Boss ---
    sfa_pw, sfa_ph = SFA_W + 2 * SFA_TOL, SFA_H + 2 * SFA_TOL
    sfa_cx, sfa_cy = SFA_X0 + SFA_W / 2.0, SFA_Y0 + SFA_H / 2.0
    sfa_wall_t = 1.6
    sfa_wall_h = 4.4  # Z = 2.40 .. 6.80 mm (traps PCB back at Z = 5.30 mm by 1.50 mm)
    sfa_p_out = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(sfa_cx, sfa_cy)
        .rect(sfa_pw + 2 * sfa_wall_t, sfa_ph + 2 * sfa_wall_t)
        .extrude(sfa_wall_h)
    )
    # Inner pocket starts at Z = SFA_PLAT_Z (3.40 mm): solid 1.00 mm platform supports the 10.0 x 13.0 mm sub-board
    # cleanly all around the 8.80 x 10.40 mm sensor cutout while keeping the +X wire pads 0.90 mm clear above it.
    sfa_p_in = (
        cq.Workplane("XY")
        .workplane(offset=SFA_PLAT_Z)
        .center(sfa_cx, sfa_cy)
        .rect(sfa_pw, sfa_ph)
        .extrude(sfa_wall_h)
    )
    # Cut wire exit completely flush to rear floor (Z = REAR_WALL_T = 2.40 mm) and relieve 2.3 mm under
    # the +X solder pads (still leaving 3.2 mm of Z=3.40 platform past the 10 mm sub-board at X=34.5).
    sfa_wire_gap = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(SFA_X0 + SFA_W + 0.2, sfa_cy)
        .rect(5.0, 10.5)
        .extrude(sfa_wall_h + 1.0)
    )
    # Guided anti-rotation notch in bottom (-Y) pocket wall for 04_sfa40_retainer arm (7.0 mm wide)
    sfa_clamp_notch = (
        cq.Workplane("XY")
        .workplane(offset=SFA_PCB_BACK_Z - 0.3)
        .center(sfa_cx, SFA_Y0 - SFA_TOL - sfa_wall_t / 2.0)
        .rect(7.6, sfa_wall_t * 3.0)
        .extrude(3.0)
    )
    body = body.union(sfa_p_out.cut(sfa_p_in).cut(sfa_wire_gap).cut(sfa_clamp_notch))

    # Through-window (8.80 x 10.40 mm, 0.38 mm clearance around STEP_file_SFA40's 8.03 x 9.63 mm white sensor body)
    sfa_cut = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(SFA_WIN_CX, SFA_WIN_CY)
        .rect(8.80, 10.40)
        .extrude(SFA_PLAT_Z + 2.0)
    )
    body = body.cut(sfa_cut)
    # 2 thin outer protective ribs at Z=0.0..0.8 mm (0.70..1.16 mm air gap in front of white PTFE membrane!)
    for dy in (-2.4, 2.4):
        rib = cq.Workplane("XY").workplane(offset=0.0).center(SFA_WIN_CX, SFA_WIN_CY + dy).rect(9.8, 1.0).extrude(0.8)
        body = body.union(rib)

    body = add_z_insert_boss(
        body, SFA_CLAMP_PT[0], SFA_CLAMP_PT[1], REAR_WALL_T, SFA_BOSS_H,
        M2_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=True
    )

    # --- Internal Horizontal Thermal Baffle Wall (Y = BAFFLE_Y = 45.0) ---
    baffle = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T)
        .center(0.0, BAFFLE_Y)
        .rect(OUTER_W - 2 * WALL_T - 1.0, 1.8)
        .extrude(BAFFLE_H)
    )
    # Cable notch for the SEN66 (6-pin JST-GH), right under the carrier's J2
    # (X = -3.2..6.1, Z = 8.5..12.65), so the cable drops straight through without bending around it.
    # Open towards the front, so the plugged-in cable can be laid in.
    wire_notch = (
        cq.Workplane("XY")
        .workplane(offset=NOTCH_Z0)
        .center(NOTCH_X, BAFFLE_Y)
        .rect(NOTCH_W, 4.0)
        .extrude(REAR_WALL_T + BAFFLE_H - NOTCH_Z0 + 1.0)
    )
    # A second notch for the SFA40's 4 wires, on the straight line from the carrier's J3 pads
    # (X = -2.4..5.3, Y = 68) to the wire side of the SFA40 breakout (X = 40, Y = 24).
    sfa_wire_notch = (
        cq.Workplane("XY")
        .workplane(offset=SFA_NOTCH_Z0)
        .center(SFA_NOTCH_X, BAFFLE_Y)
        .rect(SFA_NOTCH_W, 4.0)
        .extrude(REAR_WALL_T + BAFFLE_H - SFA_NOTCH_Z0 + 1.0)
    )
    baffle_notched = baffle.cut(wire_notch).cut(sfa_wire_notch)
    # Round all 8 cable-notch corners (bottom U-fillets + top entry lips, R=2.0 mm, 100% support-free)
    notch_edges = baffle_notched.edges("|Y").filter(
        lambda e: -8.0 < e.Center().x < 28.0 and e.Center().z > REAR_WALL_T + 1.0
    )
    baffle_notched = baffle_notched.newObject(notch_edges.vals()).fillet(2.0)
    body = body.union(baffle_notched)

    # --- UPPER ZONE: Seeed EE05 Board (4x M2x3 Standoffs) ---
    for bx, by in EE05_HOLES:
        body = add_z_insert_boss(
            body, bx, by, REAR_WALL_T, EE05_STANDOFF_H,
            M2_BOSS_OD, M2_SHORT_HOLE_D, M2_SHORT_DEPTH, from_top=True
        )

    # (Adafruit 6331 standoffs removed — replaced by snap-on PaperAir EE05 B2B Sensor Carrier PCB,
    # leaving the right-hand upper compartment wide open for the FPC coupler & SEN66 cable!)

    # --- Flush Left-Wall Interior Relief + Tight USB-C Cutout ---
    ee05_wall_relief = (
        cq.Workplane("XY")
        .workplane(offset=REAR_WALL_T + EE05_STANDOFF_H - 0.5)
        .center(-OUTER_W / 2.0 + 2.35, EE05_Y0 + EE05_H / 2.0)
        .rect(2.1, EE05_H + 1.2)
        .extrude(8.5)
    )
    body = body.cut(ee05_wall_relief)

    usbc_cut = (
        cq.Workplane("YZ")
        .workplane(offset=-OUTER_W / 2.0 - 2.0)
        .center(EE05_USBC_Y, EE05_USBC_Z)
        .slot2D(9.85, 4.15)
        .extrude(WALL_T + 4.0)
    )
    body = body.cut(usbc_cut)

    # --- Upper Passive Heat Exhaust Vent Slots (on rear wall above EE05/6331, Y = 75.5) ---
    for vx in (-40, -30, -20, -10, 12, 22, 32, 42):
        slot = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(vx, 75.5)
            .rect(6.0, 2.2)
            .extrude(REAR_WALL_T + 2.0)
        )
        body = body.cut(slot)

    # --- Lower air intake slots (just above the baffle), so the upper chamber's warm air has a draught ---
    for vx in (-45, -35, -25, -15, -5, 5, 15, 25, 35, 45):
        slot = (
            cq.Workplane("XY")
            .workplane(offset=-1.0)
            .center(vx, 47.6)
            .rect(6.0, 2.0)
            .extrude(REAR_WALL_T + 2.0)
        )
        body = body.cut(slot)

    # --- 2x Vertical Button Plunger Guide Holes through Flat Horizontal Top Deck (Y = WORLD_H) ---
    # 45-deg self-supporting teardrop roof (+Z print-up direction, 0.98 mm flat bridge crest at +2.55 mm)
    # eliminates horizontal-hole top sag with zero supports while keeping lower 270 deg Ø4.30 mm round.
    r_btn = 2.15
    t45 = r_btn * math.sqrt(0.5)   # 1.520 mm
    y_top = 2.55                   # 0.98 mm flat bridge crest (zero sag, covered by Ø5.0 mm flange)
    x_top = t45 - (y_top - t45)    # 0.491 mm
    for btn_x in EE05_BTN_XS:
        btn_cyl = (
            cq.Workplane("XZ")
            .workplane(offset=-WORLD_H - 2.0)
            .center(btn_x, EE05_BTN_Z)
            .circle(r_btn)
            .extrude(10.0)
        )
        btn_roof = (
            cq.Workplane("XZ")
            .workplane(offset=-WORLD_H - 2.0)
            .center(btn_x, EE05_BTN_Z)
            .polyline([(-t45, t45), (-x_top, y_top), (x_top, y_top), (t45, t45), (0.0, 0.0)])
            .close()
            .extrude(10.0)
        )
        body = body.cut(btn_cyl.union(btn_roof))

    # --- Debossed Top-Deck Button Labels: "REFRESH  (o) (o)  PAGE" ---
    # Flat horizontal top deck at Y = WORLD_H, normal = (0, 1, 0), right-side-up when viewed from front (+Z)!
    top_plane = cq.Plane(origin=(0.0, WORLD_H, EE05_BTN_Z), xDir=(1.0, 0.0, 0.0), normal=(0.0, 1.0, 0.0))
    lbl_refresh = (
        cq.Workplane(top_plane)
        .workplane(offset=0.2)
        .center(EE05_BTN_XS[0] - 4.2, 0.0)
        .text("REFRESH", fontsize=4.4, distance=-0.75, font="Arial", kind="bold", halign="right", valign="center")
    )
    lbl_page = (
        cq.Workplane(top_plane)
        .workplane(offset=0.2)
        .center(EE05_BTN_XS[1] + 4.2, 0.0)
        .text("PAGE", fontsize=4.4, distance=-0.75, font="Arial", kind="bold", halign="left", valign="center")
    )
    body = body.cut(lbl_refresh).cut(lbl_page)

    # --- 2x Inner Bottom-Wall Relief Pockets for Display Retainer Bottom M2 SHCS Heads ---
    # The display retainer sits at w = -7.80 mm (0.60 mm ahead of split plane w = -8.40 mm), so standard
    # 2.0 mm tall M2 socket-head cap screws (DIN 912, Ø3.8 mm) at v = -36.2 protrude to w = -9.80 mm and
    # Y = 1.08 mm inside the 2.6 mm bottom wall. Cut two open-top inner pockets (leaves >=0.8 mm outer wall).
    w_ret_back = -FRONT_WALL_T - 4.4 - 1.8
    for u, v in DISP_RET_UVS:
        if v < 0:
            m2_relief = (
                cq.Workplane(front_plane(w_ret_back + 0.5))
                .center(u, v)
                .circle(2.2)
                .extrude(-3.0)
            )
            body = body.cut(m2_relief)

    return body


# =============================================================================
# 5. BUILD PART 2: FRONT BEZEL (Built in World Coords, Exported Flat Face-Down!)
# =============================================================================
def build_front_bezel_world():
    # Outer bezel slice from split plane to outer front face (matches outer wedge contour 1:1!)
    outer_full = wedge_outer_body(OUTER_W, 0.0, WORLD_H, 0.0, TOP_TOTAL_D, r=CORNER_R)
    back_cutter = (
        cq.Workplane(front_plane(-FRONT_D))
        .rect(OUTER_W + 40.0, OUTER_H + 40.0)
        .extrude(-80.0)
    )
    bezel = outer_full.cut(back_cutter)

    # Hollow out interior behind front web (from w = -FRONT_D to w = -FRONT_WALL_T - 1.8)
    inner_cav = (
        cq.Workplane(front_plane(-FRONT_D - 1.0))
        .rect(OUTER_W - 2 * WALL_T, OUTER_H - 2 * WALL_T)
        .extrude(FRONT_D - FRONT_WALL_T - 1.8 + 1.0)
        .edges(cq.selectors.DirectionSelector(cq.Vector(0, SIN_T, COS_T)))
        .fillet(max(1.0, CORNER_R - WALL_T))
    )
    bezel = bezel.cut(inner_cav)

    # Cut visible 4.26" display aperture (92.60 x 56.90 mm) with 45-deg front bevel
    win_back = (
        cq.Workplane(front_plane(-FRONT_WALL_T - 2.5))
        .center(WIN_CU, WIN_CV)
        .rect(WIN_W, WIN_H)
        .extrude(FRONT_WALL_T + 3.5)
    )
    win_bevel = (
        cq.Workplane(front_plane(-FRONT_WALL_T))
        .center(WIN_CU, WIN_CV)
        .rect(WIN_W, WIN_H)
        .workplane(offset=FRONT_WALL_T + 0.2)
        .rect(WIN_W + 2 * FRONT_WALL_T, WIN_H + 2 * FRONT_WALL_T)
        .loft(ruled=True)
    )
    bezel = bezel.cut(win_back).cut(win_bevel)

    # --- 4x Main M3x5.7 Heat-Set Insert Bosses (coaxial with Rear Housing +Z screws!) ---
    for x, y in MAIN_M3_PTS:
        zs = z_split_at(y)
        zf = z_front_at(y) - FRONT_WALL_T / COS_T
        boss = (
            cq.Workplane("XY")
            .workplane(offset=zs - 1.0)
            .center(x, y)
            .circle(M3_BOSS_OD / 2.0)
            .extrude(zf - zs + 1.5)
        )
        # Trim cleanly between split plane and outer bezel envelope
        boss = boss.intersect(bezel.union(boss)).cut(back_cutter)
        # Keep inside outer shell
        boss = boss.intersect(outer_full)
        bezel = bezel.union(boss)
        hole = (
            cq.Workplane("XY")
            .workplane(offset=zs - 1.0)
            .center(x, y)
            .circle(M3_STD_HOLE_D / 2.0)
            .extrude(M3_STD_DEPTH + 1.0)
        )
        bezel = bezel.cut(hole)

    # --- 4x Display Retainer Plate M2x3 Insert Bosses (perpendicular to front face) ---
    for u, v in DISP_RET_UVS:
        boss = (
            cq.Workplane(front_plane(-FRONT_WALL_T - 4.4))
            .center(u, v)
            .circle(M2_BOSS_OD / 2.0)
            .extrude(4.4)
        )
        bezel = bezel.union(boss)
        hole = (
            cq.Workplane(front_plane(-FRONT_WALL_T - 4.4 - 0.5))
            .center(u, v)
            .circle(M2_SHORT_HOLE_D / 2.0)
            .extrude(M2_SHORT_DEPTH + 0.5)
        )
        bezel = bezel.cut(hole)

    # Cut recessed ePaper panel pocket (105.50 x 62.50 mm) AFTER bosses and extend the drop-in path
    # all the way to the rear of the bezel (w = -FRONT_D - 1.0) so the tilted bottom M3 bosses never
    # overhang the panel insertion path, while keeping >=1.29 mm solid wall around the M3 insert hole.
    panel_pocket = (
        cq.Workplane(front_plane(-FRONT_D - 1.0))
        .center(PANEL_CU, PANEL_CV)
        .rect(PANEL_POCKET_W, PANEL_POCKET_H)
        .extrude(FRONT_D + 1.0 - FRONT_WALL_T)
    )
    bezel = bezel.cut(panel_pocket)
    for sx in (-1, 1):
        for sy in (-1, 1):
            relief = (
                cq.Workplane(front_plane(-FRONT_WALL_T - 2.0))
                .center(PANEL_CU + sx * PANEL_POCKET_W / 2.0, PANEL_CV + sy * PANEL_POCKET_H / 2.0)
                .circle(1.2)
                .extrude(2.0)
            )
            bezel = bezel.cut(relief)

    # FPC ribbon relief notch on +X edge of panel pocket (centered at v=PANEL_CV, 36 mm wide)
    fpc_notch = (
        cq.Workplane(front_plane(-FRONT_WALL_T - 2.2))
        .center(PANEL_CU + PANEL_POCKET_W / 2.0 + 1.5, PANEL_CV)
        .rect(5.0, 36.0)
        .extrude(2.4)
    )
    bezel = bezel.cut(fpc_notch)

    return bezel


def to_front_bezel_print_orientation(bezel_world):
    """Transform Front Bezel so its flat front face lies on Z=0 facing down (ready to print, zero supports!)."""
    return (
        bezel_world
        .translate((0.0, -FRONT_CY, -FRONT_CZ))
        .rotate((0, 0, 0), (1, 0, 0), TILT_DEG)
        .rotate((0, 0, 0), (1, 0, 0), 180)
    )


# =============================================================================
# 6. BUILD PART 3: DISPLAY RETAINER PLATE (Built Flat Z=0, +3.10 mm Backing Pad)
# =============================================================================
def build_display_retainer():
    # Base plate (1.8 mm thick, prints flat on Z=0), fits cleanly inside 113.8 x 78.8 mm inner bezel
    plate = (
        cq.Workplane("XY")
        .center(0.0, 0.0)
        .rect(108.0, 76.0)
        .extrude(1.8)
        .edges("|Z")
        .fillet(2.5)
    )
    # 3.10 mm raised backing pad on +Z (panel-facing) side -> exact 1.30 mm cavity for 1.10 mm panel!
    backing_pad = (
        cq.Workplane("XY")
        .workplane(offset=1.8)
        .center(PANEL_CU, PANEL_CV)
        .rect(PANEL_W - 1.6, PANEL_H - 1.6)
        .extrude(3.10)
        .edges("|Z")
        .fillet(1.5)
    )
    plate = plate.union(backing_pad)

    # Trim cutouts to clear the 4 main M3 bosses (projected to bezel local u,v with 15-deg slant allowance)
    for mx, my in MAIN_M3_PTS:
        mv = (my - FRONT_CY) / COS_T
        trim = cq.Workplane("XY").workplane(offset=-1.0).center(mx, mv).rect(11.0, 13.0).extrude(8.0)
        plate = plate.cut(trim)

    # FPC ribbon pass-through slot on +X side (centered at v=PANEL_CV, 36 mm wide)
    fpc_slot = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(PANEL_CU + PANEL_W / 2.0 + 1.5, PANEL_CV)
        .rect(8.0, 36.0)
        .extrude(8.0)
    )
    plate = plate.cut(fpc_slot)

    # Center weight-saving cutout
    center_win = (
        cq.Workplane("XY")
        .workplane(offset=-1.0)
        .center(PANEL_CU - 2.0, PANEL_CV)
        .rect(72.0, 38.0)
        .extrude(8.0)
    )
    plate = plate.cut(center_win)

    # 4x M2 clearance holes matching DISP_RET_UVS
    for u, v in DISP_RET_UVS:
        h = cq.Workplane("XY").workplane(offset=-1.0).center(u, v).circle(M2_CLEAR_D / 2.0).extrude(8.0)
        plate = plate.cut(h)

    return plate


def place_display_retainer_world(ret_local):
    """Place flat Display Retainer Plate into World Coordinates seated against the 4 M2x3 bezel bosses."""
    w_base = -FRONT_WALL_T - 4.4 - 1.8
    return (
        ret_local
        .translate((0.0, 0.0, w_base))
        .rotate((0, 0, 0), (1, 0, 0), -TILT_DEG)
        .translate((0.0, FRONT_CY, FRONT_CZ))
    )


# =============================================================================
# 7. BUILD PART 4: SFA40 RETAINER CLIP
# =============================================================================
def build_sfa40_retainer():
    # Mounted on bottom (-Y) boss at (31.6, 10.5); arm extends +Y through the guided pocket wall notch
    # onto the center of the SFA40 PCB (Y=16.5..24.0), completely clear of the +X soldered wires.
    arm = (
        cq.Workplane("XY")
        .center(0.0, 5.5)
        .rect(7.0, 17.0)
        .extrude(2.4)
        .edges("|Z")
        .fillet(2.0)
    )
    hole = cq.Workplane("XY").workplane(offset=-1.0).center(0.0, 0.0).circle(M2_CLEAR_D / 2.0).extrude(5.0)
    return arm.cut(hole)


# =============================================================================
# 8. BUILD PART 5: EXTERNAL TOP BUTTON PLUNGERS (2x)
# =============================================================================
def build_button_plunger():
    # Real KEY2/KEY3 tactile nibs protrude +1.00 mm past EE05 PCB (Y = 76.00 mm);
    # Inner top wall sits at Y = WORLD_H - WALL_T = 78.54 mm -> exact gap = 2.54 mm.
    # Flange 2.40 mm tall (0.14 mm crisp zero-preload gap to switch nibs — closes the ~0.5 mm dead zone!)
    # and Ø5.00 mm (r=2.50 -> 0.86 mm clearance between the two adjacent flanges so they never rub).
    # Shaft Ø3.90 mm (r=1.95 -> 0.20 mm radial clearance in Ø4.30 mm hole for smooth bind-free slide),
    # 4.20 mm long -> protrudes ~1.45-1.60 mm above top deck.
    flange = cq.Workplane("XY").circle(2.50).extrude(2.40)
    shaft = cq.Workplane("XY").workplane(offset=2.40).circle(1.95).extrude(4.20)
    return flange.union(shaft).edges(">Z").fillet(0.6)


# =============================================================================
# 9. BUILD PART 6: SEN66 BOLT-DOWN HOLD-DOWN STRAP (2x M2x5/M2x6)
# =============================================================================
def build_sen66_retainer():
    # Horizontal strap along X at Y=20.5 spanning both ends of the 55.2 mm SEN66 (bosses at X=-49.2 & +16.2,
    # pitch = 65.40 mm) while staying 5.3 mm completely clear of the back-face JST-GH connector (Y=29.8..35.3).
    # Prints flat on Z=0 with zero supports; 2.0 mm top stiffening spine rib eliminates mid-span bow.
    pitch = SEN66_BOSS_PTS[1][0] - SEN66_BOSS_PTS[0][0]   # 65.40 mm
    strap_l = pitch + 7.2                                  # 72.60 mm
    strap_w = 8.0
    strap_t = 3.0
    strap = (
        cq.Workplane("XY")
        .rect(strap_l, strap_w)
        .extrude(strap_t)
        .edges("|Z")
        .fillet(3.5)
    )
    # Top stiffening rib between screw bosses (Z=3.0..5.0 -> Z_world=28.7, >5.5 mm clear of DispRet!)
    rib = (
        cq.Workplane("XY")
        .workplane(offset=strap_t)
        .rect(pitch - 10.0, 3.0)
        .extrude(2.0)
        .edges("|Z")
        .fillet(1.2)
    )
    strap = strap.union(rib)
    for dx in (-pitch / 2.0, pitch / 2.0):
        thru = cq.Workplane("XY").workplane(offset=-1.0).center(dx, 0.0).circle(M2_CLEAR_D / 2.0).extrude(strap_t + 2.0)
        cbore = cq.Workplane("XY").workplane(offset=strap_t - 1.2).center(dx, 0.0).circle(2.2).extrude(2.0)
        strap = strap.cut(thru).cut(cbore)
    return strap


def build_carrier_spacer():
    """4.24 mm tall M2 standoff spacer sleeve (print 2x) between EE05 top (Z=1.51) and B2B carrier bottom (Z=5.75)."""
    return (
        cq.Workplane("XY")
        .circle(2.10)   # 4.2 mm OD (matches M2 screw-head keepout on carrier PCB)
        .circle(1.15)   # 2.3 mm ID (clean M2 clearance after FDM print shrinkage)
        .extrude(4.24)
    )


# =============================================================================
# 10. GENERATE & EXPORT ALL PARTS
# =============================================================================
if __name__ == "__main__":
    print("Building Compact 119x84mm 15-deg Wedge Rear Housing...")
    rear = build_rear_housing()
    print("Building Compact Front Bezel...")
    front_world = build_front_bezel_world()
    front_print = to_front_bezel_print_orientation(front_world)
    print("Building Display Retainer Plate...")
    disp_ret = build_display_retainer()
    print("Building SFA40 Retainer Clip...")
    sfa40_ret = build_sfa40_retainer()
    print("Building Button Plunger...")
    btn = build_button_plunger()
    print("Building SEN66 Hold-Down Strap...")
    sen66_ret = build_sen66_retainer()
    print("Building B2B Carrier M2x4.24mm Spacer...")
    carrier_spacer = build_carrier_spacer()

    parts = {
        "01_rear_housing": rear,
        "02_front_bezel": front_print,
        "03_display_retainer": disp_ret,
        "04_sfa40_retainer": sfa40_ret,
        "05_button_plunger_x2": btn,
        "06_sen66_retainer": sen66_ret,
        "07_carrier_spacer_x2": carrier_spacer,
    }

    stl_dir = os.path.join(OUT_DIR, "stl")
    step_dir = os.path.join(OUT_DIR, "step")
    os.makedirs(stl_dir, exist_ok=True)
    os.makedirs(step_dir, exist_ok=True)

    for name, solid in parts.items():
        cq.exporters.export(solid, os.path.join(stl_dir, f"{name}.stl"), tolerance=0.05, angularTolerance=0.1)
        cq.exporters.export(solid, os.path.join(step_dir, f"{name}.step"))
        bb = solid.val().BoundingBox()
        print(f"  Exported {name}: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm")

    print(f"\nAll compact exports saved to: {OUT_DIR}")
