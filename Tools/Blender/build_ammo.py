"""Builds the 5.56 ammunition set (start from an empty file: bpy.ops.wm.read_homefile(use_empty=True) in a separate call):
  SM_Item_Ammo556   cardboard ammo box (loot item), origin = bottom centre
  SM_Casing_556     spent casing (ejection FX), origin = centre, long axis +X
  SM_Item_MagM4     loaded standard magazine lying on its side (loot item), origin = bottom centre
  SM_Item_MagM4Ext  loaded extended magazine, same
Items get one convex UCX_ box. Every part is validated (closed shell, outward normals, no zero-area faces)
before joining. Run inside Blender (e.g. via MCP). Needs low_poly_lib.py next to it.
"""
import os, sys, importlib, math
import bpy, bmesh
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import low_poly_lib as L
importlib.reload(L)
from low_poly_lib import get_mat, mbox, mrevolve, loft_rect, X, Z, place

if bpy.context.object and bpy.context.object.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
old = bpy.data.collections.get("Ammo")
if old:
    for o in list(old.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    bpy.data.collections.remove(old)
coll = bpy.data.collections.new("Ammo")
bpy.context.scene.collection.children.link(coll)
L.COLL = coll

# item slots follow the 9mm item (M_Item_*); magazines use the shared weapon slots (M_W_*)
CARD = get_mat("M_Item_Card", (0.30, 0.22, 0.12), 0.9)
LABEL = get_mat("M_Item_Label", (0.72, 0.68, 0.56), 0.9)
STRIPE = get_mat("M_Item_Stripe", (0.42, 0.13, 0.09), 0.8)
I_BRASS = get_mat("M_Item_Brass", (0.55, 0.38, 0.10), 0.4, 0.6)
STEEL = get_mat("M_W_Steel", (0.14, 0.15, 0.17), 0.45, 0.3)
EDGE = get_mat("M_W_SteelEdge", (0.30, 0.32, 0.36), 0.35, 0.4)
POLY = get_mat("M_W_Polymer", (0.09, 0.09, 0.10), 0.7)
W_BRASS = get_mat("M_W_Brass", (0.45, 0.32, 0.10), 0.4, 0.6)
COPPER = get_mat("M_W_Copper", (0.50, 0.25, 0.12), 0.4, 0.6)
BORE = get_mat("M_W_Bore", (0.004, 0.004, 0.005), 0.9)
B = 0.0006
O0 = (0.0, 0.0, 0.0)


def BX(n, x0, x1, y0, y1, z0, z1, mat, b=B):
    return mbox(n, O0, x0, x1, y0, y1, z0, z1, mat, b)


def check(o):
    bm = bmesh.new(); bm.from_mesh(o.data)
    open_e = sum(1 for e in bm.edges if len(e.link_faces) != 2)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    vol = sum(f.verts[0].co.dot(f.verts[1].co.cross(f.verts[2].co)) / 6.0 for f in bm.faces)
    zero = sum(1 for f in bm.faces if f.calc_area() < 1e-10)
    bm.free()
    return open_e, vol, zero


def join(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    j = bpy.context.view_layer.objects.active
    j.name = name; j.data.name = name      # no weld across parts: touching caps would merge into double faces
    return j


def bounds(o):
    vs = [v.co for v in o.data.vertices]
    return [min(v[a] for v in vs) for a in range(3)], [max(v[a] for v in vs) for a in range(3)]


def to_bottom_centre(o):
    lo, hi = bounds(o)
    from mathutils import Matrix
    o.data.transform(Matrix.Translation(((-(lo[0] + hi[0]) / 2), (-(lo[1] + hi[1]) / 2), -lo[2])))
    o.data.update()


def ucx_from_bounds(o, name):
    lo, hi = bounds(o)
    c = [0.0005] * 3                                           # 0.5 mm inside the visual bounds
    u = mbox(name, O0, *[v * 100 for pair in zip([lo[i] + c[i] for i in range(3)], [hi[i] - c[i] for i in range(3)]) for v in pair], None, 0.0)
    u.display_type = "WIRE"; u.hide_render = True
    return u


problems, summary, all_parts = [], [], []


def register(parts):
    for o in parts:
        oe, vol, zero = check(o)
        if oe or vol <= 0 or zero:
            problems.append((o.name, "open_edges", oe, "vol_mm3", round(vol * 1e9, 1), "zero_faces", zero))
    all_parts.extend(parts)


# ------------------------------------------------------------------ ammo box
def ammo_box():
    p = [BX("body", -7.5, 7.5, -3.75, 3.75, 0.0, 3.4, CARD),
         BX("lid", -7.7, 7.7, -3.95, 3.95, 3.0, 4.3, CARD),
         BX("stripe", -1.4, 1.4, -4.0, 4.0, 2.95, 4.35, STRIPE, 0.0004),
         BX("label", -5.0, 4.6, -3.80, -3.70, 0.5, 2.6, LABEL, 0.0003),
         BX("brass_window", -4.6, -2.4, -3.84, -3.78, 0.8, 2.3, I_BRASS, 0.0003)]
    for k, z in enumerate((1.9, 1.4, 0.9)):                     # text lines
        p.append(BX(f"text_{k}", 0.0, 4.2 - k * 0.6, -3.84, -3.78, z, z + 0.3, STRIPE, 0.0))
    return p


# ------------------------------------------------------------------ casing (long axis X, centred)
def casing():
    off = (-0.0225, 0.0, 0.0)                                  # centre the 45 mm case on the origin
    prof = [(0.0, 0.46), (0.12, 0.48), (0.22, 0.48), (0.28, 0.43), (0.36, 0.44), (2.6, 0.40), (3.3, 0.30), (4.5, 0.28)]
    return [mrevolve("case", off, prof, 0.0, W_BRASS, 8),
            mrevolve("mouth", off, [(4.42, 0.2), (4.52, 0.2)], 0.0, BORE, 8)]


# ------------------------------------------------------------------ magazines (built in M4 gun space, then laid flat)
def ms(py, hw, g=0):
    t = max((py - 298) / 218.0, 0.0)
    return (py, 822 - 50 * t ** 1.5 - g, 965 - 47 * t ** 1.5 + g, hw)


def ms2(py, hw, g=0):
    t = max((py - 298) / 340.0, 0.0)
    return (py, 822 - 96 * t ** 1.45 - g, 965 - 92 * t ** 1.45 + g, hw)


def mag_parts(extended):
    f, last, base = (ms2, 600, 626) if extended else (ms, 490, 508)
    st = [f(292, 1.15)]
    for rp in range(344, last, 24):
        st += [f(rp, 1.15), f(rp, 1.24, 2.5), f(rp + 9, 1.24, 2.5), f(rp + 9, 1.15)]
    st += [f(base, 1.15)]
    p = [loft_rect("magazine", st, STEEL),
         loft_rect("mag_base", [f(base, 1.15, 0), f(base, 1.28, 3), f(base + (16 if extended else 14), 1.28, 3)], POLY),
         loft_rect("mag_lip", [(289, 826, 962, 1.0), (300, 826, 962, 1.0)], EDGE)]
    top = (X(893), 0.0, Z(298))
    for k, (dy, dz) in enumerate(((0.55, 0.62), (-0.55, 0.22))):          # two rounds peeking out of the feed lips
        case = mrevolve(f"round_case_{k}", O0, [(-2.85, 0.46), (-2.73, 0.48), (-2.63, 0.48), (-2.58, 0.43),
                                                 (-2.5, 0.44), (-0.2, 0.40), (0.5, 0.30), (1.65, 0.28)], 0.0, W_BRASS, 8)
        bullet = mrevolve(f"round_bullet_{k}", O0, [(1.65, 0.28), (2.5, 0.27), (2.85, 0.06)], 0.0, COPPER, 8)
        for o in (case, bullet):
            place(o, (0, 0, 0), (0, -10, 0))                              # tip rises slightly
            place(o, (top[0] * 100, dy, top[2] * 100 + dz))
            p.append(o)
    return p


def lay_flat(o):
    place(o, (0, 0, 0), (90, -90, 0))                                      # long axis -> X, thin side -> Z
    to_bottom_centre(o)


# ------------------------------------------------------------------ assemble
items = []
parts = ammo_box(); register(parts)
box = join(parts, "SM_Item_Ammo556"); to_bottom_centre(box); items.append((box, True))

parts = casing(); register(parts)
case = join(parts, "SM_Casing_556"); items.append((case, False))

for name, ext in (("SM_Item_MagM4", False), ("SM_Item_MagM4Ext", True)):
    parts = mag_parts(ext); register(parts)
    m = join(parts, name); lay_flat(m); items.append((m, True))

for i, (o, collide) in enumerate(items):
    lo, hi = bounds(o)
    size = [round((hi[a] - lo[a]) * 100, 2) for a in range(3)]
    tris = sum(len(p.vertices) - 2 for p in o.data.polygons)
    oe, vol, zero = check(o)
    u = None
    if collide:
        u = ucx_from_bounds(o, f"UCX_{o.name}_01")
        ulo, uhi = bounds(u)
        if any(ulo[a] < lo[a] - 0.0015 or uhi[a] > hi[a] + 0.0015 for a in range(3)):
            problems.append((o.name, "UCX outside visual bounds"))
    summary.append((o.name, tris, size, [s.material.name for s in o.material_slots], bool(u), oe, zero,
                    [round(c * 100, 2) for c in lo], [round(c * 100, 2) for c in hi]))
    for obj in [o] + ([u] if u else []):
        obj.location.x = i * 0.2                                           # preview row

print("VALIDATION problems:", problems if problems else "none")
for s in summary:
    print(f"{s[0]:18s} tris={s[1]:4d} size_cm={s[2]} ucx={s[4]} open_edges={s[5]} zero_faces={s[6]}")
    print(f"{'':18s} slots={s[3]}  bounds_min={s[7]} max={s[8]}")
