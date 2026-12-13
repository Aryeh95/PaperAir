"""
Generates the back of PaperAir's case for the Seeed XIAO ePaper Display Board EE05 with Seeed's
4.26" panel, holding the SEN66 (on Adafruit's SEN6x breakout) and the optional SFA40.

The front is Seeed's own frame for this kit, printed as it is (or a remix of it with the same
outside). Everything behind it is this one part: it continues the frame's sides, so the two read
as one body, and its underside is cut flat so the whole thing leans back 10 degrees on the desk.
There is no stand and no kickstand.

Inside, behind the frame:
  - SEN66: upright behind the right half, its face with the inlets and the outlet against the back
    wall. Two collars on the wall carry a foam gasket that seals the inlets and the outlet to their
    grilles, apart from each other and from the inside of the case. Its connector faces forward,
    and the plug goes into the empty right-hand part of Seeed's frame. A retainer plate holds it.
  - Adafruit's SEN6x breakout: pressed onto four pegs in the middle of the back wall.
  - SFA40: face down in a shallow pocket in the back wall, upper left, over its own grille.
  - Battery: held against Seeed's support plate by three ribs, as Seeed's back plate did.
  - The EE05 board: moved from Seeed's place to the left wall (the panel's FPC reaches it through
    an extender), on four posts from the back wall, so the XIAO's USB-C port is in the left side.
  - Its two upper buttons: two plungers out through the top, in slotted brackets on the back wall.
    Its two lower buttons: two short plungers through the floor. Its slide switch: a cap on the
    lever, whose stem comes through a slot in the floor.
The underside is a 2 mm wall along the cut for the lean. The four M3 screws go through the back
into the frame's corner posts, in long counterbores; the two lower ones break through that wall
underneath at their back end, where the cut crosses them.

Parts:
  ee05_back.stl        printed on its back, as exported, without supports
  ee05_retainer.stl    the SEN66's retainer plate: flat, three M3 x 8 screws (self-tapping into
                       2.6 mm holes)
  ee05_plunger_top.stl     a top-button plunger: print two
  ee05_plunger_bottom.stl  a bottom-button plunger: print two
  ee05_switch_cap.stl      the slide switch's cap
  ee05_gasket.stl      the gasket's outline, 1.5 mm: print in TPU, or use it as a template to cut
                       closed-cell foam

Coordinates (mm): Seeed's own model of the kit (EN05 4.26 KIT): X to the right seen from the front,
Y up, Z out of the screen. The frame's front face is at Z = -35.32 and its back edge at -48.16.
The numbers below were measured from that model; nothing of Seeed's geometry is used or kept here.

Usage:
  pip install trimesh manifold3d numpy
  python make_ee05_case.py --out stl
"""

import argparse
import math
import os

import numpy as np
import trimesh
from manifold3d import CrossSection, JoinType, Manifold, OpType

SEG = 64

# --- Seeed's frame (measured from their model) ---
F_X0, F_X1 = -63.19, 55.89          # outside, at the back edge
F_Y0, F_Y1 = -42.57, 42.57
F_R = 9.27                           # the corners' radius
F_FRONT, F_BACK = -35.32, -48.16     # front face, back edge
REBATE = 1.03                        # the frame's wall is this thin for its last 1.5 mm at the back
REBATE_Z = -46.8                     # ...from F_BACK to here (the wall is 1.5 thick in front of it)
BOSS_FACE = -46.29                   # where the four corner posts end
BOSSES = [(-45.16, 36.14), (37.47, 36.17), (-45.08, -36.30), (37.37, -36.33)]
TRAY_FREE_Z = -39.5                  # the support plate's back; the tray is empty behind it on the right

# --- EE05 board, as Seeed's model has it (on the support plate's posts) ---
S_PCB = (-29.9, 22.2, -38.6, -13.6)  # the board's outline: x0, x1, y0, y1
PCB_FRONT, PCB_BACK = -49.6, -51.1   # everything else on it is behind it, to -56.7
S_HOLES = [(-6.93, -15.56), (20.23, -15.56), (-6.86, -36.56), (20.23, -36.56)]   # 2.5 mm
S_USB = (-31.44, -25.95, -53.5)      # the XIAO's USB-C: its face (X), centre Y and Z; 8.9 x 4.2
S_LEVER = (-0.6, 0.7, -52.58, -51.88, -39.8)   # the slide switch's lever: x0, x1, z0, z1, tip Y
S_BUTTONS_LOW = [8.75, 14.55]        # X of the two buttons on the lower edge; they point down...
S_BUTTON_LOW_Y = -39.6               # ...to here
S_BUTTONS_UP = [8.15, 14.25]         # the two on the upper edge point up...
S_BUTTON_UP_Y = -12.6                # ...to here
BUTTON_Z = -51.95
BATTERY = (-34.0, 28.5, -0.3, 40.2, -46.4)   # x0, x1, y0, y1, back face

# --- Where this case puts the board: against the left wall, so the USB-C port is in the side.
# The panel's FPC reaches it through an extender. It sits on four posts from the back wall. ---
USB_IN = 0.9                         # the port's face, in from the outside of the wall
BOARD_DX = (F_X0 + USB_IN) - S_USB[0]
BOARD_DY = -31.5 - S_PCB[2]          # as low as the frame's lower-left screw column allows


def on_board(x, y):
    return x + BOARD_DX, y + BOARD_DY


USB = (*on_board(S_USB[0], S_USB[1]), S_USB[2])
LEVER_X = on_board((S_LEVER[0] + S_LEVER[1]) / 2, 0)[0]
LEVER_TIP = S_LEVER[4] + BOARD_DY
LEVER_FACE = S_PCB[2] + BOARD_DY     # the switch's body ends at the board's edge
BUTTONS_LOW = [x + BOARD_DX for x in S_BUTTONS_LOW]
BUTTON_LOW_Y = S_BUTTON_LOW_Y + BOARD_DY
BUTTONS_UP = [x + BOARD_DX for x in S_BUTTONS_UP]
BUTTON_UP_Y = S_BUTTON_UP_Y + BOARD_DY
BOARD_POST_R, BOARD_PILOT = 2.0, 1.7  # M2 self-tapping screws, from the front through the board

# --- The back ---
WALL = 2.0
DEPTH = 75.46                        # the back's outside, as -Z
TILT = math.radians(10)              # lean back on the desk
CHAMFER = 2.5                        # round the back edge (45 degrees, so it prints)
SEAM = 0.5                           # a small chamfer where it meets the frame, so the joint looks intended
CLR = 0.15
RING_W, RING_Z = 1.2, -46.9          # the ring that goes into the frame's rebate

COLUMN_R = 4.0                       # the screw columns
SCREW_HOLE, HEAD_HOLE = 3.4, 6.6
FLOOR_T = 3.0                        # under the head: an M3 x 10 then reaches 6 mm into the post
COLUMN_FACE = BOSS_FACE - 0.1

# --- SEN66 (Sensirion's drawing: 55.2 x 25.6 x 21.3; inlets and outlet on the 55.2 x 25.6 face, the
# connector on the opposite face, 15 to 31 mm from the inlet end) ---
SEN_L, SEN_W, SEN_H = 55.2, 25.6, 21.3
SEN_CLR = 0.5                        # per side, as in the earlier SEN66 pod that fit
SEN_X1 = F_X1 - WALL - SEN_CLR       # against the right wall
SEN_X0 = SEN_X1 - SEN_W
SEN_Y0 = -30.6                       # the inlet end, at the bottom
SEN_Y1 = SEN_Y0 + SEN_L
RETAINER_T = 2.0
SEN_FRONT = F_BACK - RETAINER_T      # its connector face: the retainer is in front of it
SEN_BACK = SEN_FRONT - SEN_H         # its inlet/outlet face
GAP = 2.0                            # to the back wall: 1 mm collar and a 1.5 mm gasket squeezed to 1
COLLAR_H, COLLAR_W = 1.0, 1.2
INLET = (1.0, 12.5)                  # the inlets, along the length from the inlet end (all the width)
OUTLET_C, OUTLET_R = 42.4, 11.0      # the outlet's centre along the length; it is centred across
BACK_IN = SEN_BACK - GAP             # the back wall's inside
assert abs((-DEPTH + WALL) - BACK_IN) < 0.01, (BACK_IN, -DEPTH + WALL)

RETAINER_POSTS = [(24.5, -8.0), (50.5, 28.5), (50.5, -33.6)]
POST_R, POST_HOLE = 3.0, 2.6

# --- Adafruit SEN6x breakout: 25.4 x 17.8, M2.5 holes 2.54 in from each corner ---
BO_X0, BO_Y0 = -8.0, -8.0
BO_W, BO_H = 25.4, 17.8
BO_STANDOFF = 3.0

# --- SFA40 carrier: 16.9 x 14.8 x 3.4 ---
SFA = (17.3, 15.2)
SFA_C = (-43.0, 19.0)
SFA_RECESS = 0.6

# --- USB-C: a hole for the receptacle, and a shallow recess round it for the plug's body ---
USB_HOLE = (9.6, 4.9)
USB_PLUG = (12.6, 7.6)

# --- Plungers: square rods from the upper buttons out through the top of the case ---
PL = 3.0                             # the rod's section
PL_CLR = 0.2                         # per side, in its guides
PL_PROUD = 1.0                       # how far it stands out of the top
PL_GAP = 0.2                         # to the button at rest
PL_GUIDES = [(2.0, 4.5), (22.0, 24.5)]       # the two brackets on the back wall (Y)
PL_LIP = 0.3                         # the snap lips at the front of each guide's slot
PB_D, PB_HOLE = 3.0, 3.4             # the lower buttons' plungers: round, through the floor
PB_RECESS = 0.5                      # below the underside, so the desk never presses them
CAP_TRAVEL = 2.0                     # either way: the switch cap's slot allows this much


# ---------------------------------------------------------------------------------------------
def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def rr(x0, x1, y0, y1, r):
    r = min(r, (x1 - x0) / 2 - 0.01, (y1 - y0) / 2 - 0.01)
    return CrossSection.square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]).translate([x0 + r, y0 + r]).offset(
        r, JoinType.Round, circular_segments=SEG)


def prism(section, z0, z1):
    return section.extrude(z1 - z0).translate([0, 0, z0])


def cyl(x, y, z0, z1, r):
    return Manifold.cylinder(z1 - z0, r, circular_segments=SEG).translate([x, y, z0])


def union(parts):
    return Manifold.batch_boolean(parts, OpType.Add)


OUTLINE = rr(F_X0, F_X1, F_Y0, F_Y1, F_R)


def desk_keep():
    """Everything above the desk: the plane through the frame's bottom back edge, rising 10 degrees
    toward the back."""
    t = math.tan(TILT)
    big = box(-200, 200, 0, 400, -300, 300)
    # rotate about X so that Y' = y + (z - F_BACK) * t ... keep y >= F_Y0 - (z - F_BACK) * t
    ang = math.degrees(math.atan(t))
    return big.rotate([ang, 0, 0]).translate([0, F_Y0, F_BACK])


def floor_y(z, inside=False):
    """The underside's Y at depth z: the cut for the lean, or the inside of the wall along it."""
    y = F_Y0 - (z - F_BACK) * math.tan(TILT)
    return y + WALL / math.cos(TILT) if inside else y


def grille_slots(x0, x1, ys, w):
    return union([box(x0, x1, y - w / 2, y + w / 2, -DEPTH - 1, BACK_IN + 0.01) for y in ys])


def sen_xy(u, w):
    """A point on the SEN66's inlet/outlet face: u along its length from the inlet end, w across."""
    return SEN_X1 - w, SEN_Y0 + u


def back():
    zb = -DEPTH
    # The shell: the frame's outline, a small seam chamfer at the front, 45 degrees round the back
    shell = Manifold.batch_hull([prism(OUTLINE.offset(-SEAM, JoinType.Round, circular_segments=SEG), F_BACK - 0.001, F_BACK),
                                 prism(OUTLINE, zb + CHAMFER, F_BACK - SEAM)])
    shell += Manifold.batch_hull([prism(OUTLINE, zb + CHAMFER, zb + CHAMFER + 0.5),
                                  prism(OUTLINE.offset(-CHAMFER, JoinType.Round, circular_segments=SEG), zb, zb + 0.001)])
    inner = OUTLINE.offset(-WALL, JoinType.Round, circular_segments=SEG)
    s = shell - prism(inner, BACK_IN, F_BACK + 1)
    # The ring into the frame's rebate
    ring = OUTLINE.offset(-(REBATE + CLR), JoinType.Round, circular_segments=SEG) - \
        OUTLINE.offset(-(REBATE + CLR + RING_W), JoinType.Round, circular_segments=SEG)
    s += prism(ring, F_BACK - 0.01, RING_Z)
    # The floor: the lean cut takes the bottom wall away toward the back, so put a wall back along
    # the cut plane
    s += shell ^ (desk_keep() - desk_keep().translate([0, WALL / math.cos(TILT), 0]))

    add, cut = [], []
    # Screw columns: from the frame's posts to the back wall, an M3 through the floor, the head in a
    # long counterbore from the back
    for (bx, by) in BOSSES:
        add.append(cyl(bx, by, BACK_IN - 0.01, COLUMN_FACE, COLUMN_R))
        cut.append(cyl(bx, by, COLUMN_FACE - FLOOR_T - 0.01, COLUMN_FACE + 1, SCREW_HOLE / 2))
        cut.append(cyl(bx, by, zb - 1, COLUMN_FACE - FLOOR_T, HEAD_HOLE / 2))

    # Battery: three ribs from the back wall to just behind it
    for x in (-30.0, -2.0, 20.0):
        add.append(box(x - 0.8, x + 0.8, 12.0, 36.0, BACK_IN - 0.01, BATTERY[4] - 0.3))

    # SEN66 pocket: a rib on its left and one above it, halfway up its sides
    z_rib = SEN_BACK + SEN_H * 0.45
    add.append(box(SEN_X0 - SEN_CLR - 1.3, SEN_X0 - SEN_CLR, SEN_Y0, SEN_Y1 + SEN_CLR, BACK_IN - 0.01, z_rib))
    add.append(box(SEN_X0 - SEN_CLR - 1.3, SEN_X1 + SEN_CLR + 0.01, SEN_Y1 + SEN_CLR, SEN_Y1 + SEN_CLR + 1.3, BACK_IN - 0.01, z_rib))
    # ...the gasket collars, and the grilles inside them
    ux0, ux1 = INLET
    xa, ya = sen_xy(ux0, SEN_W - 1.0)
    xb, yb = sen_xy(ux1, 1.0)
    collar_in = (CrossSection.square([xb - xa, yb - ya]).translate([xa, ya]))
    add.append(prism(collar_in - collar_in.offset(-COLLAR_W, JoinType.Miter), BACK_IN - 0.01, BACK_IN + COLLAR_H))
    oc = sen_xy(OUTLET_C, SEN_W / 2)
    ring_out = CrossSection.circle(OUTLET_R + COLLAR_W, SEG) - CrossSection.circle(OUTLET_R, SEG)
    add.append(prism(ring_out.translate(list(oc)), BACK_IN - 0.01, BACK_IN + COLLAR_H))
    # inlet grille: three slots across the width (94 mm^2 open; Sensirion asks for 56 or more)
    cut.append(grille_slots(xa + 1.6, xb - 1.6, [ya + COLLAR_W + 1.2 + 2.95 * k for k in range(3)], 1.6))
    # outlet grille: slots across the circle (about 210 mm^2; Sensirion asks for 148 or more)
    slots = []
    for k in range(-3, 4):
        yc = oc[1] + 3.0 * k
        h = math.sqrt(max(0.0, (OUTLET_R - 0.6) ** 2 - (abs(yc - oc[1]) + 0.9) ** 2))
        if h > 2:
            slots.append(box(oc[0] - h, oc[0] + h, yc - 0.9, yc + 0.9, zb - 1, BACK_IN + 0.01))
    cut.append(union(slots))
    # The retainer's three posts
    for (px, py) in RETAINER_POSTS:
        add.append(cyl(px, py, BACK_IN - 0.01, SEN_FRONT, POST_R))
        cut.append(cyl(px, py, SEN_FRONT - 9, SEN_FRONT + 1, POST_HOLE / 2))

    # Breakout: four standoffs with pegs (M2.5 holes, so 2.2 pegs)
    for (hx, hy) in ((2.54, 2.54), (BO_W - 2.54, 2.54), (2.54, BO_H - 2.54), (BO_W - 2.54, BO_H - 2.54)):
        x, y = BO_X0 + hx, BO_Y0 + hy
        add.append(cyl(x, y, BACK_IN - 0.01, BACK_IN + BO_STANDOFF, 2.5))
        add.append(Manifold.cylinder(1.6 + 1.0, 1.1, 0.9, circular_segments=SEG).translate(
            [x, y, BACK_IN + BO_STANDOFF - 0.01]))

    # SFA40: a pocket in the back wall with a low rim, and a grille
    sx0, sx1 = SFA_C[0] - SFA[0] / 2, SFA_C[0] + SFA[0] / 2
    sy0, sy1 = SFA_C[1] - SFA[1] / 2, SFA_C[1] + SFA[1] / 2
    rim = CrossSection.square([SFA[0] + 2.4, SFA[1] + 2.4]).translate([sx0 - 1.2, sy0 - 1.2]) - \
        CrossSection.square([SFA[0] + 0.2, SFA[1] + 0.2]).translate([sx0 - 0.1, sy0 - 0.1])
    add.append(prism(rim, BACK_IN - 0.01, BACK_IN + 1.5))
    cut.append(box(sx0, sx1, sy0, sy1, BACK_IN - SFA_RECESS, BACK_IN + 0.01))
    cut.append(grille_slots(sx0 + 3, sx1 - 3, [SFA_C[1] + 2.8 * k for k in (-1.5, -0.5, 0.5, 1.5)], 1.5))

    # The EE05 board: four posts from the back wall to its back face
    for hx, hy in S_HOLES:
        x, y = on_board(hx, hy)
        add.append(cyl(x, y, BACK_IN - 0.01, PCB_BACK, BOARD_POST_R))
        cut.append(cyl(x, y, PCB_BACK - 8, PCB_BACK + 1, BOARD_PILOT / 2))

    # USB-C, in the left side: the receptacle's hole, and the plug's recess round it
    ux, uy, uz = USB
    cut.append(box(F_X0 - 1, F_X0 + WALL + 1, uy - USB_HOLE[0] / 2, uy + USB_HOLE[0] / 2, uz - USB_HOLE[1] / 2, uz + USB_HOLE[1] / 2))
    cut.append(box(F_X0 - 1, ux - 0.1, uy - USB_PLUG[0] / 2, uy + USB_PLUG[0] / 2, uz - USB_PLUG[1] / 2, uz + USB_PLUG[1] / 2))

    s = (s + union(add)) - union(cut)
    # Underneath: the lower buttons' plungers, and the slot for the switch cap's stem
    for bx in BUTTONS_LOW:
        s -= Manifold.cylinder(20, PB_HOLE / 2, circular_segments=SEG).rotate([-90, 0, 0]).translate([bx, F_Y0 - 10, BUTTON_Z])
    zc = (S_LEVER[2] + S_LEVER[3]) / 2
    s -= box(LEVER_X - 1.0 - CAP_TRAVEL - 0.3, LEVER_X + 1.0 + CAP_TRAVEL + 0.3, F_Y0 - 10, LEVER_FACE - 3,
             zc - 1.25, zc + 1.25)
    # The upper buttons: two plungers out through the top. Each runs in a square hole in the top
    # wall and two brackets on the back wall, whose slots open forward so the rod snaps in.
    h = PL / 2 + PL_CLR
    for bx in BUTTONS_UP:
        s -= box(bx - h, bx + h, F_Y1 - WALL - 1, F_Y1 + 1, BUTTON_Z - h, BUTTON_Z + h)
    zf = BUTTON_Z + h + 1.2                        # the brackets' front face
    for (y0, y1) in PL_GUIDES:
        s += box(min(BUTTONS_UP) - h - 1.6, max(BUTTONS_UP) + h + 1.6, y0, y1, BACK_IN - 0.01, zf)
        for bx in BUTTONS_UP:
            s -= box(bx - h, bx + h, y0 - 1, y1 + 1, BUTTON_Z - h, BUTTON_Z + h)
            s -= box(bx - h + PL_LIP, bx + h - PL_LIP, y0 - 1, y1 + 1, BUTTON_Z, zf + 1)
    # Lean: cut level with the desk
    s = s ^ desk_keep()
    return s


def retainer():
    # Two bars across the SEN66's connector face, one at each end, joined along its left side, so the
    # middle of the face (where the connector is, 15 to 31 mm from the inlet end) is open all the way
    # across. The left side stays clear of the EE05 board (which reaches X = 22.2) and of Seeed's
    # board post at (20.2, -16.3).
    x0, x1 = 22.6, SEN_X1
    y0, y1 = SEN_Y0, SEN_Y1 + 1.6 + 5.0
    plate = CrossSection.square([x1 - x0, y1 - y0]).translate([x0, y0])
    plate += CrossSection.square([x1 - 48.0, SEN_Y0 + 36.3]).translate([48.0, -36.3])   # the tab to the lower post
    plate += CrossSection.circle(POST_R + 1.0, SEG).translate(list(RETAINER_POSTS[0]))
    plate -= CrossSection.square([SEN_X1 + 1 - SEN_X0, SEN_L - 12.0]).translate([SEN_X0, SEN_Y0 + 6.0])
    plate -= CrossSection.square([3.3, 8.6]).translate([22.0, -20.6])
    for (px, py) in RETAINER_POSTS:
        plate -= CrossSection.circle(1.7, SEG).translate([px, py])
    return prism(plate, SEN_FRONT, F_BACK)


def gasket():
    xa, ya = sen_xy(INLET[0], SEN_W - 1.0)
    xb, yb = sen_xy(INLET[1], 1.0)
    rect = CrossSection.square([xb - xa, yb - ya]).translate([xa, ya])
    g = rect.offset(0.6, JoinType.Miter) - rect.offset(-(COLLAR_W + 0.6), JoinType.Miter)
    oc = sen_xy(OUTLET_C, SEN_W / 2)
    g += (CrossSection.circle(OUTLET_R + COLLAR_W + 0.6, SEG) - CrossSection.circle(OUTLET_R - 0.6, SEG)).translate(list(oc))
    return prism(g, 0, 1.5)


def plunger(bx=0.0):
    """One rod, where it sits over the button at X = bx: from just above the button to PL_PROUD out
    of the top, with a collar inside the top wall that stops it falling out."""
    y0, y1 = BUTTON_UP_Y + PL_GAP, F_Y1 + PL_PROUD
    rod = box(bx - PL / 2, bx + PL / 2, y0, y1, BUTTON_Z - PL / 2, BUTTON_Z + PL / 2)
    yc = F_Y1 - WALL - 0.4                          # 0.4 of travel before the collar meets the wall
    return rod + box(bx - 2.5, bx + 2.5, yc - 2.0, yc, BUTTON_Z - PL / 2, BUTTON_Z + PL / 2)


def plunger_low(bx=0.0):
    """A lower button's plunger, where it sits under the button at X = bx: a rod up through the floor,
    with a collar inside that it rests on."""
    y0, y1 = floor_y(BUTTON_Z) + PB_RECESS, BUTTON_LOW_Y - PL_GAP
    yc = floor_y(BUTTON_Z, inside=True) + 0.45     # clear of the sloping floor under its edge
    rod = Manifold.cylinder(y1 - y0, PB_D / 2, circular_segments=SEG).rotate([-90, 0, 0]).translate([bx, y0, BUTTON_Z])
    collar = Manifold.cylinder(1.0, 2.5, circular_segments=SEG).rotate([-90, 0, 0]).translate([bx, yc, BUTTON_Z])
    return rod + collar


def switch_cap():
    """The slide switch's cap, where it sits: a block on the floor whose socket takes the lever (the
    socket is open toward the front, so the lever slides in as the board goes in), and a stem
    down through the slot in the floor."""
    zc = (S_LEVER[2] + S_LEVER[3]) / 2
    top = LEVER_FACE - 0.2
    bottom = floor_y(zc - 1.3, inside=True) + 0.3
    body = box(LEVER_X - 1.8, LEVER_X + 1.8, bottom, top, zc - 1.3, zc + 1.3)
    hw = (S_LEVER[1] - S_LEVER[0]) / 2 + 0.15
    body -= box(LEVER_X - hw, LEVER_X + hw, LEVER_TIP - 0.1, top + 1, S_LEVER[2] - 0.15, zc + 2)
    stem = box(LEVER_X - 1.0, LEVER_X + 1.0, floor_y(zc - 1.0) + 0.4, bottom + 0.01, zc - 1.0, zc + 1.0)
    return body + stem


def on_bed(m):
    lo = np.asarray(m.bounding_box()[:3])
    return m.translate([0, 0, -lo[2]])


def to_trimesh(m):
    mesh = m.to_mesh()
    return trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="stl")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    b = back()
    # Print on its back: flip so the back wall is on the bed
    to_trimesh(on_bed(b.rotate([180, 0, 0]))).export(os.path.join(args.out, "ee05_back.stl"))
    to_trimesh(on_bed(retainer())).export(os.path.join(args.out, "ee05_retainer.stl"))
    to_trimesh(gasket()).export(os.path.join(args.out, "ee05_gasket.stl"))
    to_trimesh(on_bed(plunger())).export(os.path.join(args.out, "ee05_plunger_top.stl"))   # print two
    to_trimesh(on_bed(plunger_low().rotate([90, 0, 0]))).export(os.path.join(args.out, "ee05_plunger_bottom.stl"))
    to_trimesh(on_bed(switch_cap().rotate([-90, 0, 0]))).export(os.path.join(args.out, "ee05_switch_cap.stl"))
    # The parts where they sit, for checking and pictures
    to_trimesh(b).export(os.path.join(args.out, "_ee05_back_in_place.stl"))
    to_trimesh(retainer()).export(os.path.join(args.out, "_ee05_retainer_in_place.stl"))
    to_trimesh(plunger(BUTTONS_UP[0]) + plunger(BUTTONS_UP[1]) + plunger_low(BUTTONS_LOW[0]) +
               plunger_low(BUTTONS_LOW[1]) + switch_cap()).export(os.path.join(args.out, "_ee05_plungers_in_place.stl"))
    print("board moved by", round(BOARD_DX, 2), round(BOARD_DY, 2))
    print("back", b.volume(), "genus", b.genus())


if __name__ == "__main__":
    main()
