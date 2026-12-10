"""Builds the 9 melee weapons in a fresh Blender scene.

Conventions (all weapons): metres in Blender, long axis = +X (tip/head forward), cutting edge / spike = +Z,
flat sides = +/-Y, origin = grip centre. Each weapon is one mesh `SM_Weapon_<Name>` plus convex
`UCX_SM_Weapon_<Name>_NN` collision boxes. Every part is validated (closed shell, outward normals, no
zero-area faces) before the parts are joined.

Run inside Blender (e.g. via MCP): exec(open(path).read()). Needs low_poly_lib.py next to it.
"""
import os, sys, importlib, math
import bpy, bmesh
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import low_poly_lib as L
importlib.reload(L)
from low_poly_lib import get_mat, mbox, mrevolve, cprism, cstrip, cloft, ccyl, place

if bpy.context.object and bpy.context.object.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
old = bpy.data.collections.get("Melee")
if old:
    for o in list(old.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    bpy.data.collections.remove(old)
coll = bpy.data.collections.new("Melee")
bpy.context.scene.collection.children.link(coll)
L.COLL = coll

# slot names mirror the shared weapon material instances (MI_W_*); Wood and Cloth are new
STEEL = get_mat("M_W_Steel", (0.14, 0.15, 0.17), 0.45, 0.3)
EDGE = get_mat("M_W_SteelEdge", (0.30, 0.32, 0.36), 0.35, 0.4)
GRIP = get_mat("M_W_Grip", (0.07, 0.07, 0.08), 0.85)
BRASS = get_mat("M_W_Brass", (0.45, 0.32, 0.10), 0.4, 0.6)
BORE = get_mat("M_W_Bore", (0.004, 0.004, 0.005), 0.9)
WOOD = get_mat("M_W_Wood", (0.20, 0.12, 0.06), 0.8)
CLOTH = get_mat("M_W_Cloth", (0.24, 0.21, 0.15), 0.9)
B = 0.0006   # bevel (m) on chunky parts; thin blades get less
O0 = (0.0, 0.0, 0.0)


def BX(n, x0, x1, y0, y1, z0, z1, mat, b=B):
    return mbox(n, O0, x0, x1, y0, y1, z0, z1, mat, b)


def REV(n, prof, mat, sides=8, zc=0.0):
    return mrevolve(n, O0, prof, zc, mat, sides)


def ribs(x0, x1, step, lo, hi):
    """Alternating stations for a wrapped grip; ends on the low value. (x1-x0)/step must be even."""
    n = int(round((x1 - x0) / step))
    assert n % 2 == 0, "rib count must be even"
    return [(x0 + k * step, hi if k % 2 else lo) for k in range(n + 1)]


def rib_loft(n, x0, x1, step, hy_lo, hy_hi, hz_lo, hz_hi, mat):
    st = [(x, (hy_hi if (k % 2) else hy_lo), (hz_hi if (k % 2) else hz_lo))
          for k, (x, _) in enumerate(ribs(x0, x1, step, 0, 1))]
    return cloft(n, st, mat)


# ============================================================ weapons
def fire_axe():
    p = [cloft("handle", [(-32, 1.9, 1.7), (-29, 1.9, 1.7), (-26.5, 1.45, 1.15), (50, 1.45, 1.15), (53, 1.6, 1.3)], WOOD),
         BX("eye", 53, 65, -1.8, 1.8, -3.8, 3.8, STEEL),
         cprism("blade", [(55, 3.0), (50.5, 14), (52, 16), (55, 16.8), (60, 17.2), (65, 16.8), (68, 16), (69.5, 14), (65, 3.0)],
                0.9, STEEL, 0.0003),
         cprism("blade_edge", [(50.9, 14.3), (52, 16), (55, 16.8), (60, 17.2), (65, 16.8), (68, 16), (69.1, 14.3), (67.6, 13.0),
                (52.4, 13.0)], 1.0, EDGE),
         cprism("pick", [(56.5, -3.0), (63.5, -3.0), (61.5, -13), (58.5, -13)], 0.9, STEEL, 0.0003),
         cprism("pick_tip", [(58.7, -11.5), (61.3, -11.5), (60, -14.2)], 1.0, EDGE)]
    return p, [(-32, 53, -1.9, 1.9, -1.7, 1.7), (50.5, 69.5, -1.8, 1.8, -14.2, 17.2)]


def crowbar():
    end, ang = (42.5, 4.2), 32.0                           # gentle bend: the claw leaves the shaft at ~32 degrees
    p = [cloft("shaft", [(-31, 1.05, 1.05), (24, 1.05, 1.05)], STEEL),
         rib_loft("wrap", -14, 14, 2, 1.22, 1.34, 1.22, 1.34, CLOTH),
         cstrip("claw", [(22, 0), (30, 0), (35, 0.6), (39, 2.0), end], 2.1, 2.1, STEEL)]
    tip = cprism("claw_tip", [(-0.3, -1.05), (-0.3, 1.05), (5.8, 0.85), (7.8, 0.35), (7.8, -0.35), (5.8, -0.85)],
                 1.9, STEEL, 0.0003)
    slot = BX("claw_slot", 2.8, 8.0, -1.0, 1.0, -0.28, 0.28, BORE, 0.0)
    for o in (tip, slot):
        place(o, (end[0], 0, end[1]), (0, -ang, 0))
    p += [tip, slot,
          cprism("chisel", [(-30, -1.05), (-30, 1.05), (-36.5, 1.7), (-38.6, 0.3), (-38.6, -1.0), (-36.2, -1.7)],
                 3.0, STEEL, 0.0003),
          cprism("chisel_edge", [(-37.6, 1.3), (-38.7, 0.3), (-38.7, -1.0), (-37.4, -1.5)], 3.1, EDGE)]
    return p, [(-38.7, 28, -1.7, 1.7, -1.8, 2.2), (26, 49.0, -1.1, 1.1, -0.5, 8.3)]


def baseball_bat(nailed):
    prof = [(-30, 1.7), (-29.4, 2.1), (-27.8, 2.1), (-26.4, 1.45), (-5, 1.45), (10, 1.8), (28, 3.0),
            (44, 3.6), (52, 3.65), (55, 3.0), (56, 1.6)]

    def r_at(x):
        for (xa, ra), (xb, rb) in zip(prof, prof[1:]):
            if xa <= x <= xb:
                return ra + (rb - ra) * (x - xa) / (xb - xa)
        return prof[-1][1]
    p = [REV("bat", prof, WOOD, 12)]
    tape = [(x, 1.56 if k % 2 == 0 else 1.66) for k, x in enumerate([-25 + 1.5 * i for i in range(13)])]
    p.append(REV("tape", tape, GRIP, 12))
    if nailed:
        for k in range(8):                                   # nails driven in at different angles and heights
            x = 29 + 2.6 * k
            nail = REV(f"nail_{k}", [(-0.15, 0.65), (0.0, 0.65), (0.0, 0.36), (4.0, 0.36), (4.6, 0.06)], EDGE, 6)
            place(nail, (r_at(x) - 0.2, 0, 0))
            place(nail, (x, 0, 0), (k * 47 + 10, -90, 0))
            p.append(nail)
    return p, [(-30, 10, -2.2, 2.2, -2.2, 2.2), (8, 56, -3.5, 3.5, -3.5, 3.5)]


def machete():
    p = [cprism("handle", [(-7.5, -1.2), (-6.5, -1.9), (5, -1.7), (7.2, -1.5), (7.2, 1.8), (5, 2.1), (-6.5, 2.2),
                           (-7.5, 1.6)], 2.2, GRIP, B)]
    for k, x in enumerate((-4.5, -1.5, 1.5, 4.5)):
        p.append(BX(f"wrap_{k}", x - 0.7, x + 0.7, -1.3, 1.3, -1.8, 2.3, CLOTH, 0.0003))
    p += [BX("guard", 7.2, 8.6, -1.3, 1.3, -2.8, 3.4, STEEL),
          cprism("blade", [(8, -2.8), (46, -2.8), (50, -1.8), (52.8, 0.2), (52.6, 2.8), (49.5, 5.2), (40, 5.9), (30, 5.6),
                          (8, 3.0)], 0.5, STEEL, 0.0002),
          cprism("blade_edge", [(8, 3.0), (30, 5.6), (40, 5.9), (49.5, 5.2), (52.6, 2.8), (51.3, 2.6), (48.6, 4.3),
                                (40, 4.9), (30, 4.6), (8, 2.2)], 0.54, EDGE)]
    return p, [(-7.5, 8.6, -1.4, 1.4, -2.8, 3.4), (8, 52.9, -0.4, 0.4, -2.9, 5.9)]


def sledgehammer():
    # head loft runs along local X and is rotated 90 deg about Z so its long axis becomes Y
    parts = [cloft("head", [(-10, 4.0, 3.6), (-7.5, 5.5, 4.6), (7.5, 5.5, 4.6), (10, 4.0, 3.6)], STEEL),
             cloft("face_L", [(9.9, 3.9, 3.5), (10.8, 3.9, 3.5)], EDGE),
             cloft("face_R", [(-10.8, 3.9, 3.5), (-9.9, 3.9, 3.5)], EDGE),
             cloft("collar", [(-3.2, 5.9, 5.0), (3.2, 5.9, 5.0)], STEEL)]
    for o in parts:
        place(o, (46.5, 0, 0), (0, 0, 90))
    p = [cloft("handle", [(-35, 2.0, 1.7), (-32, 2.0, 1.7), (-29, 1.65, 1.4), (41, 1.65, 1.4), (44, 1.8, 1.5)], WOOD),
         rib_loft("grip", -28, -8, 2, 1.72, 1.82, 1.48, 1.58, GRIP)] + parts
    return p, [(-35, 44, -2.0, 2.0, -1.8, 1.8), (41, 52, -10.8, 10.8, -5.0, 5.0)]


def combat_knife():
    p = [rib_loft("handle", -5, 5, 1.25, 1.22, 1.32, 1.42, 1.52, GRIP),
         BX("pommel", -6.8, -5.8, -1.4, 1.4, -1.6, 1.6, STEEL),
         BX("guard", 5.2, 6.8, -1.15, 1.15, -2.5, 2.2, STEEL),
         cprism("blade", [(6.5, -1.4), (17, -1.4), (21.5, -0.2), (23.5, 1.0), (20.5, 2.3), (6.5, 2.4)], 0.4, STEEL, 0.0002),
         cprism("blade_edge", [(6.5, 2.4), (20.5, 2.3), (23.5, 1.0), (22.6, 0.7), (19.8, 1.7), (6.5, 1.5)], 0.43, EDGE),
         BX("fuller", 9, 17.5, -0.26, 0.26, -0.3, 0.2, BORE, 0.0)]
    return p, [(-6.8, 6.8, -1.4, 1.4, -2.5, 2.2), (6.5, 23.6, -0.3, 0.3, -1.4, 2.5)]


def pipe_wrench():
    """Stillson style: flat handle, hooked fixed jaw on top, sliding jaw below, big knurled nut under the jaw."""
    p = [cprism("handle", [(-27, -1.5), (15, -2.3), (15, 2.3), (-27, 1.5)], 2.4, STEEL, 0.0005),
         rib_loft("grip", -25, -5, 2, 1.5, 1.62, 2.0, 2.12, GRIP),
         cprism("hook_jaw", [(15, -2.3), (23, -2.3), (23, 7.2), (34.0, 7.2), (35.6, 5.9), (37.0, 7.4), (36.0, 11.6),
                             (31, 13.4), (22, 13.6), (15, 10.5)], 2.8, STEEL, 0.0004),
         cprism("slide_jaw", [(23.2, -2.0), (32.5, -2.0), (34.8, 0.2), (34.8, 3.6), (23.2, 3.6)], 2.2, STEEL, 0.0004),
         ccyl("shank", "z", (27.5, 0, -1.0), 1.0, 2.6, STEEL, 8),
         ccyl("adjust_nut", "z", (27.5, 0, -3.6), 3.5, 3.4, EDGE, 18)]
    for k in range(5):                                    # teeth: lower ones point up, upper ones point down
        x = 25.4 + 1.6 * k
        p.append(cprism(f"tooth_lo_{k}", [(x, 3.4), (x + 1.1, 3.4), (x + 0.55, 4.3)], 1.8, EDGE))
    for k in range(5):
        x = 25.0 + 1.9 * k
        p.append(cprism(f"tooth_hi_{k}", [(x + 0.1, 7.4), (x + 1.4, 7.4), (x + 0.75, 6.4)], 2.0, EDGE))
    return p, [(-27, 15, -1.6, 1.6, -2.3, 2.3), (15, 37.0, -1.4, 1.4, -2.3, 13.6)]


def spear():
    H = lambda x: x - 8.0                                   # head block shifted so the spear is ~1.8 m long
    p = [REV("shaft", [(-52, 1.25), (96, 1.25)], WOOD, 8),
         REV("wrap", [(-12 + 2 * k, 1.36 if k % 2 == 0 else 1.44) for k in range(15)], CLOTH, 8),
         REV("ferrule", [(-53, 0.9), (-52.2, 1.4), (-46, 1.4)], BRASS, 8),
         REV("binding", [(82 + 1.5 * k, 1.36 if k % 2 == 0 else 1.44) for k in range(7)], CLOTH, 8),
         REV("socket", [(H(98), 1.5), (H(108), 1.5), (H(111), 1.0)], STEEL, 8),
         cprism("leaf", [(H(108), -1.0), (H(111), -3.4), (H(119), -4.7), (H(127), -3.0), (H(136), 0), (H(127), 3.0),
                         (H(119), 4.7), (H(111), 3.4), (H(108), 1.0)], 0.45, STEEL, 0.0002),
         cprism("midrib", [(H(108.5), -0.55), (H(135.2), -0.14), (H(135.2), 0.14), (H(108.5), 0.55)], 0.9, STEEL),
         cstrip("edge_up", [(H(111), 3.4), (H(119), 4.7), (H(127), 3.0), (H(136), 0)], 0.6, 0.5, EDGE),
         cstrip("edge_dn", [(H(111), -3.4), (H(119), -4.7), (H(127), -3.0), (H(136), 0)], 0.6, 0.5, EDGE)]
    return p, [(-53, 103, -1.5, 1.5, -1.5, 1.5), (H(108), H(136), -0.6, 0.6, -4.8, 4.8)]


WEAPONS = [("FireAxe", fire_axe), ("Crowbar", crowbar), ("BaseballBat", lambda: baseball_bat(False)),
           ("NailedBat", lambda: baseball_bat(True)), ("Machete", machete), ("Sledgehammer", sledgehammer),
           ("CombatKnife", combat_knife), ("PipeWrench", pipe_wrench), ("Spear", spear)]


# ============================================================ validation + assembly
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
    j.name = name; j.data.name = name
    return j


problems, summary = [], []
for i, (wname, fn) in enumerate(WEAPONS):
    parts, ucx_boxes = fn()
    for o in parts:
        oe, vol, zero = check(o)
        if oe or vol <= 0 or zero:
            problems.append((wname, o.name, "open_edges", oe, "vol_mm3", round(vol * 1e9, 1), "zero_faces", zero))
    mesh = join(parts, f"SM_Weapon_{wname}")
    bm = bmesh.new(); bm.from_mesh(mesh.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bm.to_mesh(mesh.data); bm.free()
    ucx = []
    for k, bx in enumerate(ucx_boxes):
        u = mbox(f"UCX_SM_Weapon_{wname}_{k + 1:02d}", O0, *bx, None, 0.0)
        u.display_type = "WIRE"; u.hide_render = True
        ucx.append(u)
    # collision must stay inside the visual bounds (tolerance 1 mm) and be a closed convex box
    mv = [v.co for v in mesh.data.vertices]
    lo = [min(v[a] for v in mv) for a in range(3)]; hi = [max(v[a] for v in mv) for a in range(3)]
    for u in ucx:
        uv = [v.co for v in u.data.vertices]
        ulo = [min(v[a] for v in uv) for a in range(3)]; uhi = [max(v[a] for v in uv) for a in range(3)]
        if any(ulo[a] < lo[a] - 0.002 or uhi[a] > hi[a] + 0.002 for a in range(3)):
            problems.append((wname, u.name, "UCX outside visual bounds", [round(c * 100, 1) for c in ulo + uhi]))
        if len(uv) != 8 or len(u.data.polygons) != 6:
            problems.append((wname, u.name, "UCX is not a box"))
    oe, vol, zero = check(mesh)
    tris = sum(len(p.vertices) - 2 for p in mesh.data.polygons)
    size = [round((hi[a] - lo[a]) * 100, 1) for a in range(3)]
    summary.append((wname, len(parts), tris, size, [s.material.name for s in mesh.material_slots], len(ucx), oe, zero))
    for o in [mesh] + ucx:                                   # lay the set out in a row for preview
        o.location.y = i * 0.5

print("VALIDATION problems:", problems if problems else "none")
for s in summary:
    print(f"{s[0]:13s} parts={s[1]:2d} tris={s[2]:5d} size_cm(x,y,z)={s[3]} ucx={s[5]} open_edges={s[6]} zero_faces={s[7]}")
    print("              slots:", s[4])
