"""Builds the M4 weapon set (SK_M4, SK_M4_ExtMag, magazines, suppressor, red dot, rig) in Blender.
Run inside Blender (e.g. via MCP: exec(open(path).read())). Needs low_poly_lib.py next to it."""
import os, sys, importlib, bpy, bmesh
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import low_poly_lib as m4lib
importlib.reload(m4lib)
from low_poly_lib import *

# ---- clean previous run ----
if bpy.context.object and bpy.context.object.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
for cname in ("M4", "M4_Extra"):
    old = bpy.data.collections.get(cname)
    if old:
        for o in list(old.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old)
for a in list(bpy.data.armatures):
    if a.users == 0:
        bpy.data.armatures.remove(a)
m4lib.COLL = coll = bpy.data.collections.new("M4")
bpy.context.scene.collection.children.link(coll)

# slot names mirror the existing shared weapon materials (MI_W_*)
POLY = get_mat("M_W_Polymer", (0.09, 0.09, 0.1), 0.7)
STEEL = get_mat("M_W_Steel", (0.14, 0.15, 0.17), 0.45, 0.3)
EDGE = get_mat("M_W_SteelEdge", (0.3, 0.32, 0.36), 0.35, 0.4)
GRIP = get_mat("M_W_Grip", (0.07, 0.07, 0.08), 0.85)
BORE = get_mat("M_W_Bore", (0.004, 0.004, 0.005), 0.9)
BRIGHT = get_mat("M_W_Bright", (0.85, 0.85, 0.82), 0.5)
B = 0.0008  # bevel (m): crisp chamfer, 1 segment

parts = []
def add(o): parts.append(o); return o

# ================= barrel group =================
add(revolve("barrel", [(60, 0.75), (432, 0.75), (800, 0.75)], 163, STEEL))
add(revolve("flash_hider", [(15, 1.0), (20, 1.15), (55, 1.15), (75, 1.05), (80, 0.75)], 163, STEEL))
for i, x0 in enumerate((30, 44, 58)):                      # birdcage slots (dark, see-through)
    add(box(f"fh_slot_{i}", x0, x0 + 7, 150, 176, 2.45, BORE))
add(revolve("muzzle_bore", [(13, 0.5), (22, 0.5)], 163, BORE))
add(revolve("muzzle_ring", [(88, 0.82), (98, 0.82)], 163, BRIGHT))
# front sight block, A2 hood, swivel
add(box("fsight_base", 322, 420, 140, 195, 2.2, STEEL, B))
for side, y in (("L", 0.9), ("R", -0.9)):
    add(prism(f"fsight_ear_{side}",
              [(332, 140), (342, 32), (368, 28), (392, 140), (374, 140), (360, 56), (348, 56), (352, 140)],
              0.5, STEEL, 0, y))
add(box("fsight_bridge", 342, 368, 28, 46, 2.3, STEEL, B))
add(box("fsight_post", 350, 372, 56, 140, 0.45, EDGE))
add(ring_prism("sling_swivel", 400, 218, 0.95, 1.2, 0.28, 0.45, EDGE, 8))
add(box("swivel_mount", 388, 414, 190, 204, 1.0, STEEL, B))
# handguard: ribs + retaining caps
prof = [(432, 3.1)]
for px in range(440, 780, 28):
    prof += [(px, 3.1), (px + 4, 3.4), (px + 16, 3.4), (px + 20, 3.1)]
prof += [(790, 3.1)]
add(revolve("handguard", prof, 157, POLY))
add(revolve("handguard_cap", [(426, 3.5), (436, 3.5)], 157, STEEL, 8, B))
add(revolve("delta_ring", [(785, 3.65), (802, 3.65)], 157, STEEL, 8, B))
add(revolve("delta_spring", [(768, 3.45), (785, 3.45)], 157, EDGE, 8))

# ================= upper receiver / carry handle =================
add(prism("upper_receiver", [(800, 120), (1200, 118), (1212, 126), (1212, 205), (800, 212)], 3.4, STEEL, B))
add(box("seam_line", 802, 1210, 205, 210, 3.45, BORE))                          # upper/lower split
add(box("dust_cover", 880, 1050, 150, 186, 3.6, STEEL, B))
add(box("ejection_port", 900, 1030, 156, 176, 3.65, BORE))
add(prism("case_deflector", [(1040, 150), (1066, 150), (1076, 186), (1040, 180)], 3.65, STEEL, B))
add(cyl_y("forward_assist", 1180, 192, 0.65, 1.2, EDGE, yoff_cm=1.9))
add(box("carry_top", 835, 1165, 40, 64, 2.2, STEEL, B))
for k in range(5):                                                                # grip ridges on handle top
    add(box(f"carry_ridge_{k}", 880 + k * 40, 892 + k * 40, 34, 40, 2.3, EDGE))
add(prism("carry_leg_front", [(806, 120), (830, 58), (856, 58), (842, 120)], 2.2, STEEL, B))
add(prism("carry_leg_rear", [(1090, 60), (1170, 60), (1190, 120), (1100, 120)], 2.2, STEEL, B))
add(box("rear_sight", 1060, 1195, 50, 120, 3.0, STEEL, B))
add(cyl_y("rear_drum", 1105, 70, 1.25, 3.4, EDGE))
add(cyl_y("rear_aperture", 1150, 88, 0.85, 3.1, BORE))

# ================= lower receiver =================
add(prism("lower_receiver",
          [(800, 208), (1215, 208), (1255, 215), (1250, 290), (1100, 300), (970, 300),
           (962, 335), (825, 338), (818, 300), (800, 296)], 3.4, STEEL, B))
add(prism("magwell_flare", [(814, 326), (974, 326), (982, 346), (806, 346)], 3.8, STEEL, B))
add(strip("trigger_guard", [(972, 296), (978, 322), (1000, 340), (1040, 344), (1074, 332), (1088, 296)],
          9, 0.8, STEEL))
add(strip("trigger", [(1030, 296), (1035, 312), (1028, 326)], 11, 0.9, EDGE))
add(cyl_y("mag_catch", 925, 255, 0.9, 3.7, EDGE))
add(cyl_y("selector_base", 1060, 240, 0.9, 3.7, EDGE))
add(prism("selector_lever", [(1040, 238), (1082, 231), (1090, 240), (1046, 248)], 3.8, EDGE, 0.0004))
add(prism("bolt_catch", [(988, 232), (1004, 232), (1010, 262), (994, 262)], 3.7, EDGE, 0.0004))
add(cyl_y("takedown_pin_F", 815, 208, 0.5, 3.7, EDGE))
add(cyl_y("takedown_pin_R", 1195, 215, 0.5, 3.7, EDGE))

# ================= pistol grip: finger grooves, knurled sides, bottom cap =================
def gs(py, hw, g=0.0):
    xf = 1086 + (py - 290) * 0.39
    xb = 1172 + (py - 268) * 0.40
    for a, b in ((332, 346), (372, 386), (412, 426)):      # three finger grooves in the front edge
        if a <= py <= b:
            xf += 6
    return (py, xf - g, xb + g, hw)

st = []
for i, py in enumerate(range(262, 478, 6)):
    st.append(gs(py, 1.46 + (0.08 if i % 2 else 0.0)))     # triangle-wave knurling on the sides
st += [gs(478, 1.5), gs(478, 1.64, 2.5), gs(492, 1.64, 2.5)]
add(loft_rect("pistol_grip", st, GRIP, 0.3))
add(box("grip_screw_plate", 1118, 1150, 289, 296, 1.9, STEEL))     # grip top plate under receiver

# ================= stock =================
add(prism("stock",
          [(1215, 124), (1588, 128), (1594, 172), (1562, 345), (1556, 390), (1510, 394), (1488, 335),
           (1400, 288), (1316, 252), (1262, 238), (1215, 215)], 3.2, POLY, 0.003))
for i, x0 in enumerate((1266, 1322, 1378, 1434, 1490)):
    add(box(f"stock_vent_{i}", x0, x0 + 36, 170, 188, 3.25, BORE))
add(box("stock_slot", 1496, 1560, 220, 230, 3.25, BORE))
add(prism("stock_lever", [(1318, 258), (1400, 294), (1396, 304), (1314, 268)], 1.6, EDGE, B))
add(prism("butt_pad", [(1584, 126), (1597, 130), (1601, 172), (1568, 347), (1558, 345), (1590, 172)], 3.4, GRIP, B))
for k in range(4):                                                              # butt pad ridges
    py = 160 + k * 46
    x = 1593 - (py - 130) * 0.1
    add(box(f"butt_ridge_{k}", x, x + 7, py, py + 8, 3.5, POLY))
add(box("sling_mount", 1514, 1552, 384, 398, 1.4, STEEL, B))
add(ring_prism("d_ring", 1533, 412, 1.3, 1.15, 0.32, 0.55, STEEL, 10))          # D-ring replaces hook

# ================= moving parts (named after the existing weapon skeletons) =================
add(prism("charging_handle", [(1198, 108), (1224, 108), (1230, 134), (1198, 134)], 2.4, STEEL, B))
add(box("bolt", 905, 950, 159, 173, 3.7, EDGE, 0.0004))      # bolt carrier, visible in the ejection port

# ================= magazine: curved loft with continuous ribs =================
def ms(py, hw, g=0):
    t = max((py - 298) / 218.0, 0.0)
    return (py, 822 - 50 * t ** 1.5 - g, 965 - 47 * t ** 1.5 + g, hw)

st = [ms(292, 1.15)]
for rp in range(344, 490, 24):
    st += [ms(rp, 1.15), ms(rp, 1.24, 2.5), ms(rp + 9, 1.24, 2.5), ms(rp + 9, 1.15)]
st += [ms(508, 1.15)]
add(loft_rect("magazine", st, STEEL))
add(loft_rect("mag_base", [ms(508, 1.15, 0), ms(508, 1.28, 3), ms(522, 1.28, 3)], POLY))
add(box("mag_lip", 826, 962, 289, 300, 1.0, EDGE))                                # feed lips (hidden in well)


# ================= modular parts =================
GLASS = get_mat("M_W_Glass", (0.45, 0.7, 0.9), 0.05)
try:
    GLASS.surface_render_method = "BLENDED"
    GLASS.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.12
except Exception:
    pass
DOT = get_mat("M_W_Dot", (1.0, 0.12, 0.08), 0.5)

def group_for(n):
    if n in ("magazine", "mag_base", "mag_lip", "ext_magazine", "ext_mag_base", "ext_mag_lip"):
        return "magazine"
    if n in ("trigger", "charging_handle", "bolt"):
        return n
    return "root"

body_parts = [o for o in parts if group_for(o.name) != "magazine"]
std_mag = [o for o in parts if group_for(o.name) == "magazine"]

# --- extended magazine (curved 40-round style), same top/attach point as the standard one ---
def ms2(py, hw, g=0):
    t = max((py - 298) / 340.0, 0.0)
    return (py, 822 - 96 * t ** 1.45 - g, 965 - 92 * t ** 1.45 + g, hw)
st = [ms2(292, 1.15)]
for rp in range(344, 600, 24):
    st += [ms2(rp, 1.15), ms2(rp, 1.24, 2.5), ms2(rp + 9, 1.24, 2.5), ms2(rp + 9, 1.15)]
st += [ms2(626, 1.15)]
ext_mag = [loft_rect("ext_magazine", st, STEEL),
           loft_rect("ext_mag_base", [ms2(626, 1.15, 0), ms2(626, 1.28, 3), ms2(642, 1.28, 3)], POLY),
           box("ext_mag_lip", 826, 962, 289, 300, 1.0, EDGE)]
parts += ext_mag   # validated together with the rest

# --- suppressor: clean cylinder, origin = barrel mount (px 78) ---
SUP_PARTS = [
    revolve("supp_body", [(78, 1.45), (52, 1.45), (47, 2.1), (40, 2.35), (-300, 2.35), (-308, 2.1), (-312, 1.6)],
            163, STEEL, 12),
    revolve("supp_band_A", [(-40, 2.43), (-54, 2.43)], 163, EDGE, 12),
    revolve("supp_band_B", [(-262, 2.43), (-276, 2.43)], 163, EDGE, 12),
    revolve("supp_bore", [(-312, 0.55), (-316, 0.55)], 163, BORE, 12),
]
parts += SUP_PARTS

# --- holographic sight: origin = base centre on top of the carry handle ---
MX, MZ = X(1000), Z(40)
org = (MX, 0.0, MZ)
ZC = 3.4   # tube axis height above the mount point (cm)
XS = (-4.6, -4.0, -3.2, 3.0, 4.0, 4.7)
R_OUT = (1.3, 1.55, 1.7, 1.7, 2.05, 2.05)
R_IN = (1.12, 1.37, 1.52, 1.52, 1.87, 1.87)           # hollow bore: you can look through it
SIGHT_PARTS = [
    mbox("sight_base", org, -3.4, 3.4, -1.3, 1.3, 0.0, 1.0, STEEL, B),
    mbox("sight_riser", org, -2.8, 2.8, -1.0, 1.0, 1.0, 2.2, STEEL, B),
    mrevolve_hollow("sight_tube", org, list(zip(XS, R_OUT)), list(zip(XS, R_IN)), ZC, STEEL, 12),
    mrevolve_hollow("sight_band_A", org, [(-1.7, 1.78), (-0.9, 1.78)], [(-1.7, 1.62), (-0.9, 1.62)], ZC, EDGE, 12),
    mrevolve_hollow("sight_band_B", org, [(0.9, 1.78), (1.7, 1.78)], [(0.9, 1.62), (1.7, 1.62)], ZC, EDGE, 12),
    mcyl_x("sight_lens_F", org, 4.4, 0.0, ZC, 1.88, 0.06, GLASS, 12),
    mcyl_x("sight_lens_R", org, -4.1, 0.0, ZC, 1.35, 0.06, GLASS, 12),
    mcyl_x("sight_dot", org, 4.3, 0.0, ZC, 0.2, 0.06, DOT, 8),
]
parts += SIGHT_PARTS

# ================= validation: closed shells + outward normals =================
def check(o):
    bm = bmesh.new(); bm.from_mesh(o.data)
    open_e = sum(1 for e in bm.edges if len(e.link_faces) != 2)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    vol = 0.0
    for f in bm.faces:
        a, b, c = [v.co for v in f.verts]
        vol += a.dot(b.cross(c)) / 6.0
    zero = sum(1 for f in bm.faces if f.calc_area() < 1e-9)
    bm.free()
    return open_e, vol, zero
bad = []
for o in parts:
    oe, vol, zero = check(o)
    if oe or vol <= 0 or zero:
        bad.append((o.name, oe, round(vol * 1e6, 3), zero))
print("VALIDATION problems:", bad if bad else "none", "| parts", len(parts))

# ================= vertex groups, clones, joins =================
for o in body_parts + std_mag + ext_mag:
    g = o.vertex_groups.new(name=group_for(o.name))
    g.add(list(range(len(o.data.vertices))), 1.0, "REPLACE")

def clone(objs, link_to, keep_groups=True):
    out = []
    for o in objs:
        d = o.copy(); d.data = o.data.copy()
        if not keep_groups: d.vertex_groups.clear()
        link_to.objects.link(d); out.append(d)
    return out

def join(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    j = bpy.context.view_layer.objects.active
    j.name = name; j.data.name = name
    return j

def set_origin(o, point):
    bpy.context.scene.cursor.location = point
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.context.scene.cursor.location = (0, 0, 0)

extra = bpy.data.collections.new("M4_Extra")
bpy.context.scene.collection.children.link(extra)

MAG_TOP = (X(893), 0.0, Z(298))
sm_std = join(sorted(clone(std_mag, extra, False), key=lambda o: o.name.split(".")[0] not in ("magazine", "ext_magazine")), "SM_M4_Magazine")
sm_ext = join(sorted(clone(ext_mag, extra, False), key=lambda o: o.name.split(".")[0] not in ("magazine", "ext_magazine")), "SM_M4_ExtendedMagazine")
for o in (sm_std, sm_ext):
    set_origin(o, MAG_TOP)

body_clone = clone(body_parts, coll)
sk = join(body_parts + std_mag, "SK_M4")
sk_ext = join(body_clone + ext_mag, "SK_M4_ExtMag")

sm_sup = join(SUP_PARTS, "SM_M4_Suppressor"); set_origin(sm_sup, (X(78), 0.0, Z(163)))
sm_sight = join(SIGHT_PARTS, "SM_M4_RedDot"); set_origin(sm_sight, org)

# ================= armature (all bones along +Y so every bone axis = world axis) =================
arm_data = bpy.data.armatures.new("M4_Armature")
arm = bpy.data.objects.new("M4_Armature", arm_data)
coll.objects.link(arm)
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True); bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="EDIT")
def bone(name, head, parent="root", deform=True):
    eb = arm_data.edit_bones.new(name)
    eb.head = head
    eb.tail = (head[0], head[1] + 0.03, head[2])
    eb.use_deform = deform
    if parent: eb.parent = arm_data.edit_bones[parent]
    return eb
bone("root", (0, 0, 0), None)
bone("bolt",            (X(928), 0, Z(166)))
bone("charging_handle", (X(1215), 0, Z(121)))
bone("eject",           (X(960), 0, Z(165)), deform=False)
bone("magazine",        MAG_TOP)
bone("muzzle",          (X(10), 0, Z(163)), deform=False)
bone("trigger",         (X(1032), 0, Z(296)))
bone("attach_muzzle",   (X(78), 0, Z(163)), deform=False)
bone("muzzle_suppressed", (X(-316), 0, Z(163)), deform=False)
bone("attach_sight",    org, deform=False)
bpy.ops.object.mode_set(mode="OBJECT")
arm_data.display_type = "OCTAHEDRAL"

for o in (sk, sk_ext):
    o.parent = arm
    m = o.modifiers.new("Armature", "ARMATURE"); m.object = arm
for o in (sm_sup, sm_sight):          # preview only: fixed to the root
    o.parent = arm

# visibility: standard gun + suppressor + sight shown; variants hidden
for o in (sk_ext, sm_std, sm_ext):
    o.hide_set(True)
for n in ("SM_Prop_Crate_A", "UCX_SM_Prop_Crate_A_01"):
    o = bpy.data.objects.get(n)
    if o: o.hide_set(True)

def tri(o): return sum(len(p.vertices) - 2 for p in o.data.polygons)
for o in (sk, sk_ext, sm_std, sm_ext, sm_sup, sm_sight):
    print(o.name, "tris", tri(o), "slots", [s.material.name for s in o.material_slots])
print("bones", [b.name for b in arm.data.bones])

# touching caps (magazine / base plate) must not be welded across parts: that creates non-manifold edges
open_edges = [(o.name, check(o)[0]) for o in (sk, sk_ext, sm_std, sm_ext, sm_sup, sm_sight) if check(o)[0]]
print("FINAL open edges:", open_edges if open_edges else "none")
