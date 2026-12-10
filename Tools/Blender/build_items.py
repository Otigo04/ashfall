"""Builds the loot items (food, drink, medical, materials, tools, ammo box) as SM_Item_<Name>.

Real-world size in cm, Z up, label / front facing -Y, origin of the body = bottom centre of the assembled item.
Things that open are SEPARATE OBJECTS: the body is hollow (you can look inside) and the lid or cap is its own mesh
SM_Item_<Name>_Lid / _Cap with its origin at the hinge or attach point, so it can be rotated and removed in game.
Each lid carries two keyed actions (AN_<Name>_Lid_Open / _Close, 30 fps) and a JSON copy of its motion in
obj["motion"]. Every mesh gets a convex UCX_ box.

Every part is validated (closed shell, outward normals, no zero-area faces) before joining, every joined mesh is checked again.
Start from an empty file (bpy.ops.wm.read_homefile(use_empty=True) in a separate call), then run inside Blender.
Needs low_poly_lib.py next to it.
"""
import os, sys, importlib, math, json
import bpy, bmesh
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import low_poly_lib as L
importlib.reload(L)
from low_poly_lib import (get_mat, mbox, mrevolve, mrevolve_hollow, cprism, cstrip, cloft, ccyl, zrev, place,
                          hollow_box)
from mathutils import Matrix

if bpy.context.object and bpy.context.object.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
for name in ("Items",):
    old = bpy.data.collections.get(name)
    if old:
        for o in list(old.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old)
for a in list(bpy.data.actions):
    if a.name.startswith("AN_"):
        bpy.data.actions.remove(a)
coll = bpy.data.collections.new("Items")
bpy.context.scene.collection.children.link(coll)
L.COLL = coll
FPS = 30

# existing item slots (names taken from SM_Item_Ammo9mm / SM_Item_Bandage) ...
CARD = get_mat("M_Item_Card", (0.30, 0.22, 0.12), 0.9)
LABEL = get_mat("M_Item_Label", (0.72, 0.68, 0.56), 0.9)
STRIPE = get_mat("M_Item_Stripe", (0.42, 0.13, 0.09), 0.8)
BRASS = get_mat("M_Item_Brass", (0.55, 0.38, 0.10), 0.4, 0.6)
CLOTH = get_mat("M_Item_Cloth", (0.30, 0.26, 0.19), 0.9)
RED = get_mat("M_Item_Red", (0.45, 0.07, 0.06), 0.7)
# ... and the new ones this set needs
TIN = get_mat("M_Item_Tin", (0.40, 0.42, 0.45), 0.45, 0.6)
PLASTIC = get_mat("M_Item_Plastic", (0.62, 0.64, 0.62), 0.55)
CLEAR = get_mat("M_Item_PlasticClear", (0.55, 0.72, 0.80), 0.2)
AMBER = get_mat("M_Item_Amber", (0.45, 0.22, 0.05), 0.3)
WOOD = get_mat("M_Item_Wood", (0.30, 0.19, 0.10), 0.85)
WOOD_DARK = get_mat("M_Item_WoodDark", (0.17, 0.10, 0.05), 0.9)
ROPE = get_mat("M_Item_Rope", (0.36, 0.30, 0.18), 0.95)
RUBBER = get_mat("M_Item_Rubber", (0.05, 0.05, 0.055), 0.9)
GLASS = get_mat("M_Item_Glass", (0.55, 0.72, 0.85), 0.05)
TAPE = get_mat("M_Item_Tape", (0.55, 0.57, 0.58), 0.35, 0.5)
B = 0.0007
O0 = (0.0, 0.0, 0.0)


def BX(n, x0, x1, y0, y1, z0, z1, mat, b=B):
    return mbox(n, O0, x0, x1, y0, y1, z0, z1, mat, b)


def ring(name, r_in, r_out, z0, z1, mat, sides=12, xy=(0.0, 0.0)):
    """Hollow ring (label bands, washers) around Z."""
    return zrev(name, [(r_in, z0), (r_out, z0), (r_out, z1), (r_in, z1)], mat, sides, True, xy)


def piece(name, parts, pivot, kind, keys, mode="XYZ"):
    """A separate object that moves: parts in assembled coordinates (cm), pivot = hinge / attach point (cm),
    keys = [(seconds, (dx, dy, dz) cm, (rx, ry, rz) deg), ...] describing the OPEN motion starting at rest."""
    return dict(name=name, parts=parts, pivot=pivot, kind=kind, keys=keys, mode=mode)


def lift_aside(width, height):
    """Lid lifts off, travels sideways and is put down next to the body."""
    return [(0.00, (0, 0, 0), (0, 0, 0)),
            (0.15, (0, 0, 0.4), (0, -1.5, 0)),
            (0.55, (0, 0, 9.0), (0, -6, 0)),
            (0.95, (width * 0.55, 0, 10.0), (0, 4, 0)),
            (1.40, (width * 1.15, 0, 4.0), (0, 0, 0)),
            (1.70, (width * 1.15, 0, -height), (0, 0, 0))]


def unscrew_z():
    return [(0.00, (0, 0, 0), (0, 0, 0)),
            (0.60, (0, 0, 1.0), (0, 0, -720)),
            (0.85, (0, 0, 3.0), (0, 0, -735)),
            (1.30, (4.0, 0, 9.0), (0, 18, -735)),
            (1.55, (5.0, 0, 8.0), (0, 20, -735))]


def unscrew_x():
    return [(0.00, (0, 0, 0), (0, 0, 0)),
            (0.60, (-1.0, 0, 0), (-720, 0, 0)),
            (0.85, (-3.0, 0, 0), (-735, 0, 0)),
            (1.30, (-9.0, 0, 3.0), (-735, 0, 15)),
            (1.55, (-10.0, 0, 3.0), (-735, 0, 18))]


def peel(sign):
    """Ring-pull lid peeled back around its hinge edge (rotation about Y, sign -1 or +1)."""
    return [(0.00, (0, 0, 0), (0, 0, 0)),
            (0.18, (0, 0, 0.2), (0, sign * 10, 0)),
            (0.50, (0, 0, 0), (0, sign * 70, 0)),
            (0.90, (0, 0, 0), (0, sign * 155, 0)),
            (1.10, (0, 0, 0), (0, sign * 148, 0))]


def flip():
    """Hinged lid flicked open about the X axis."""
    return [(0.00, (0, 0, 0), (0, 0, 0)),
            (0.10, (0, 0, 0), (-6, 0, 0)),
            (0.32, (0, 0, 0), (-125, 0, 0)),
            (0.50, (0, 0, 0), (-113, 0, 0))]


# ============================================================ FOOD
def canned_beans():
    body = [zrev("body", [(0, 0), (3.4, 0), (3.7, 0.3), (3.7, 10.2), (3.6, 10.5), (3.45, 10.5), (3.45, 0.4), (0, 0.4)],
                 TIN, 12, True),
            zrev("sauce", [(0, 0.35), (3.43, 0.35), (3.43, 9.2), (0, 9.2)], STRIPE, 12),
            ring("label", 3.6, 3.74, 1.4, 9.1, LABEL),
            ring("band_lo", 3.65, 3.77, 1.4, 1.9, STRIPE),
            ring("band_hi", 3.65, 3.77, 8.6, 9.1, STRIPE)]
    lid = [zrev("lid", [(0, 10.5), (3.62, 10.5), (3.62, 10.68), (0, 10.68)], TIN, 12),
           BX("tab", -1.5, 1.7, -0.4, 0.4, 10.68, 10.82, TIN, 0.0002),
           ring("pull_ring", 0.55, 0.95, 10.68, 10.82, TIN, 10, (1.7, 0))]
    return body, [piece("Lid", lid, (-3.62, 0, 10.5), "peel", peel(-1))]


def canned_fish():
    body = [hollow_box("tray", -5.25, 5.25, -3.5, 3.5, 0.0, 2.4, 0.3, 0.3, TIN, "top")]
    for k, y in enumerate((-1.7, 1.7)):                         # two sardines lying in the tray
        fish = cprism(f"fish_{k}", [(-4.2, 0), (-3.2, 0.8), (2.8, 0.8), (4.0, 0.25), (4.0, -0.25), (2.8, -0.8), (-3.2, -0.8)],
                      1.1, TAPE, 0.0003)
        place(fish, (0, y, 0.85), (90, 0, 0))
        body.append(fish)
    lid = [hollow_box("lid", -5.25, 5.25, -3.5, 3.5, 2.4, 2.6, 0.12, 0.12, TIN, "bottom"),
           BX("print", -4.8, 4.8, -3.05, 3.05, 2.6, 2.68, LABEL, 0.0002),
           BX("stripe", -1.2, 1.2, -3.05, 3.05, 2.68, 2.74, STRIPE, 0.0002),
           BX("text_a", 1.8, 4.2, -1.2, 1.2, 2.68, 2.74, STRIPE, 0.0),
           BX("tab", -4.5, -2.4, -0.5, 0.5, 2.68, 2.78, TIN, 0.0002),
           ring("pull_ring", 0.55, 1.0, 2.68, 2.82, TIN, 10, (-3.2, 0))]
    return body, [piece("Lid", lid, (5.25, 0, 2.4), "peel", peel(+1))]


def energy_bar():
    return [BX("wrapper", -6.5, 6.5, -2.3, 2.3, 0.0, 1.2, STRIPE, 0.0006),
            BX("label", -3.0, 3.0, -2.34, 2.34, 0.15, 1.05, LABEL, 0.0003),
            BX("fin_L", -7.4, -6.4, -2.3, 2.3, 0.4, 0.8, STRIPE, 0.0002),
            BX("fin_R", 6.4, 7.4, -2.3, 2.3, 0.4, 0.8, STRIPE, 0.0002),
            BX("text", -2.2, 2.2, -2.38, 2.38, 0.55, 0.75, STRIPE, 0.0)], []


# ============================================================ DRINK
def water_bottle():
    body = [zrev("body", [(0, 0), (2.7, 0), (3.2, 0.6), (3.2, 12.5), (2.6, 15.0), (1.45, 16.5), (1.45, 18.2),
                          (1.25, 18.2), (1.25, 15.2), (0, 15.2)], CLEAR, 12, True),
            ring("label", 3.1, 3.24, 5.5, 10.5, LABEL),
            ring("label_stripe", 3.1, 3.27, 5.5, 6.3, STRIPE),
            ring("neck_ring", 1.4, 1.75, 17.3, 17.6, PLASTIC)]
    cap = [zrev("cap", [(0, 19.8), (1.72, 19.8), (1.8, 19.4), (1.72, 19.0), (1.8, 18.6), (1.72, 18.1), (1.52, 18.1),
                        (1.52, 19.5), (0, 19.5)], PLASTIC, 12, True)]
    return body, [piece("Cap", cap, (0, 0, 18.1), "unscrew", unscrew_z(), "ZYX")]


def canteen():
    cloth = cloft("body", [(0, 3.0, 2.2), (1, 5.0, 3.2), (15.5, 5.0, 3.2), (16.5, 3.6, 2.6)], CLOTH)
    place(cloth, (0, 0, 0), (0, -90, 0))                      # loft axis X -> up
    place(cloth, (0, 0, 0), (0, 0, 90))                       # wide face towards -Y
    body = [cloth, ring("neck", 1.45, 1.7, 16.4, 18.0, TIN)]
    for k, (x0, x1, z0, z1) in enumerate([(-3.6, 3.6, 2.0, 2.15), (-3.6, 3.6, 13.9, 14.05),
                                          (-3.6, -3.45, 2.0, 14.05), (3.45, 3.6, 2.0, 14.05)]):   # stitched border
        body.append(BX(f"stitch_{k}", x0, x1, -3.27, -3.17, z0, z1, ROPE, 0.0))
    cap = [zrev("cap", [(0, 19.4), (2.0, 19.4), (2.1, 19.05), (2.0, 18.7), (2.1, 18.35), (2.0, 18.0), (1.8, 18.0),
                        (1.8, 19.2), (0, 19.2)], RUBBER, 12, True)]
    return body, [piece("Cap", cap, (0, 0, 18.0), "unscrew", unscrew_z(), "ZYX")]


# ============================================================ MEDICAL
def first_aid_kit():
    body = [hollow_box("tray", -11.0, 11.0, -7.5, 7.5, 0.0, 6.5, 0.6, 0.5, RED, "top"),
            BX("cross_v", -1.0, 1.0, -7.62, -7.4, 1.2, 5.4, LABEL, 0.0003),
            BX("cross_h", -2.1, 2.1, -7.62, -7.4, 2.6, 4.0, LABEL, 0.0003),
            BX("catch", -1.2, 1.2, -7.8, -7.45, 4.4, 5.5, TIN, 0.0004),
            BX("divider", 1.7, 2.3, -6.8, 6.8, 0.45, 5.4, RED, 0.0003)]
    for k, x in enumerate((-6.5, -3.0)):                      # two bandage rolls
        body.append(ccyl(f"roll_{k}", "y", (x, 0, 2.1), 1.6, 5.5, CLOTH, 10))
    body += [BX("gauze", 3.6, 9.8, -5.5, 5.5, 0.45, 2.0, LABEL, 0.0004),
             BX("pack", 4.4, 6.8, -2.0, 2.0, 2.0, 3.2, STRIPE, 0.0004)]
    lid = [hollow_box("lid", -11.2, 11.2, -7.7, 7.7, 6.5, 8.0, 0.55, 0.5, RED, "bottom"),
           BX("latch", -1.5, 1.5, -7.9, -7.6, 5.7, 7.3, TIN, 0.0004),
           BX("handle_L", -3.5, -2.9, -0.3, 0.3, 8.0, 9.4, RUBBER, 0.0003),
           BX("handle_R", 2.9, 3.5, -0.3, 0.3, 8.0, 9.4, RUBBER, 0.0003),
           BX("handle_bar", -3.5, 3.5, -0.3, 0.3, 9.0, 9.6, RUBBER, 0.0003)]
    return body, [piece("Lid", lid, (0, 0, 6.5), "lift_aside", lift_aside(22.4, 6.5))]


def pill_bottle(body_mat, cap_mat):
    body = [zrev("body", [(0, 0), (1.8, 0), (2.1, 0.4), (2.1, 7.2), (1.6, 8.2), (1.6, 8.8), (1.35, 8.8), (1.35, 6.2), (0, 6.2)],
                 body_mat, 12, True),
            ring("label", 2.0, 2.14, 1.0, 6.4, LABEL),
            ring("label_stripe", 2.0, 2.17, 1.0, 1.7, STRIPE)]
    cap = [zrev("cap", [(0, 10.1), (2.0, 10.1), (2.08, 9.7), (2.0, 9.3), (2.08, 8.9), (2.0, 8.6), (1.8, 8.6), (1.8, 9.9),
                        (0, 9.9)], cap_mat, 12, True)]
    return body, [piece("Cap", cap, (0, 0, 8.6), "unscrew", unscrew_z(), "ZYX")]


def painkillers():
    return pill_bottle(PLASTIC, RED)


def antibiotics():
    return pill_bottle(AMBER, PLASTIC)


# ============================================================ MATERIALS
def rope_coil():
    prof = [(4.0, 0.0), (7.7, 0.0)]                           # bottom, then the outer wall with four wraps
    for k in range(4):
        prof += [(8.0, 0.475 + 0.95 * k), (7.7, 0.95 * (k + 1))]
    for k in range(5):                                        # top: five concentric wraps
        prof += [(7.3 - 0.8 * k, 3.45), (6.9 - 0.8 * k, 3.8)]
    prof += [(3.3, 3.45)]
    prof = [(max(r, 4.0), z) for r, z in prof]
    return [zrev("coil", prof, ROPE, 12, True),
            ring("binding", 7.6, 8.25, 0.6, 3.2, CLOTH),
            cstrip("loose_end", [(7.6, 1.4), (10.0, 1.4), (12.5, 0.45)], 0.9, 0.9, ROPE)], []


def scrap_metal():
    p = []
    plates = [((0, 0, 0), (0, 0, 5)), ((1.0, -1.0, 0.55), (4, 0, -20)), ((-1.0, 1.2, 1.15), (0, 6, 35)),
              ((2.5, 0.5, 1.7), (-5, 3, 62)), ((-3.0, -2.0, 2.4), (0, -22, 80))]
    for k, (loc, rot) in enumerate(plates):
        o = BX(f"plate_{k}", -6.5, 6.5, -4.0, 4.0, 0.0, 0.5, TIN if k != 3 else BRASS, 0.0004)
        place(o, loc, rot)
        p.append(o)
    pipe = ccyl("pipe", "x", (0, 0, 0), 1.3, 12.0, BRASS, 8)
    place(pipe, (2.0, 2.0, 3.0), (0, 0, 20))
    p.append(pipe)
    return p, []


def nail_bundle():
    p = []
    offs = [(0, 0)] + [(0.32 * math.cos(math.radians(60 * k)), 0.32 * math.sin(math.radians(60 * k))) for k in range(6)]
    for k, (dy, dz) in enumerate(offs):
        x0 = (k % 3) * 0.15                                   # staggered heads: no coplanar faces
        nail = mrevolve(f"nail_{k}", O0, [(x0, 0.35), (x0 + 0.2, 0.35), (x0 + 0.2, 0.14), (7.5, 0.14), (8.0, 0.03)], 0.0, TIN, 6)
        place(nail, (0, dy, dz))
        p.append(nail)
    p.append(mrevolve_hollow("twine_A", O0, [(2.6, 0.58), (3.2, 0.58)], [(2.6, 0.4), (3.2, 0.4)], 0.0, ROPE, 12))
    p.append(mrevolve_hollow("twine_B", O0, [(5.0, 0.58), (5.6, 0.58)], [(5.0, 0.4), (5.6, 0.4)], 0.0, ROPE, 12))
    return p, []


def wood_plank():
    p = [cprism("board", [(-30, 0), (30, 0), (30, 2.0), (-27, 2.0)], 9.0, WOOD, 0.0012)]
    for k, y in enumerate((-2.6, 0.4, 2.8)):
        p.append(BX(f"grain_{k}", -22 + k * 6, 14 + k * 4, y - 0.15, y + 0.15, 1.97, 2.03, WOOD_DARK, 0.0))
    for k, x in enumerate((-24.0, 22.0)):                      # bent nail stubs
        p.append(ccyl(f"nail_{k}", "z", (x, 0.5 - k, 2.7), 0.2, 1.4, TIN, 6))
        p.append(ccyl(f"nail_head_{k}", "z", (x, 0.5 - k, 3.4), 0.45, 0.15, TIN, 8))
    return p, []


def duct_tape():
    return [zrev("roll", [(2.6, 0), (5.0, 0), (5.0, 4.8), (2.6, 4.8)], TAPE, 16, True),
            zrev("core", [(2.35, 0.2), (2.62, 0.2), (2.62, 4.6), (2.35, 4.6)], CARD, 16, True)], []


# ============================================================ TOOLS
def flashlight():
    grip_x = [-7.0 + k for k in range(0, 13)]
    out = [(x, 1.85 if k % 2 == 0 else 1.95) for k, x in enumerate(grip_x)] + [(6.0, 1.85)]
    inn = [(x, 1.4) for x, _ in out]
    body = [mrevolve_hollow("tube", O0, out, inn, 0.0, RUBBER, 12),
            mrevolve("battery", O0, [(-6.0, 1.2), (3.0, 1.2), (3.3, 0.5)], 0.0, TIN, 10),
            mrevolve("head", O0, [(5.5, 1.9), (7.0, 2.9), (8.6, 3.05)], 0.0, TIN, 12),
            mrevolve_hollow("bezel", O0, [(8.6, 3.12), (9.4, 3.12)], [(8.6, 2.6), (9.4, 2.6)], 0.0, TIN, 12),
            ccyl("lens", "x", (8.9, 0, 0), 2.62, 0.15, GLASS, 12),
            BX("switch", -2.5, -0.5, -0.5, 0.5, 1.9, 2.35, TIN, 0.0003)]
    cap = [mrevolve("cap", O0, [(-8.0, 1.5), (-7.7, 1.9), (-7.0, 1.9)], 0.0, RUBBER, 12),
           mrevolve("plug", O0, [(-7.0, 1.3), (-6.4, 1.3)], 0.0, RUBBER, 12)]
    return body, [piece("Cap", cap, (-7.0, 0, 0), "unscrew", unscrew_x(), "XYZ")]


def lighter():
    body = [BX("body", -1.9, 1.9, -0.65, 0.65, 0.0, 3.6, BRASS, 0.0004),
            BX("chimney", -0.9, 0.9, -0.4, 0.4, 3.6, 4.6, TIN, 0.0003),
            ccyl("wick", "z", (0, 0, 4.85), 0.12, 0.5, CLOTH, 6),
            ccyl("wheel", "y", (0.55, 0.0, 3.25), 0.5, 1.7, TIN, 10)]
    lid = [hollow_box("lid", -1.92, 1.92, -0.67, 0.67, 3.65, 5.4, 0.12, 0.12, BRASS, "bottom"),
           ccyl("hinge_pin", "x", (0, 0.62, 3.7), 0.17, 3.2, TIN, 8)] + [
           BX(f"vent_{k}", -1.2 + 0.8 * k, -1.2 + 0.8 * k + 0.35, -0.72, -0.64, 3.95, 5.15, RUBBER, 0.0) for k in range(3)]
    return body, [piece("Lid", lid, (0, 0.62, 3.7), "flip", flip(), "XYZ")]


def battery():
    return [zrev("body", [(1.65, 0), (1.7, 0.2), (1.7, 5.6), (1.35, 5.9)], TIN, 12),
            zrev("wrap", [(1.74, 0.6), (1.74, 5.0)], STRIPE, 12),
            zrev("band", [(1.77, 2.3), (1.77, 3.1)], LABEL, 12),
            zrev("terminal", [(0.6, 5.9), (0.6, 6.3)], BRASS, 10)], []


# ============================================================ AMMO BOX (lid lifts off)
def ammo_box():
    body = [hollow_box("tray", -7.5, 7.5, -3.75, 3.75, 0.0, 3.4, 0.3, 2.0, CARD, "top"),
            BX("label", -5.0, 4.6, -3.80, -3.70, 0.5, 2.6, LABEL, 0.0003),
            BX("brass_window", -4.6, -2.4, -3.84, -3.78, 0.8, 2.3, BRASS, 0.0003)]
    for k, z in enumerate((1.9, 1.4, 0.9)):                    # text lines
        body.append(BX(f"text_{k}", 0.0, 4.2 - k * 0.6, -3.84, -3.78, z, z + 0.3, STRIPE, 0.0))
    for k in range(14):                                        # a row of 5.56 rounds lying across the tray
        r = mrevolve(f"round_{k}", O0, [(-2.85, 0.46), (-2.55, 0.46), (-0.2, 0.38), (1.65, 0.28), (2.85, 0.05)], 0.0, BRASS, 6)
        place(r, (-6.37 + 0.98 * k, 0, 2.46), (0, 0, 90))
        body.append(r)
    lid = [hollow_box("lid", -7.7, 7.7, -3.95, 3.95, 3.0, 4.3, 0.15, 0.3, CARD, "bottom"),
           BX("stripe", -1.4, 1.4, -4.0, 4.0, 3.05, 4.35, STRIPE, 0.0004)]
    return body, [piece("Lid", lid, (0, 0, 3.0), "lift_aside", lift_aside(15.4, 3.0))]


ITEMS = [  # (category, name, builder)
    ("Food", "CannedBeans", canned_beans), ("Food", "CannedFish", canned_fish), ("Food", "EnergyBar", energy_bar),
    ("Drink", "WaterBottle", water_bottle), ("Drink", "Canteen", canteen),
    ("Medical", "FirstAidKit", first_aid_kit), ("Medical", "Painkillers", painkillers), ("Medical", "Antibiotics", antibiotics),
    ("Materials", "RopeCoil", rope_coil), ("Materials", "ScrapMetal", scrap_metal), ("Materials", "NailBundle", nail_bundle),
    ("Materials", "WoodPlank", wood_plank), ("Materials", "DuctTape", duct_tape),
    ("Tools", "Flashlight", flashlight), ("Tools", "Lighter", lighter), ("Tools", "Battery", battery),
    ("Ammo", "Ammo556", ammo_box),
]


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
    j.name = name; j.data.name = name       # no weld across parts: touching shells would create non-manifold edges
    return j


def bounds(o):
    vs = [v.co for v in o.data.vertices]
    return [min(v[a] for v in vs) for a in range(3)], [max(v[a] for v in vs) for a in range(3)]


def make_ucx(name, lo, hi, location):
    c = 0.0005
    u = mbox(name, O0, *[v * 100 for pair in zip([lo[k] + c for k in range(3)], [hi[k] - c for k in range(3)]) for v in pair], None, 0.0)
    u.display_type = "WIRE"; u.hide_render = True
    u.location = location
    return u


def key_action(obj, name, frames_keys, rest, mode):
    """frames_keys = [(frame, (dx,dy,dz) cm, (rx,ry,rz) deg)]; location = rest + delta."""
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    obj.animation_data_create()
    obj.animation_data.action = act
    obj.rotation_mode = mode
    for f, d, r in frames_keys:
        obj.location = [rest[i] + d[i] * 0.01 for i in range(3)]
        obj.rotation_euler = [math.radians(a) for a in r]
        obj.keyframe_insert("location", frame=f)
        obj.keyframe_insert("rotation_euler", frame=f)
    act.frame_range = (min(k[0] for k in frames_keys), max(k[0] for k in frames_keys))
    return act


problems, summary, rows = [], [], {}
for i, (cat, name, fn) in enumerate(ITEMS):
    body_parts, pieces = fn()
    for o in body_parts + [p for pc in pieces for p in pc["parts"]]:
        oe, vol, zero = check(o)
        if oe or vol <= 0 or zero:
            problems.append((name, o.name, "open_edges", oe, "vol_mm3", round(vol * 1e9, 1), "zero_faces", zero))
    names = [p.name for p in body_parts]
    if len(set(names)) != len(names):
        problems.append((name, "duplicate part names"))
    body = join(body_parts, f"SM_Item_{name}")
    piece_objs = [(pc, join(pc["parts"], f"SM_Item_{name}_{pc['name']}")) for pc in pieces]

    # one common offset: assembled item centred on x/y, resting on z = 0
    allv = [v.co for o in [body] + [po for _, po in piece_objs] for v in o.data.vertices]
    lo = [min(v[a] for v in allv) for a in range(3)]; hi = [max(v[a] for v in allv) for a in range(3)]
    T = Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]))
    for o in [body] + [po for _, po in piece_objs]:
        o.data.transform(T); o.data.update()

    ucx = [make_ucx(f"UCX_{body.name}_01", *bounds(body), (0, 0, 0))]
    anim_rows = []
    for pc, po in piece_objs:
        pivot = T @ Matrix.Translation([c * 0.01 for c in pc["pivot"]])
        pivot = pivot.to_translation()
        po.data.transform(Matrix.Translation(-pivot)); po.data.update()      # origin = hinge / attach point
        po.location = pivot
        po["rest_location"] = list(pivot)
        ucx.append(make_ucx(f"UCX_{po.name}_01", *bounds(po), pivot))
        end = max(k[0] for k in pc["keys"])
        open_keys = [(round(t * FPS), d, r) for t, d, r in pc["keys"]]
        close_keys = sorted([(round((end - t) * FPS), d, r) for t, d, r in pc["keys"]], key=lambda k: k[0])
        key_action(po, f"AN_{name}_{pc['name']}_Open", open_keys, list(pivot), pc["mode"])
        key_action(po, f"AN_{name}_{pc['name']}_Close", close_keys, list(pivot), pc["mode"])
        po.animation_data.action = None
        po.location = pivot; po.rotation_euler = (0, 0, 0)
        po["motion"] = json.dumps(dict(kind=pc["kind"], mode=pc["mode"], keys=pc["keys"], seconds=end))
        anim_rows.append((po.name, pc["kind"], [round(c * 100, 1) for c in pivot], end))

    for o in [body] + [po for _, po in piece_objs]:
        oe, vol, zero = check(o)
        if oe or zero or vol <= 0:
            problems.append((o.name, "joined mesh", "open_edges", oe, "zero_faces", zero, "vol", vol))
    if abs(min(v.co.z for v in body.data.vertices)) > 1e-6 and not piece_objs:
        problems.append((name, "not sitting on z=0"))

    # layout parent: lets items stand in rows for preview without touching the keyed locations
    empty = bpy.data.objects.new(f"LAYOUT_{name}", None); coll.objects.link(empty)
    for o in [body] + [po for _, po in piece_objs] + ucx:
        o.parent = empty
    empty.location = ((i % 9) * 0.5, (i // 9) * 0.5, 0.0)
    rows[name] = empty.name

    tris = sum(len(p.vertices) - 2 for o in [body] + [po for _, po in piece_objs] for p in o.data.polygons)
    size = [round((hi[k] - lo[k]) * 100, 1) for k in range(3)]
    summary.append((cat, name, len(body_parts), tris, size,
                    sorted({s.material.name for o in [body] + [po for _, po in piece_objs] for s in o.material_slots}), anim_rows))

print("VALIDATION problems:", problems if problems else "none")
for cat, name, n, tris, size, slots, anim in summary:
    print(f"{cat:10s} {name:12s} parts={n:2d} tris={tris:4d} size_cm={size}")
    for an in anim:
        print(f"{'':24s} piece {an[0]} kind={an[1]} pivot_cm={an[2]} seconds={an[3]}")
print("slots used:", sorted({m for s in summary for m in s[5]}))
