"""
Exports EE05_SEN66_SFA40_Full_Assembly.step (Compact 119x84mm 15-deg Wedge) containing
all 6 enclosure parts PLUS every real reference CAD model in exact assembled coordinates:
  - SCREEN.step (4.26" ePaper panel)
  - XIAO ePaper Display Board EE05.step
  - PaperAir EE05 B2B Sensor Carrier PCB (blue soldermask, rounded corners, latest rev) + 2x 4.24mm M2 spacers
  - PS_CD_SEN6x_D1.STEP (Sensirion SEN66, fan facing rear cutouts)
  - SFA40 Breakout (PCB + real Sensirion STEP_file_SFA40.stp)
  - CNC Kitchen M3_Standard.step (4x) and M2_Short.step heat-set inserts
"""

import os
import sys
import cadquery as cq
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "ee05_sensor_board")))
import build_enclosure as be
import generate_pcb as pcb

REF_DIR = os.environ.get("PAPERAIR_REF_DIR", os.path.join(os.path.expanduser("~"), "Documents", "ee05 sen66"))
SCREEN_STEP = os.path.join(REF_DIR, "SCREEN.step")
SIM_PNG = os.path.normpath(os.path.join(HERE, "..", "..", "preview", "ee05", "fresh.png"))
OUT_STEP = os.path.join(REF_DIR, "enclosure_design", "EE05_SEN66_SFA40_Full_Assembly.step")

print("Building compact enclosure parts...")
rear = be.build_rear_housing()
front = be.build_front_bezel_world()
disp_ret = be.place_display_retainer_world(be.build_display_retainer())
sfa40_ret = be.build_sfa40_retainer().translate((be.SFA_CLAMP_PT[0], be.SFA_CLAMP_PT[1], be.SFA_PCB_BACK_Z))
btn = be.build_button_plunger()
sen66_ret_cx = 0.5 * (be.SEN66_BOSS_PTS[0][0] + be.SEN66_BOSS_PTS[1][0])
sen66_ret = be.build_sen66_retainer().translate((sen66_ret_cx, be.SEN66_STRAP_Y, be.REAR_WALL_T + be.SEN66_D))

print("Importing reference CAD models...")
screen = cq.importers.importStep(SCREEN_STEP)
sen66 = cq.importers.importStep(os.path.join(REF_DIR, "PS_CD_SEN6x_D1.STEP"))
ee05 = cq.importers.importStep(os.path.join(REF_DIR, "XIAO ePaper Display Board EE05.step"))
sfa40_step = cq.importers.importStep(os.path.join(REF_DIR, "STEP_file_SFA40.stp"))
ins_m3 = cq.importers.importStep(os.path.join(REF_DIR, "M3_Standard.step"))
ins_m2 = cq.importers.importStep(os.path.join(REF_DIR, "M2_Short.step"))

# 1. SCREEN.step -> front glass at w = -FRONT_WALL_T in Front-Bezel local frame, then rotated into World
sb = screen.val().BoundingBox()
screen_placed = (
    screen
    .translate((be.PANEL_CU - (sb.xmin + sb.xmax) / 2.0, be.PANEL_CV - (sb.ymin + sb.ymax) / 2.0, -be.FRONT_WALL_T - sb.zmax))
    .rotate((0, 0, 0), (1, 0, 0), -be.TILT_DEG)
    .translate((0.0, be.FRONT_CY, be.FRONT_CZ))
)

# 2. PS_CD_SEN6x_D1.STEP -> rotate -90 deg around X so fan/inlet face sits flush at Z = REAR_WALL_T
sen66_rot = sen66.rotate((0, 0, 0), (1, 0, 0), -90)
s6b = sen66_rot.val().BoundingBox()
sen66_placed = sen66_rot.translate((
    be.SEN66_X0 - s6b.xmin,
    be.SEN66_Y0 - s6b.ymin,
    be.REAR_WALL_T - s6b.zmin,
))

# 3. Custom PaperAir EE05 B2B Sensor Carrier PCB (mated onto XIAO J3, F.Cu at Z_ee = 5.75 mm) + 2x 4.24mm M2 spacers
Z_CARRIER_FCU = be.REAR_WALL_T + be.EE05_STANDOFF_H + 5.75
CARRIER_T = 1.60
_cpts = []
for _p in pcb.OUTLINE_PTS:
    if not _cpts or (abs(_p[0] - _cpts[-1][0]) > 1e-5 or abs(_p[1] - _cpts[-1][1]) > 1e-5):
        _cpts.append(_p)
if abs(_cpts[0][0] - _cpts[-1][0]) < 1e-5 and abs(_cpts[0][1] - _cpts[-1][1]) < 1e-5:
    _cpts.pop()

carrier_pcb = (
    cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU)
    .polyline([(be.EE05_X0 + x, be.EE05_Y0 + y) for x, y in _cpts])
    .close().extrude(CARRIER_T)
)
_comps = {c["ref"]: c for c in pcb.COMPONENTS}
for _ref in ("H1", "H2"):
    _c = _comps[_ref]
    carrier_pcb = carrier_pcb.cut(
        cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU - 0.5)
        .center(be.EE05_X0 + _c["x"], be.EE05_Y0 + _c["y"]).circle(1.1).extrude(CARRIER_T + 1.0)
    )
_j3c = _comps["J3"]
for _i in range(4):
    _hx = _j3c["x"] - 3.81 + 2.54 * _i
    carrier_pcb = carrier_pcb.cut(
        cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU - 0.5)
        .center(be.EE05_X0 + _hx, be.EE05_Y0 + _j3c["y"]).circle(0.5).extrude(CARRIER_T + 1.0)
    )

_j1c, _j2c, _u1c = _comps["J1"], _comps["J2"], _comps["U1"]
carrier_j1 = cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU - 2.40).center(be.EE05_X0 + _j1c["x"], be.EE05_Y0 + _j1c["y"]).rect(3.38, 8.60).extrude(2.40)
carrier_j2 = cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU - 4.15).center(be.EE05_X0 + _j2c["x"], be.EE05_Y0 + _j2c["y"]).rect(9.25, 4.50).extrude(4.15)
carrier_u1 = cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU - 1.45).center(be.EE05_X0 + _u1c["x"], be.EE05_Y0 + _u1c["y"]).rect(3.0, 3.0).extrude(1.45)
carrier_passives = None
for _ref in ("C1", "C2", "C3", "C4", "C5", "R1", "R2", "R3"):
    _c = _comps[_ref]
    _w, _h, _dz = (2.1, 1.3, 1.35) if "0805" in _c["fp"] else (1.7, 0.9, 0.90 if _ref.startswith("C") else 0.60)
    if int(round(_c["rot"])) % 180 == 90:
        _w, _h = _h, _w
    _b = cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU - _dz).center(be.EE05_X0 + _c["x"], be.EE05_Y0 + _c["y"]).rect(_w, _h).extrude(_dz)
    carrier_passives = _b if carrier_passives is None else carrier_passives.union(_b)
# Low-profile right-angle 4-pin header (or soldered wires) at J3 -> 3.0 mm tall, clears angled Display Retainer cleanly!
carrier_j3 = cq.Workplane("XY").workplane(offset=Z_CARRIER_FCU + CARRIER_T).center(be.EE05_X0 + _j3c["x"], be.EE05_Y0 + _j3c["y"]).rect(10.2, 2.6).extrude(3.0)
carrier_spacers = (
    be.build_carrier_spacer().translate((be.EE05_X0 + _comps["H1"]["x"], be.EE05_Y0 + _comps["H1"]["y"], be.REAR_WALL_T + be.EE05_STANDOFF_H + 1.51))
    .union(be.build_carrier_spacer().translate((be.EE05_X0 + _comps["H2"]["x"], be.EE05_Y0 + _comps["H2"]["y"], be.REAR_WALL_T + be.EE05_STANDOFF_H + 1.51)))
)

# 4. XIAO ePaper Display Board EE05.step -> upper-left, flush USB-C on left wall
ee05_solids = sorted(ee05.solids().vals(), key=lambda s: s.Volume(), reverse=True)
eb_pcb = ee05_solids[0].BoundingBox()
ee05_placed = ee05.translate((
    be.EE05_X0 - eb_pcb.xmin,
    be.EE05_Y0 - eb_pcb.ymin,
    (be.REAR_WALL_T + be.EE05_STANDOFF_H) - eb_pcb.zmin,
))

# 5. Real Sensirion STEP_file_SFA40.stp (10.0 x 13.0 x 2.40 mm) + measured 17.0 x 14.7 x 1.0 mm breakout PCB
# Rotate 90 deg around Z (10.0 along X, 13.0 along Y), flip 180 deg around X so white membrane faces -Z (rear window),
# and place sub-board top step (Z_step=1.00) flush on SFA_PLAT_Z = 3.40 mm (sub-board at Z=3.40..4.36, membrane at Z=1.96).
sfa_sensor_rot = sfa40_step.rotate((0, 0, 0), (0, 0, 1), 90).rotate((0, 0, 0), (1, 0, 0), 180)
sfa_sb = sfa_sensor_rot.val().BoundingBox()
# After flip: zmax = -0.04 (sub-board back against breakout PCB), zmin = -2.44 (membrane), step at z = -1.00 -> move step to SFA_PLAT_Z
sfa_sensor_placed = sfa_sensor_rot.translate((
    be.SFA_WIN_CX - 0.5 * (sfa_sb.xmin + sfa_sb.xmax),
    be.SFA_WIN_CY - 0.5 * (sfa_sb.ymin + sfa_sb.ymax),
    be.SFA_PLAT_Z + 1.00,
))
sfa_pcb = (
    cq.Workplane("XY")
    .workplane(offset=be.SFA_PLAT_Z + be.SFA_SUB_T)
    .center(be.SFA_X0 + be.SFA_W / 2.0, be.SFA_Y0 + be.SFA_H / 2.0)
    .rect(be.SFA_W, be.SFA_H)
    .extrude(be.SFA_PCB_T)
)

# --- Boolean Interference Verification ---
print("Verifying boolean interferences (0.000 = CLEAN):")
top_ee05 = cq.Workplane(cq.Compound.makeCompound(ee05_solids[:25])).translate((
    be.EE05_X0 - eb_pcb.xmin,
    be.EE05_Y0 - eb_pcb.ymin,
    (be.REAR_WALL_T + be.EE05_STANDOFF_H) - eb_pcb.zmin,
))
for label, a, b in [
    ("Rear vs Front", rear, front),
    ("Rear vs DispRet", rear, disp_ret),
    ("Front vs DispRet", front, disp_ret),
    ("Front vs SCREEN", front, screen_placed),
    ("DispRet vs SCREEN", disp_ret, screen_placed),
    ("Rear vs Real EE05", rear, top_ee05),
    ("CarrierPCB vs Rear", carrier_pcb, rear),
    ("CarrierPCB vs EE05", carrier_pcb, top_ee05),
    ("CarrierPCB vs DispRet", carrier_pcb, disp_ret),
    ("CarrierJ2 vs Rear", carrier_j2, rear),
    ("CarrierJ2 vs EE05", carrier_j2, top_ee05),
    ("CarrierJ3 vs DispRet", carrier_j3, disp_ret),
    ("Spacers vs EE05", carrier_spacers, top_ee05),
    ("Rear vs Real SEN66", rear, sen66_placed),
    ("SEN66Ret vs Rear", sen66_ret, rear),
    ("SEN66Ret vs SEN66", sen66_ret, sen66_placed),
    ("SEN66Ret vs Front", sen66_ret, front),
    ("SEN66Ret vs DispRet", sen66_ret, disp_ret),
    ("SFA40Ret vs Rear", sfa40_ret, rear),
    ("SFA40Ret vs SFA40", sfa40_ret, sfa_pcb),
    ("Rear vs SFA40 PCB", rear, sfa_pcb),
    ("Rear vs Real SFA40", rear, sfa_sensor_placed),
    ("SEN66 vs DispRet", sen66_placed, disp_ret),
    ("EE05 vs DispRet", top_ee05, disp_ret),
]:
    v = sum(s.Volume() for s in a.intersect(b).solids().vals())
    print(f"  {label:20s}: {v:.4f} mm^3")
print(f"  Rear solids={len(rear.solids().vals())} valid={rear.val().isValid()} | Front solids={len(front.solids().vals())} valid={front.val().isValid()}")

# --- Build planar vector ePaper artwork from preview/ee05/fresh.png (800x480) ---
def build_screen_artwork(png_path):
    """Decompose the 4-level simulated ePaper PNG into crisp colored planar STEP faces."""
    im = Image.open(png_path).convert("L")
    a = np.array(im)  # (H, W) = (480, 800)
    h, w = a.shape
    black = a < 140
    # 3x3 dilation to exclude 1-px anti-aliasing fringes from the chart-fill grey mask
    p = np.pad(black, 1)
    dil = (
        p[:-2, :-2] | p[:-2, 1:-1] | p[:-2, 2:]
        | p[1:-1, :-2] | p[1:-1, 1:-1] | p[1:-1, 2:]
        | p[2:, :-2] | p[2:, 1:-1] | p[2:, 2:]
    )
    lightgrey = (a >= 140) & (a < 198) & (~dil)

    def decompose(mask):
        m = mask.copy()
        rects = []
        for y in range(h):
            x = 0
            row = m[y]
            while x < w:
                if not row[x]:
                    x += 1
                    continue
                x1 = x
                while x1 < w and row[x1]:
                    x1 += 1
                y1 = y + 1
                while y1 < h and m[y1, x:x1].all():
                    y1 += 1
                m[y:y1, x:x1] = False
                rects.append((x, y, x1, y1))
                x = x1
        return rects

    dx, dy = be.WIN_W / w, be.WIN_H / h

    def make_layer(rects, w_off):
        faces = []
        for x0, y0, x1, y1 in rects:
            u0 = be.WIN_CU - be.WIN_W / 2.0 + x0 * dx
            u1 = be.WIN_CU - be.WIN_W / 2.0 + x1 * dx
            v1 = be.WIN_CV + be.WIN_H / 2.0 - y0 * dy
            v0 = be.WIN_CV + be.WIN_H / 2.0 - y1 * dy
            wire = cq.Wire.makePolygon(
                [cq.Vector(u0, v0, w_off), cq.Vector(u1, v0, w_off),
                 cq.Vector(u1, v1, w_off), cq.Vector(u0, v1, w_off)],
                close=True,
            )
            faces.append(cq.Face.makeFromWires(wire))
        comp = cq.Workplane(cq.Compound.makeCompound(faces))
        return (
            comp
            .rotate((0, 0, 0), (1, 0, 0), -be.TILT_DEG)
            .translate((0.0, be.FRONT_CY, be.FRONT_CZ))
        )

    r_k = decompose(black)
    r_lg = decompose(lightgrey)
    print(f"Built screen UI artwork from {os.path.basename(png_path)}: {len(r_k)} black + {len(r_lg)} grey faces")
    w_glass = -be.FRONT_WALL_T
    return (
        make_layer([(0, 0, w, h)], w_glass + 0.03),
        make_layer(r_lg, w_glass + 0.06),
        make_layer(r_k, w_glass + 0.09),
    )


# --- Build full STEP Assembly (oriented standing upright on Z=0 desk, screen facing -Y Front) ---
STAND = cq.Location(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 90)
assy = cq.Assembly(name="EE05_SEN66_SFA40_Compact_Wedge")


def add_standing(shape, name, color, loc=None):
    full_loc = STAND if loc is None else (STAND * loc)
    assy.add(shape, name=name, loc=full_loc, color=color)


add_standing(rear, "01_rear_housing", cq.Color(0.24, 0.27, 0.32, 1.0))
add_standing(front, "02_front_bezel", cq.Color(0.90, 0.91, 0.93, 1.0))
add_standing(disp_ret, "03_display_retainer", cq.Color(0.45, 0.55, 0.65, 1.0))
add_standing(sfa40_ret, "04_sfa40_retainer", cq.Color(0.85, 0.45, 0.20, 1.0))
add_standing(sen66_ret, "06_sen66_retainer", cq.Color(0.85, 0.45, 0.20, 1.0))
for i, bx in enumerate(be.EE05_BTN_XS, 1):
    # Plunger base sits against inner top wall (Y = WORLD_H - WALL_T - 2.40 = 76.14 mm, 0.14 mm clear of KEY2/KEY3 nibs at 76.00)
    loc = cq.Location(cq.Vector(bx, be.WORLD_H - be.WALL_T - 2.40, be.EE05_BTN_Z)) * cq.Location(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), -90)
    add_standing(btn, f"05_button_plunger_{i}", cq.Color(0.85, 0.28, 0.22, 1.0), loc=loc)

add_standing(screen_placed, "comp_4_26_ePaper_SCREEN", cq.Color(0.18, 0.20, 0.24, 1.0))
if os.path.isfile(SIM_PNG):
    ui_bg, ui_grey, ui_black = build_screen_artwork(SIM_PNG)
    add_standing(ui_bg, "screen_ui_paper_bg", cq.Color(0.83, 0.85, 0.84, 1.0))
    add_standing(ui_grey, "screen_ui_chart_fill", cq.Color(0.67, 0.69, 0.69, 1.0))
    add_standing(ui_black, "screen_ui_ink", cq.Color(0.11, 0.12, 0.12, 1.0))

add_standing(sen66_placed, "comp_Sensirion_SEN66", cq.Color(0.15, 0.16, 0.18, 1.0))
add_standing(ee05_placed, "comp_Seeed_EE05_Board", cq.Color(0.10, 0.42, 0.24, 1.0))
add_standing(carrier_pcb, "comp_PaperAir_B2B_Carrier_PCB", cq.Color(0.06, 0.22, 0.50, 1.0))
add_standing(carrier_j1, "comp_Carrier_J1_DF40HC", cq.Color(0.20, 0.20, 0.22, 1.0))
add_standing(carrier_j2, "comp_Carrier_J2_JST_GH", cq.Color(0.95, 0.93, 0.86, 1.0))
add_standing(carrier_u1, "comp_Carrier_U1_ME6211", cq.Color(0.14, 0.14, 0.16, 1.0))
add_standing(carrier_passives, "comp_Carrier_SMD_Passives", cq.Color(0.68, 0.48, 0.20, 1.0))
add_standing(carrier_j3, "comp_Carrier_J3_SFA40_Hdr", cq.Color(0.12, 0.12, 0.14, 1.0))
add_standing(carrier_spacers, "comp_Carrier_M2x4_24_Spacers", cq.Color(0.88, 0.88, 0.85, 1.0))
add_standing(sfa_pcb, "comp_SFA40_Breakout_PCB", cq.Color(0.14, 0.52, 0.25, 1.0))
add_standing(sfa_sensor_placed, "comp_Sensirion_SFA40", cq.Color(0.88, 0.88, 0.86, 1.0))

# CNC Kitchen Brass Heat-Set Inserts
brass = cq.Color(0.83, 0.68, 0.28, 1.0)
for i, (x, y) in enumerate(be.MAIN_M3_PTS, 1):
    add_standing(ins_m3, f"insert_M3x5_7_front_{i}", brass, loc=cq.Location(cq.Vector(x, y, be.z_split_at(y))))

for i, (u, v) in enumerate(be.DISP_RET_UVS, 1):
    ins_f = (
        ins_m2
        .translate((u, v, -be.FRONT_WALL_T - 4.4))
        .rotate((0, 0, 0), (1, 0, 0), -be.TILT_DEG)
        .translate((0.0, be.FRONT_CY, be.FRONT_CZ))
    )
    add_standing(ins_f, f"insert_M2x3_front_{i}", brass)

ins_m2_top = ins_m2.rotate((0, 0, 0), (1, 0, 0), 180)
rear_m2_pts = (
    [(be.SFA_CLAMP_PT[0], be.SFA_CLAMP_PT[1], be.REAR_WALL_T + be.SFA_BOSS_H, "SFA40")]
    + [(x, y, be.REAR_WALL_T + be.SEN66_BOSS_H, f"SEN66_{i}") for i, (x, y) in enumerate(be.SEN66_BOSS_PTS, 1)]
    + [(x, y, be.REAR_WALL_T + be.EE05_STANDOFF_H, f"EE05_{i}") for i, (x, y) in enumerate(be.EE05_HOLES, 1)]
)
for x, y, z_top, label in rear_m2_pts:
    add_standing(ins_m2_top, f"insert_M2x3_rear_{label}", brass, loc=cq.Location(cq.Vector(x, y, z_top)))

bb_stand = front.rotate((0, 0, 0), (1, 0, 0), 90).val().BoundingBox()
print(f"Standing envelope: X=[{bb_stand.xmin:.1f},{bb_stand.xmax:.1f}] Y=[{bb_stand.ymin:.1f},{bb_stand.ymax:.1f}] Z=[{bb_stand.zmin:.1f},{bb_stand.zmax:.1f}]")
print(f"Exporting full assembly STEP to {OUT_STEP} ...")
assy.export(OUT_STEP)
print(f"Done! Size: {os.path.getsize(OUT_STEP) / (1024*1024):.2f} MB")
