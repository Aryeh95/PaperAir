"""
Exports EE05_SEN66_SFA40_Full_Assembly.step (Compact 119x84mm 15-deg Wedge) containing
all 5 enclosure parts PLUS every real reference CAD model in exact assembled coordinates:
  - SCREEN.step (4.26" ePaper panel)
  - XIAO ePaper Display Board EE05.step
  - PS_CD_SEN6x_D1.STEP (Sensirion SEN66, fan facing rear cutouts)
  - 6331 SEN6X Breakout.step (Adafruit SEN6x Breakout, upper zone beside EE05)
  - SFA40 Breakout (PCB + metal cap)
  - CNC Kitchen M3_Standard.step (4x) and M2_Short.step (13x) heat-set inserts
"""

import os
import sys
import cadquery as cq

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_enclosure as be

REF_DIR = os.environ.get("PAPERAIR_REF_DIR", r"C:\Users\Aryeh\Documents\ee05 sen66")
SCREEN_STEP = os.path.join(REF_DIR, "SCREEN.step")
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
brk6331 = cq.importers.importStep(os.path.join(REF_DIR, "6331 SEN6X Breakout.step"))
ee05 = cq.importers.importStep(os.path.join(REF_DIR, "XIAO ePaper Display Board EE05.step"))
sfa40_step = cq.importers.importStep(os.path.join(REF_DIR, "STEP_file_SFA40.stp"))
ins_m3 = cq.importers.importStep(os.path.join(REF_DIR, "M3_Standard.step"))
ins_m2 = cq.importers.importStep(os.path.join(REF_DIR, "M2_Short.step"))

# 1. SCREEN.step -> front glass at w = -FRONT_WALL_T in Front-Bezel local frame, then rotated into World
sb = screen.val().BoundingBox()
screen_placed = (
    screen
    .translate((be.PANEL_CU - (sb.xmin + sb.xmax) / 2.0, -(sb.ymin + sb.ymax) / 2.0, -be.FRONT_WALL_T - sb.zmax))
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

# 3. 6331 SEN6X Breakout.step -> upper zone beside EE05
bb6 = brk6331.val().BoundingBox()
brk_placed = brk6331.translate((
    be.BRK_X0 - bb6.xmin,
    be.BRK_Y0 - bb6.ymin,
    (be.REAR_WALL_T + be.BRK_STANDOFF_H) - bb6.zmin,
))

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
    ("Rear vs Real 6331", rear, brk_placed),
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
    ("6331 vs DispRet", brk_placed, disp_ret),
]:
    v = sum(s.Volume() for s in a.intersect(b).solids().vals())
    print(f"  {label:20s}: {v:.4f} mm^3")
print(f"  Rear solids={len(rear.solids().vals())} valid={rear.val().isValid()} | Front solids={len(front.solids().vals())} valid={front.val().isValid()}")

# --- Build full STEP Assembly ---
assy = cq.Assembly(name="EE05_SEN66_SFA40_Compact_Wedge")
assy.add(rear, name="01_rear_housing", color=cq.Color(0.24, 0.27, 0.32, 1.0))
assy.add(front, name="02_front_bezel", color=cq.Color(0.90, 0.91, 0.93, 1.0))
assy.add(disp_ret, name="03_display_retainer", color=cq.Color(0.45, 0.55, 0.65, 1.0))
assy.add(sfa40_ret, name="04_sfa40_retainer", color=cq.Color(0.85, 0.45, 0.20, 1.0))
assy.add(sen66_ret, name="06_sen66_retainer", color=cq.Color(0.85, 0.45, 0.20, 1.0))
for i, bx in enumerate(be.EE05_BTN_XS, 1):
    loc = cq.Location(cq.Vector(bx, be.EE05_Y0 + be.EE05_H + 0.3, be.EE05_BTN_Z)) * cq.Location(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), -90)
    assy.add(btn, name=f"05_button_plunger_{i}", loc=loc, color=cq.Color(0.85, 0.28, 0.22, 1.0))

assy.add(screen_placed, name="comp_4_26_ePaper_SCREEN", color=cq.Color(0.18, 0.20, 0.24, 1.0))
assy.add(sen66_placed, name="comp_Sensirion_SEN66", color=cq.Color(0.15, 0.16, 0.18, 1.0))
assy.add(brk_placed, name="comp_Adafruit_6331_SEN6X_Breakout", color=cq.Color(0.10, 0.12, 0.16, 1.0))
assy.add(ee05_placed, name="comp_Seeed_EE05_Board", color=cq.Color(0.10, 0.42, 0.24, 1.0))
assy.add(sfa_pcb, name="comp_SFA40_Breakout_PCB", color=cq.Color(0.14, 0.52, 0.25, 1.0))
assy.add(sfa_sensor_placed, name="comp_Sensirion_SFA40", color=cq.Color(0.88, 0.88, 0.86, 1.0))

# CNC Kitchen Brass Heat-Set Inserts
brass = cq.Color(0.83, 0.68, 0.28, 1.0)
for i, (x, y) in enumerate(be.MAIN_M3_PTS, 1):
    assy.add(ins_m3, name=f"insert_M3x5_7_front_{i}", loc=cq.Location(cq.Vector(x, y, be.z_split_at(y))), color=brass)

for i, (u, v) in enumerate(be.DISP_RET_UVS, 1):
    ins_f = (
        ins_m2
        .translate((u, v, -be.FRONT_WALL_T - 4.4))
        .rotate((0, 0, 0), (1, 0, 0), -be.TILT_DEG)
        .translate((0.0, be.FRONT_CY, be.FRONT_CZ))
    )
    assy.add(ins_f, name=f"insert_M2x3_front_{i}", color=brass)

ins_m2_top = ins_m2.rotate((0, 0, 0), (1, 0, 0), 180)
rear_m2_pts = (
    [(x, y, be.REAR_WALL_T + be.BRK_STANDOFF_H, f"6331_{i}") for i, (x, y) in enumerate(be.BRK_HOLES, 1)]
    + [(be.SFA_CLAMP_PT[0], be.SFA_CLAMP_PT[1], be.REAR_WALL_T + be.SFA_BOSS_H, "SFA40")]
    + [(x, y, be.REAR_WALL_T + be.SEN66_BOSS_H, f"SEN66_{i}") for i, (x, y) in enumerate(be.SEN66_BOSS_PTS, 1)]
    + [(x, y, be.REAR_WALL_T + be.EE05_STANDOFF_H, f"EE05_{i}") for i, (x, y) in enumerate(be.EE05_HOLES, 1)]
)
for x, y, z_top, label in rear_m2_pts:
    assy.add(ins_m2_top, name=f"insert_M2x3_rear_{label}", loc=cq.Location(cq.Vector(x, y, z_top)), color=brass)

print(f"Exporting full assembly STEP to {OUT_STEP} ...")
assy.export(OUT_STEP)
print(f"Done! Size: {os.path.getsize(OUT_STEP) / (1024*1024):.2f} MB")
