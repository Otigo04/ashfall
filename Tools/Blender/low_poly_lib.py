"""Helpers to build the M4 from side-view pixel coordinates of the reference image.

Image: 1600x552 px, muzzle on the left. Model: +X = muzzle direction (UE forward),
+Z up, Y = width. Metres. Origin = top of pistol grip (right-hand attach point).
"""
import bpy, bmesh, math
from mathutils import Vector

S = 0.84 / 1535.0          # metres per image pixel (muzzle px 15 .. stock end px 1550)
PX_STOCK_END = 1550.0
ORIGIN_PX = (1130.0, 300.0)  # px of grip top -> world (0,0)

COLL = None


def X(px):
    return (PX_STOCK_END - px) * S - (PX_STOCK_END - ORIGIN_PX[0]) * S


def Z(py):
    return (ORIGIN_PX[1] - py) * S


def get_mat(name, rgb, rough=0.6, metal=0.0):
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Base Color"].default_value = (*rgb, 1)
        b.inputs["Roughness"].default_value = rough
        b.inputs["Metallic"].default_value = metal
        m.diffuse_color = (*rgb, 1)
    return m


def finish(name, bm, mat, bevel=0.0, smooth=False):
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=1, affect="EDGES")
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    COLL.objects.link(ob)
    if mat:
        me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = smooth
    return ob


def prism(name, pts_px, width_cm, mat, bevel=0.0, yoff_cm=0.0):
    """Extrude a side-profile polygon (image px) along Y, centred (+yoff)."""
    w = width_cm * 0.01
    bm = bmesh.new()
    vs = [bm.verts.new((X(px), -w / 2 + yoff_cm * 0.01, Z(py))) for px, py in pts_px]
    f = bm.faces.new(vs)
    r = bmesh.ops.extrude_face_region(bm, geom=[f])
    nv = [e for e in r["geom"] if isinstance(e, bmesh.types.BMVert)]
    bmesh.ops.translate(bm, vec=(0, w, 0), verts=nv)
    bmesh.ops.triangulate(bm, faces=[x for x in bm.faces if len(x.verts) > 4])
    return finish(name, bm, mat, bevel)


def box(name, px0, px1, py0, py1, width_cm, mat, bevel=0.0, yoff_cm=0.0):
    return prism(name, [(px0, py0), (px1, py0), (px1, py1), (px0, py1)], width_cm, mat, bevel, yoff_cm)


def revolve(name, prof, cy_px, mat, sides=8, bevel=0.0):
    """Ring-lofted body along X. prof = [(px, radius_cm), ...]; axis at image row cy_px."""
    bm = bmesh.new()
    rings = []
    for px, rc in prof:
        r = rc * 0.01
        ring = []
        for i in range(sides):
            a = 2 * math.pi * i / sides + math.pi / sides
            ring.append(bm.verts.new((X(px), math.cos(a) * r, Z(cy_px) + math.sin(a) * r)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    return finish(name, bm, mat, bevel)


def cyl_y(name, px, py, r_cm, len_cm, mat, sides=8, yoff_cm=0.0):
    """Cylinder with its axis along Y (pins, knobs)."""
    bm = bmesh.new()
    r = r_cm * 0.01
    h = len_cm * 0.01
    cx, cz = X(px), Z(py)
    y0 = yoff_cm * 0.01 - h / 2
    a_ring, b_ring = [], []
    for i in range(sides):
        a = 2 * math.pi * i / sides
        a_ring.append(bm.verts.new((cx + math.cos(a) * r, y0, cz + math.sin(a) * r)))
        b_ring.append(bm.verts.new((cx + math.cos(a) * r, y0 + h, cz + math.sin(a) * r)))
    for i in range(sides):
        j = (i + 1) % sides
        bm.faces.new((a_ring[i], a_ring[j], b_ring[j], b_ring[i]))
    bm.faces.new(a_ring[::-1])
    bm.faces.new(b_ring)
    return finish(name, bm, mat)


def strip(name, center_px, th_px, width_cm, mat, bevel=0.0):
    """Thick polyline (side profile, image px) extruded along Y: guards, triggers, loops."""
    n = len(center_px)
    left, right = [], []
    for i, (px, py) in enumerate(center_px):
        a = center_px[max(i - 1, 0)]
        b = center_px[min(i + 1, n - 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(tx, ty) or 1.0
        nx, ny = -ty / ln, tx / ln
        left.append((px + nx * th_px / 2, py + ny * th_px / 2))
        right.append((px - nx * th_px / 2, py - ny * th_px / 2))
    return prism(name, left + right[::-1], width_cm, mat, bevel)


def loft_rect(name, stations, mat, chamfer_cm=0.25):
    """Loft chamfered-rectangle rings top to bottom.
    stations = [(py, x_front_px, x_back_px, half_width_cm), ...]; equal py twice makes a clean step (ribs)."""
    bm = bmesh.new()
    c = chamfer_cm * 0.01
    rings = []
    for py, xf, xb, hw in stations:
        x1, x0 = X(xf), X(xb)      # x1 = muzzle side, x0 = stock side
        w = hw * 0.01
        z = Z(py)
        pts = [(x0 + c, -w), (x1 - c, -w), (x1, -w + c), (x1, w - c),
               (x1 - c, w), (x0 + c, w), (x0, w - c), (x0, -w + c)]
        rings.append([bm.verts.new((x, y, z)) for x, y in pts])
    for a, b in zip(rings, rings[1:]):
        for i in range(8):
            j = (i + 1) % 8
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1][::-1])
    return finish(name, bm, mat)


def ring_prism(name, px, py, rx_cm, rz_cm, th_cm, width_cm, mat, sides=10):
    """Closed elliptical ring in the XZ plane, extruded along Y (D-rings, swivels)."""
    bm = bmesh.new()
    cx, cz = X(px), Z(py)
    rx, rz, th, w = rx_cm * 0.01, rz_cm * 0.01, th_cm * 0.01, width_cm * 0.01 / 2
    of, ob, inf, inb = [], [], [], []
    for k in range(sides):
        a = 2 * math.pi * k / sides
        c, s = math.cos(a), math.sin(a)
        of.append(bm.verts.new((cx + c * rx, -w, cz + s * rz)))
        ob.append(bm.verts.new((cx + c * rx, w, cz + s * rz)))
        inf.append(bm.verts.new((cx + c * (rx - th), -w, cz + s * (rz - th))))
        inb.append(bm.verts.new((cx + c * (rx - th), w, cz + s * (rz - th))))
    for i in range(sides):
        j = (i + 1) % sides
        bm.faces.new((of[i], of[j], ob[j], ob[i]))
        bm.faces.new((inf[j], inf[i], inb[i], inb[j]))
        bm.faces.new((of[i], of[j], inf[j], inf[i]))
        bm.faces.new((ob[j], ob[i], inb[i], inb[j]))
    return finish(name, bm, mat)


def mbox(name, org, x0, x1, y0, y1, z0, z1, mat, bevel=0.0):
    """Box in cm relative to an origin point org=(X, Y, Z) in metres (attachments)."""
    bm = bmesh.new()
    r = bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=((x1 - x0) * 0.01, (y1 - y0) * 0.01, (z1 - z0) * 0.01), verts=r["verts"])
    bmesh.ops.translate(bm, vec=(org[0] + (x0 + x1) * 0.005, org[1] + (y0 + y1) * 0.005,
                                 org[2] + (z0 + z1) * 0.005), verts=r["verts"])
    return finish(name, bm, mat, bevel)


def mcyl_x(name, org, x, y, z, r_cm, len_cm, mat, sides=10):
    """Cylinder with its axis along X (cm, relative to org)."""
    bm = bmesh.new()
    r, h = r_cm * 0.01, len_cm * 0.01
    cx, cy, cz = org[0] + x * 0.01, org[1] + y * 0.01, org[2] + z * 0.01
    a_ring, b_ring = [], []
    for i in range(sides):
        a = 2 * math.pi * i / sides
        a_ring.append(bm.verts.new((cx - h / 2, cy + math.cos(a) * r, cz + math.sin(a) * r)))
        b_ring.append(bm.verts.new((cx + h / 2, cy + math.cos(a) * r, cz + math.sin(a) * r)))
    for i in range(sides):
        j = (i + 1) % sides
        bm.faces.new((a_ring[i], a_ring[j], b_ring[j], b_ring[i]))
    bm.faces.new(a_ring[::-1])
    bm.faces.new(b_ring)
    return finish(name, bm, mat)


def mrevolve(name, org, prof, zc_cm, mat, sides=12):
    """Body of revolution along X, cm relative to org. prof = [(x_cm, radius_cm), ...]; axis at height zc_cm."""
    bm = bmesh.new()
    rings = []
    for x, rc in prof:
        r = rc * 0.01
        ring = []
        for i in range(sides):
            a = 2 * math.pi * i / sides + math.pi / sides
            ring.append(bm.verts.new((org[0] + x * 0.01, org[1] + math.cos(a) * r,
                                      org[2] + zc_cm * 0.01 + math.sin(a) * r)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    return finish(name, bm, mat)


def mrevolve_hollow(name, org, prof_out, prof_in, zc_cm, mat, sides=12):
    """Hollow body of revolution along X (open bore, rims at both ends). Profiles share the same x values."""
    bm = bmesh.new()
    def rings(prof):
        out = []
        for x, rc in prof:
            r = rc * 0.01
            out.append([bm.verts.new((org[0] + x * 0.01, org[1] + math.cos(2 * math.pi * i / sides + math.pi / sides) * r,
                                      org[2] + zc_cm * 0.01 + math.sin(2 * math.pi * i / sides + math.pi / sides) * r))
                        for i in range(sides)])
        return out
    ro, ri = rings(prof_out), rings(prof_in)
    for rs in (ro, ri):
        for a, b in zip(rs, rs[1:]):
            for i in range(sides):
                j = (i + 1) % sides
                bm.faces.new((a[i], a[j], b[j], b[i]))
    for k in (0, -1):                       # rims
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new((ro[k][i], ro[k][j], ri[k][j], ri[k][i]))
    return finish(name, bm, mat)


# ---------------------------------------------------------------------------
# Centimetre helpers (props, melee weapons): X = long axis, Z = up/edge, Y = width. Origin = (0, 0, 0).
# ---------------------------------------------------------------------------
from mathutils import Matrix


def cprism(name, pts_cm, width_cm, mat, bevel=0.0, yoff_cm=0.0):
    """Side-profile polygon in the XZ plane (cm), extruded along Y and centred."""
    w = width_cm * 0.01
    bm = bmesh.new()
    vs = [bm.verts.new((x * 0.01, -w / 2 + yoff_cm * 0.01, z * 0.01)) for x, z in pts_cm]
    f = bm.faces.new(vs)
    r = bmesh.ops.extrude_face_region(bm, geom=[f])
    nv = [e for e in r["geom"] if isinstance(e, bmesh.types.BMVert)]
    bmesh.ops.translate(bm, vec=(0, w, 0), verts=nv)
    bmesh.ops.triangulate(bm, faces=[x for x in bm.faces if len(x.verts) > 4])
    return finish(name, bm, mat, bevel)


def cstrip(name, center_cm, th_cm, width_cm, mat, bevel=0.0):
    """Thick polyline in the XZ plane (cm) extruded along Y: curved claws, hooks, rims."""
    n = len(center_cm)
    left, right = [], []
    for i, (x, z) in enumerate(center_cm):
        a, b = center_cm[max(i - 1, 0)], center_cm[min(i + 1, n - 1)]
        tx, tz = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(tx, tz) or 1.0
        nx, nz = -tz / ln, tx / ln
        left.append((x + nx * th_cm / 2, z + nz * th_cm / 2))
        right.append((x - nx * th_cm / 2, z - nz * th_cm / 2))
    return cprism(name, left + right[::-1], width_cm, mat, bevel)


def cloft(name, stations, mat, chamfer=0.38):
    """Chamfered-rectangle rings along X. stations = [(x, half_y, half_z[, centre_y, centre_z]), ...] in cm."""
    bm = bmesh.new()
    rings = []
    for st in stations:
        x, hy, hz = st[0], st[1], st[2]
        cy, cz = (st[3], st[4]) if len(st) > 3 else (0.0, 0.0)
        c = chamfer * min(hy, hz)
        pts = [(-hy + c, -hz), (hy - c, -hz), (hy, -hz + c), (hy, hz - c),
               (hy - c, hz), (-hy + c, hz), (-hy, hz - c), (-hy, -hz + c)]
        rings.append([bm.verts.new((x * 0.01, (cy + py) * 0.01, (cz + pz) * 0.01)) for py, pz in pts])
    for a, b in zip(rings, rings[1:]):
        for i in range(8):
            j = (i + 1) % 8
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    return finish(name, bm, mat)


def ccyl(name, axis, center_cm, r_cm, len_cm, mat, sides=12):
    """Cylinder along axis 'x' | 'y' | 'z' (cm)."""
    bm = bmesh.new()
    r, h = r_cm * 0.01, len_cm * 0.01
    cx, cy, cz = [c * 0.01 for c in center_cm]
    a_ring, b_ring = [], []
    for i in range(sides):
        a = 2 * math.pi * i / sides
        c, s = math.cos(a) * r, math.sin(a) * r
        if axis == "x":
            pa, pb = (cx - h / 2, cy + c, cz + s), (cx + h / 2, cy + c, cz + s)
        elif axis == "y":
            pa, pb = (cx + c, cy - h / 2, cz + s), (cx + c, cy + h / 2, cz + s)
        else:
            pa, pb = (cx + c, cy + s, cz - h / 2), (cx + c, cy + s, cz + h / 2)
        a_ring.append(bm.verts.new(pa)); b_ring.append(bm.verts.new(pb))
    for i in range(sides):
        j = (i + 1) % sides
        bm.faces.new((a_ring[i], a_ring[j], b_ring[j], b_ring[i]))
    bm.faces.new(a_ring[::-1])
    bm.faces.new(b_ring)
    return finish(name, bm, mat)


def place(obj, loc_cm=(0, 0, 0), rot_deg=(0, 0, 0)):
    """Bake a rotation (M = Rx*Ry*Rz) and translation (cm) into the mesh data."""
    rx, ry, rz = [math.radians(a) for a in rot_deg]
    m = (Matrix.Translation([c * 0.01 for c in loc_cm]) @ Matrix.Rotation(rx, 4, "X")
         @ Matrix.Rotation(ry, 4, "Y") @ Matrix.Rotation(rz, 4, "Z"))
    obj.data.transform(m)
    obj.data.update()
    return obj


def zrev(name, prof_rz, mat, sides=12, loop=False, xy_cm=(0.0, 0.0)):
    """Body of revolution around Z (cm). prof_rz = [(radius, z), ...] bottom to top.
    Open profiles get caps at both ends (radius 0 = apex). loop=True joins the last ring to the first: a hollow ring
    (tape roll, washer) whose profile is a closed rectangle."""
    bm = bmesh.new()
    cx, cy = xy_cm[0] * 0.01, xy_cm[1] * 0.01
    rings = []
    for r, z in prof_rz:
        if r < 1e-6:
            rings.append([bm.verts.new((cx, cy, z * 0.01))])
        else:
            rings.append([bm.verts.new((cx + math.cos(2 * math.pi * i / sides + math.pi / sides) * r * 0.01,
                                        cy + math.sin(2 * math.pi * i / sides + math.pi / sides) * r * 0.01,
                                        z * 0.01)) for i in range(sides)])
    pairs = list(zip(rings, rings[1:])) + ([(rings[-1], rings[0])] if loop else [])
    for a, b in pairs:
        for i in range(sides):
            j = (i + 1) % sides
            if len(a) == 1 and len(b) == 1:
                continue
            if len(a) == 1:
                bm.faces.new((a[0], b[j], b[i]))
            elif len(b) == 1:
                bm.faces.new((a[i], a[j], b[0]))
            else:
                bm.faces.new((a[i], a[j], b[j], b[i]))
    if not loop:
        for ring in (rings[0], rings[-1]):
            if len(ring) > 1:
                bm.faces.new(ring)
    return finish(name, bm, mat)


def hollow_box(name, x0, x1, y0, y1, z0, z1, wall, thick, mat, open_side="top"):
    """Thin-walled box as ONE closed shell (cm): a tray open at the top or a lid open at the bottom.
    wall = side thickness, thick = floor / ceiling thickness. Outer faces, rim, inner walls and inner floor are real faces,
    so the inside is visible when a lid is taken off."""
    bm = bmesh.new()
    s = 0.01
    flip = open_side == "bottom"
    zm = (lambda z: z0 + z1 - z) if flip else (lambda z: z)
    def V(x, y, z):
        return bm.verts.new((x * s, y * s, zm(z) * s))
    xi0, xi1, yi0, yi1 = x0 + wall, x1 - wall, y0 + wall, y1 - wall
    ob = [V(x0, y0, z0), V(x1, y0, z0), V(x1, y1, z0), V(x0, y1, z0)]            # outer bottom ring
    ot = [V(x0, y0, z1), V(x1, y0, z1), V(x1, y1, z1), V(x0, y1, z1)]            # outer top ring = rim
    it = [V(xi0, yi0, z1), V(xi1, yi0, z1), V(xi1, yi1, z1), V(xi0, yi1, z1)]    # inner rim ring
    ib = [V(xi0, yi0, z0 + thick), V(xi1, yi0, z0 + thick), V(xi1, yi1, z0 + thick), V(xi0, yi1, z0 + thick)]
    bm.faces.new(ob)
    bm.faces.new(ib)
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((ob[i], ob[j], ot[j], ot[i]))
        bm.faces.new((ot[i], ot[j], it[j], it[i]))
        bm.faces.new((it[i], it[j], ib[j], ib[i]))
    return finish(name, bm, mat)
