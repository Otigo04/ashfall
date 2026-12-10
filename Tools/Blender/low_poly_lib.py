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
