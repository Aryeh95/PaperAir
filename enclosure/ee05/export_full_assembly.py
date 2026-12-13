"""
Exports EE05_SEN66_SFA40_Full_Assembly.step containing all 5 enclosure parts PLUS
every reference CAD model positioned in exact assembled coordinates:
  - SCREEN.step (4.26" ePaper panel)
  - XIAO ePaper Display Board EE05.step
  - PS_CD_SEN6x_D1.STEP (Sensirion SEN66)
  - 6331 SEN6X Breakout.step (Adafruit SEN6x Breakout)
  - SFA40 Breakout (modeled from user photos/grid: 17.2 x 15.0 mm PCB + metal cap + membrane)
  - CNC Kitchen M3_Standard.step (4x) and M2_Short.step (14x) heat-set inserts
"""

import os
import sys
import cadquery as cq

sys.path.insert(0, r"C:\Users\Aryeh\Documents\ee05 sen66\enclosure_design")
import build_enclosure as be

REF_DIR = r"C:\Users\Aryeh\Documents\ee05 sen66"
SCREEN_STEP = r"C:\Users\Aryeh\.gemini\antigravity\brain\6caf242e-0c43-4d19-8816-cb8131f676dc\.user_uploaded\media_1797175775255_30e2f50e.step"
OUT_STEP = os.path.join(be.OUT_DIR, "EE05_SEN66_SFA40_Full_Assembly.step")

print("Building enclosure parts...")
rear = be.build_rear_housing()
front = be.build_front_bezel()
disp_ret = be.build_display_retainer()
sfa40_ret = be.build_sfa40_retainer()
btn = be.build_button_plunger()

print("Importing reference CAD models...")
screen = cq.importers.importStep(SCREEN_STEP)
sen66 = cq.importers.importStep(os.path.join(REF_DIR, "PS_CD_SEN6x_D1.STEP"))
brk6331 = cq.importers.importStep(os.path.join(REF_DIR, "6331 SEN6X Breakout.step"))
ee05 = cq.importers.importStep(os.path.join(REF_DIR, "XIAO ePaper Display Board EE05.step"))
ins_m3 = cq.importers.importStep(os.path.join(REF_DIR, "M3_Standard.step"))
ins_m2 = cq.importers.importStep(os.path.join(REF_DIR, "M2_Short.step"))

# --- Compute exact placement transforms ---
# 1. SCREEN.step -> centered at (PANEL_CX, PANEL_CY), front glass flush at Z = TOTAL_D - FRONT_WALL_T
sb = screen.val().BoundingBox()
screen_placed = screen.translate((
    be.PANEL_CX - (sb.xmin + sb.xmax) / 2.0,
    be.PANEL_CY - (sb.ymin + sb.ymax) / 2.0,
    (be.TOTAL_D - be.FRONT_WALL_T) - sb.zmax,
))

# 2. PS_CD_SEN6x_D1.STEP -> rotate -90 deg around X so port/fan face (+Y) faces -Z (out the rear ports!)
sen66_rot = sen66.rotate((0, 0, 0), (1, 0, 0), -90)
s6b = sen66_rot.val().BoundingBox()
sen66_placed = sen66_rot.translate((
    be.SEN66_X0 - s6b.xmin,
    be.SEN66_Y0 - s6b.ymin,
    be.SEN66_RET_PLATE_T - s6b.zmin,
))

# 3. 6331 SEN6X Breakout.step -> origin (0,0,0) -> (BRK_X0, BRK_Y0, REAR_WALL_T + BRK_STANDOFF_H)
bb6 = brk6331.val().BoundingBox()
brk_placed = brk6331.translate((
    be.BRK_X0 - bb6.xmin,
    be.BRK_Y0 - bb6.ymin,
    (be.REAR_WALL_T + be.BRK_STANDOFF_H) - bb6.zmin,
))

# 4. XIAO ePaper Display Board EE05.step -> PCB solid origin -> (EE05_X0, EE05_Y0, REAR_WALL_T + EE05_STANDOFF_H)
ee05_solids = sorted(ee05.solids().vals(), key=lambda s: s.Volume(), reverse=True)
eb_pcb = ee05_solids[0].BoundingBox()
ee05_placed = ee05.translate((
    be.EE05_X0 - eb_pcb.xmin,
    be.EE05_Y0 - eb_pcb.ymin,
    (be.REAR_WALL_T + be.EE05_STANDOFF_H) - eb_pcb.zmin,
))

# 5. SFA40 Breakout (modeled from user photos/grid: 17.2 x 15.0 x 1.6 PCB + 10x13x2.4 metal cap facing -Z)
sfa_pcb = (
    cq.Workplane("XY")
    .workplane(offset=be.REAR_WALL_T + 2.4)
    .center(be.SFA_X0 + be.SFA_W / 2.0, be.SFA_Y0 + be.SFA_H / 2.0)
    .rect(be.SFA_W, be.SFA_H)
    .extrude(1.6)
)
sfa_cap = (
    cq.Workplane("XY")
    .workplane(offset=be.REAR_WALL_T)
    .center(be.SFA_X0 + 5.8, be.SFA_Y0 + 7.5)
    .rect(10.0, 12.6)
    .extrude(2.4)
    .edges("|Z")
    .fillet(1.2)
)

# Quick alignment check on SEN66 and 6331
print("Verifying real component placement:")
print(f"  SCREEN placed Z: [{screen_placed.val().BoundingBox().zmin:.2f}, {screen_placed.val().BoundingBox().zmax:.2f}]")
print(f"  SEN66  placed X:[{sen66_placed.val().BoundingBox().xmin:.2f},{sen66_placed.val().BoundingBox().xmax:.2f}] Y:[{sen66_placed.val().BoundingBox().ymin:.2f},{sen66_placed.val().BoundingBox().ymax:.2f}] Z:[{sen66_placed.val().BoundingBox().zmin:.2f},{sen66_placed.val().BoundingBox().zmax:.2f}]")
print(f"  6331   placed X:[{brk_placed.val().BoundingBox().xmin:.2f},{brk_placed.val().BoundingBox().xmax:.2f}] Y:[{brk_placed.val().BoundingBox().ymin:.2f},{brk_placed.val().BoundingBox().ymax:.2f}] Z:[{brk_placed.val().BoundingBox().zmin:.2f},{brk_placed.val().BoundingBox().zmax:.2f}]")
print(f"  EE05   placed X:[{ee05_placed.val().BoundingBox().xmin:.2f},{ee05_placed.val().BoundingBox().xmax:.2f}] Y:[{ee05_placed.val().BoundingBox().ymin:.2f},{ee05_placed.val().BoundingBox().ymax:.2f}] Z:[{ee05_placed.val().BoundingBox().zmin:.2f},{ee05_placed.val().BoundingBox().zmax:.2f}]")

# --- Build full STEP Assembly ---
assy = cq.Assembly(name="EE05_SEN66_SFA40_Full_Assembly")

# Enclosure parts
assy.add(rear, name="01_rear_housing", color=cq.Color(0.24, 0.27, 0.32, 1.0))
assy.add(front, name="02_front_bezel", color=cq.Color(0.90, 0.91, 0.93, 1.0))
assy.add(
    disp_ret,
    name="03_display_retainer",
    loc=cq.Location(cq.Vector(0, 0, be.TOTAL_D - be.FRONT_WALL_T - 4.4 - 1.8)),
    color=cq.Color(0.45, 0.55, 0.65, 1.0),
)
assy.add(
    sfa40_ret,
    name="04_sfa40_retainer",
    loc=cq.Location(cq.Vector(be.SFA_CLAMP_PT[0], be.SFA_CLAMP_PT[1], be.REAR_WALL_T + 4.0)),
    color=cq.Color(0.85, 0.45, 0.20, 1.0),
)
for i, bx in enumerate(be.EE05_BTN_XS, 1):
    loc = cq.Location(cq.Vector(bx, be.EE05_Y0 + be.EE05_H + 0.3, be.EE05_BTN_Z)) * cq.Location(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), -90)
    assy.add(btn, name=f"05_button_plunger_{i}", loc=loc, color=cq.Color(0.85, 0.28, 0.22, 1.0))

# Electronic components
assy.add(screen_placed, name="comp_4_26_ePaper_SCREEN", color=cq.Color(0.18, 0.20, 0.24, 1.0))
assy.add(sen66_placed, name="comp_Sensirion_SEN66", color=cq.Color(0.15, 0.16, 0.18, 1.0))
assy.add(brk_placed, name="comp_Adafruit_6331_SEN6X_Breakout", color=cq.Color(0.10, 0.12, 0.16, 1.0))
assy.add(ee05_placed, name="comp_Seeed_EE05_Board", color=cq.Color(0.10, 0.42, 0.24, 1.0))
assy.add(sfa_pcb, name="comp_SFA40_Breakout_PCB", color=cq.Color(0.14, 0.52, 0.25, 1.0))
assy.add(sfa_cap, name="comp_SFA40_Sensor_Cap", color=cq.Color(0.76, 0.78, 0.80, 1.0))

# CNC Kitchen Brass Heat-Set Inserts
brass = cq.Color(0.83, 0.68, 0.28, 1.0)
# 4x M3x5.7 in Front Bezel (opening toward -Z -> insert Z=[0..5.7] goes from boss_z0 upward in +Z)
for i, (x, y) in enumerate(be.MAIN_M3_PTS, 1):
    assy.add(ins_m3, name=f"insert_M3x5_7_front_{i}", loc=cq.Location(cq.Vector(x, y, be.REAR_D - be.LIP_H)), color=brass)

# 5x M2x3 in Front Bezel (opening toward -Z)
for i, (x, y) in enumerate(be.DISP_RET_PTS, 1):
    assy.add(ins_m2, name=f"insert_M2x3_front_{i}", loc=cq.Location(cq.Vector(x, y, be.TOTAL_D - be.FRONT_WALL_T - 4.4)), color=brass)

# 9x M2x3 in Rear Housing (opening toward +Z -> flip 180 around X so top of insert sits flush at boss top)
ins_m2_top = ins_m2.rotate((0, 0, 0), (1, 0, 0), 180)
rear_m2_pts = (
    [(x, y, be.REAR_WALL_T + be.BRK_STANDOFF_H, f"6331_{i}") for i, (x, y) in enumerate(be.BRK_HOLES, 1)]
    + [(be.SFA_CLAMP_PT[0], be.SFA_CLAMP_PT[1], be.REAR_WALL_T + 4.0, "SFA40")]
    + [(x, y, be.REAR_WALL_T + be.EE05_STANDOFF_H, f"EE05_{i}") for i, (x, y) in enumerate(be.EE05_HOLES, 1)]
)
for x, y, z_top, label in rear_m2_pts:
    assy.add(ins_m2_top, name=f"insert_M2x3_rear_{label}", loc=cq.Location(cq.Vector(x, y, z_top)), color=brass)

print(f"Exporting full assembly STEP to {OUT_STEP} ...")
assy.export(OUT_STEP)
print(f"Done! Size: {os.path.getsize(OUT_STEP) / (1024*1024):.2f} MB")
