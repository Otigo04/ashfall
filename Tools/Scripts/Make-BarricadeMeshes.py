"""Models the meshes of M6b in Blender (low poly) and exports them as FBX with UCX_ collision:
  - SM_Barricade_Door_L1..L3, SM_Barricade_Window_L1..L3: the boards of each layer of a boarded up opening
  - SM_TestHouse: a one room house with two doors and three windows (open, no leaves, no glass)
  - SM_TestGround, SM_TestPath, SM_TestHill, SM_TestTree, SM_TestRock: the outdoor test area

  "C:/Program Files/Blender Foundation/Blender 4.3/blender.exe" --background --factory-startup --python Tools/Scripts/Make-BarricadeMeshes.py

Out: ExternalAssets/Export/Building/*.fbx, sources in ExternalAssets/Blender/Building/*.blend.
Metres in Blender. Every position below is written in Unreal axes (X forward, Y right, Z up); P() turns it into
Blender axes, so what is written here is what the level shows. Pivot: middle of the underside, except the barricade
layers, whose origin is the slot origin (middle of the underside of the opening, boards on the +X side).
Material names are the warehouse material instances.
"""
import math
import os
import random

import bpy
import bmesh

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
EXPORT = os.path.join(ROOT, "ExternalAssets", "Export", "Building")
SOURCES = os.path.join(ROOT, "ExternalAssets", "Blender", "Building")
COLOURS = {
    "MI_WoodLight": (0.36, 0.22, 0.11, 1), "MI_WoodDark": (0.13, 0.08, 0.045, 1), "MI_SteelDark": (0.08, 0.085, 0.09, 1),
    "MI_Plaster": (0.55, 0.52, 0.46, 1), "MI_ConcreteDark": (0.2, 0.2, 0.21, 1), "MI_Rust": (0.32, 0.14, 0.07, 1),
    "MI_Plant": (0.12, 0.2, 0.08, 1), "MI_Concrete": (0.45, 0.45, 0.46, 1),
}

# ---- the test house, in Unreal axes, house centre on the floor. Slot yaw: the boards sit on the +X side of the slot.
HOUSE_HALF_X = 3.5          # 7 m long
HOUSE_HALF_Y = 2.5          # 5 m wide
WALL = 0.20
WALL_HEIGHT = 2.8
ROOF_RISE = 1.3
ROOF_OVERHANG = 0.4
DOOR = (1.3, 0.0, 2.1)      # width, sill, height of the opening (the navmesh needs 1.2 m or more for a zombie to pass)
WINDOW = (1.2, 1.0, 1.0)
# (name, wall, along-wall position, size)   wall: "front" x=-3.4 / "back" x=+3.4 / "left" y=-2.4 / "right" y=+2.4
OPENINGS = [
    ("Door_Front", "front", 0.0, DOOR), ("Door_Back", "back", 0.0, DOOR),
    ("Window_FrontA", "front", -1.6, WINDOW), ("Window_FrontB", "front", 1.6, WINDOW), ("Window_Right", "right", 0.0, WINDOW),
]

# ---- barricade boards
PLANK_THICK = 0.04
PLANK_HEIGHT = 0.16
PLANK_OVERLAP = 0.18        # each end reaches this far over the wall
LAYER_PITCH = 0.045
FIRST_LAYER_X = WALL / 2 + 0.03 + PLANK_THICK / 2 + 0.005   # wall face + frame trim + half a board


def P(x, y, z):
    return (x, -y, z)


def material(name):
    mat = bpy.data.materials.get(name)
    if not mat:
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = COLOURS[name]
    return mat


def box(name, size, at, mat, turn=(0.0, 0.0, 0.0), bevel=0.008):
    """size and at are in Unreal axes (size: x, y, z extent)."""
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=P(*at), rotation=turn)
    obj = bpy.context.object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if mat:
        obj.data.materials.append(material(mat))
    if bevel > 0:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 1
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return obj


def solid(name, verts, faces, mat):
    """A mesh from Unreal-axes vertices."""
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([P(*v) for v in verts], [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    if mat:
        obj.data.materials.append(material(mat))
    return obj


def hull_of(obj, name):
    """A convex copy of obj for collision."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.convex_hull(bm, input=bm.verts, use_existing_faces=False)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    copy = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(copy)
    copy.matrix_world = obj.matrix_world.copy()
    return copy


def empty_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def finish(name, parts, collision):
    """Joins the visible parts into one object, adds UCX_ collision, saves the .blend and exports the FBX."""
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    # the joined object keeps the turn of its first part; bake it so that the mesh itself is right
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.context.scene.cursor.location = (0, 0, 0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    ucx = []
    for index, shape in enumerate(collision):
        shape.name = "UCX_%s_%02d" % (name, index)
        shape.data.materials.clear()
        ucx.append(shape)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    for shape in ucx:
        shape.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(SOURCES, name + ".blend"))
    bpy.ops.export_scene.fbx(filepath=os.path.join(EXPORT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    print("exported", name, tuple(round(v, 3) for v in obj.dimensions), len(ucx), "collision shapes")


# ---------------------------------------------------------------- barricade layers

def plank(parts, rnd, layer, y, z, length, angle=0.0, nails=True):
    """One board across the opening. angle: degrees, rising towards +Y (Unreal)."""
    x = FIRST_LAYER_X + layer * LAYER_PITCH
    angle += rnd.uniform(-0.7, 0.7) if angle == 0.0 else 0.0
    z += rnd.uniform(-0.012, 0.012) if angle == 0.0 else 0.0
    length += rnd.uniform(-0.04, 0.04)
    parts.append(box("plank", (PLANK_THICK, length, PLANK_HEIGHT), (x, y, z), "MI_WoodLight", turn=(math.radians(-angle), 0, 0), bevel=0.006))
    if nails:
        a = math.radians(angle)
        for side in (-1, 1):
            d = side * (length / 2 - 0.08)
            parts.append(box("nail", (0.012, 0.018, 0.018), (x + PLANK_THICK / 2 + 0.004, y + d * math.cos(a), z + d * math.sin(a)),
                             "MI_SteelDark", bevel=0))


def barricade_layers(kind, width, height, layers):
    for index, spec in enumerate(layers):
        empty_scene()
        rnd = random.Random(31 + index + len(kind))
        parts = []
        for z in spec.get("rows", []):
            plank(parts, rnd, index, 0.0, z, width + 2 * PLANK_OVERLAP)
        if spec.get("cross"):
            span = math.hypot(width + 0.1, height)
            angle = math.degrees(math.atan2(height - PLANK_HEIGHT, width + 0.1))
            for sign in (1, -1):
                plank(parts, rnd, index, 0.0, height / 2, span, angle=sign * angle)
        x = FIRST_LAYER_X + index * LAYER_PITCH
        shape = box("collision", (0.06, width + 0.1, height), (x, 0.0, height / 2), None, bevel=0)
        finish("SM_Barricade_%s_L%d" % (kind, index + 1), parts, [shape])


# ---------------------------------------------------------------- test house

def opening_world(wall, along):
    """The centre of an opening in the wall, in Unreal axes (z = 0), and which axis the wall runs along."""
    if wall == "front":
        return (-HOUSE_HALF_X + WALL / 2, along), "y"
    if wall == "back":
        return (HOUSE_HALF_X - WALL / 2, along), "y"
    if wall == "left":
        return (along, -HOUSE_HALF_Y + WALL / 2), "x"
    return (along, HOUSE_HALF_Y - WALL / 2), "x"


def wall_pieces(parts, collision, wall):
    """Boxes of one wall: piers between the openings, a header above and a sill under each."""
    centre, axis = opening_world(wall, 0.0)
    if axis == "y":
        start, end = -HOUSE_HALF_Y, HOUSE_HALF_Y            # front and back walls own the corners
    else:
        start, end = -HOUSE_HALF_X + WALL, HOUSE_HALF_X - WALL
    openings = sorted([o for o in OPENINGS if o[1] == wall], key=lambda o: o[2])

    def put(a, b, z0, z1):
        if b - a < 0.01 or z1 - z0 < 0.01:
            return
        length, height, mid, zmid = b - a, z1 - z0, (a + b) / 2, (z0 + z1) / 2
        size = (WALL, length, height) if axis == "y" else (length, WALL, height)
        at = (centre[0], mid, zmid) if axis == "y" else (mid, centre[1], zmid)
        parts.append(box("wall", size, at, "MI_Plaster", bevel=0.01))
        collision.append(box("collision", size, at, None, bevel=0))

    cursor = start
    for _, _, along, (width, sill, height) in openings:
        put(cursor, along - width / 2, 0.0, WALL_HEIGHT)
        put(along - width / 2, along + width / 2, 0.0, sill)
        put(along - width / 2, along + width / 2, sill + height, WALL_HEIGHT)
        cursor = along + width / 2
    put(cursor, end, 0.0, WALL_HEIGHT)


def frame_trim(parts, wall, along, width, sill, height):
    """Dark wooden trim around an opening, on both faces of the wall."""
    centre, axis = opening_world(wall, along)
    trim_w, trim_t = 0.08, 0.03
    for face in (-1, 1):
        offset = face * (WALL / 2 + trim_t / 2 - 0.002)
        pieces = [(width + 2 * trim_w, trim_w, sill + height + trim_w / 2, 0.0),     # top
                  (trim_w, height, sill + height / 2, -(width / 2 + trim_w / 2)),     # left
                  (trim_w, height, sill + height / 2, width / 2 + trim_w / 2)]        # right
        if sill > 0:
            pieces.append((width + 2 * trim_w, trim_w, sill - trim_w / 2, 0.0))       # sill board
        for length, tall, z, side in pieces:
            if axis == "y":
                parts.append(box("trim", (trim_t, length, tall), (centre[0] + offset, along + side, z), "MI_WoodDark", bevel=0.006))
            else:
                parts.append(box("trim", (length, trim_t, tall), (along + side, centre[1] + offset, z), "MI_WoodDark", bevel=0.006))


def test_house():
    empty_scene()
    parts, collision = [], []
    # floor: a slab that ends 2 cm above the ground
    parts.append(box("floor", (2 * HOUSE_HALF_X, 2 * HOUSE_HALF_Y, 0.12), (0, 0, -0.04), "MI_ConcreteDark", bevel=0.01))
    collision.append(box("collision", (2 * HOUSE_HALF_X, 2 * HOUSE_HALF_Y, 0.12), (0, 0, -0.04), None, bevel=0))
    for wall in ("front", "back", "left", "right"):
        wall_pieces(parts, collision, wall)
    for _, wall, along, (width, sill, height) in OPENINGS:
        frame_trim(parts, wall, along, width, sill, height)
    # gable roof, closed like an attic
    hx, hy = HOUSE_HALF_X + ROOF_OVERHANG, HOUSE_HALF_Y + ROOF_OVERHANG
    base = WALL_HEIGHT
    verts = [(-hx, -hy, base), (hx, -hy, base), (hx, hy, base), (-hx, hy, base), (-hx, 0, base + ROOF_RISE), (hx, 0, base + ROOF_RISE)]
    faces = [(0, 3, 2, 1), (0, 1, 5, 4), (3, 4, 5, 2), (0, 4, 3), (1, 2, 5)]
    roof = solid("roof", verts, faces, "MI_Rust")
    parts.append(roof)
    collision.append(hull_of(roof, "collision"))
    finish("SM_TestHouse", parts, collision)


# ---------------------------------------------------------------- outdoor area

def test_ground():
    empty_scene()
    # 60 m long (x), 50 m wide (y), 1 m thick, pivot at the underside: placed 1 m below the floor level
    parts = [box("ground", (60.0, 50.0, 1.0), (0, 0, 0.5), "MI_Plant", bevel=0)]
    collision = [box("collision", (60.0, 50.0, 1.0), (0, 0, 0.5), None, bevel=0)]
    finish("SM_TestGround", parts, collision)


def test_path():
    empty_scene()
    # visual only: a worn strip 3.5 m wide and 30 m long, 2 cm high
    parts = [box("path", (30.0, 3.5, 0.02), (0, 0, 0.01), "MI_ConcreteDark", bevel=0)]
    finish("SM_TestPath", parts, [])


def test_hill():
    empty_scene()
    # a gentle mound (about 11 degrees); a truncated cone is convex, so it is its own collision
    radius, top, height = 10.0, 0.35, 1.6
    bpy.ops.mesh.primitive_cone_add(vertices=10, radius1=radius, radius2=radius * top, depth=height + 0.3, location=(0, 0, (height - 0.3) / 2))
    hill = bpy.context.object
    hill.name = "hill"
    hill.data.materials.append(material("MI_Plant"))
    shape = hull_of(hill, "collision")
    finish("SM_TestHill", [hill], [shape])


def test_tree():
    empty_scene()
    parts = []
    bpy.ops.mesh.primitive_cylinder_add(vertices=7, radius=0.22, depth=2.4, location=(0, 0, 1.2))
    trunk = bpy.context.object
    trunk.data.materials.append(material("MI_WoodDark"))
    parts.append(trunk)
    for radius, depth, z in ((1.7, 2.6, 3.0), (1.25, 2.2, 4.3)):
        bpy.ops.mesh.primitive_cone_add(vertices=7, radius1=radius, radius2=0.0, depth=depth, location=(0, 0, z))
        cone = bpy.context.object
        cone.data.materials.append(material("MI_Plant"))
        parts.append(cone)
    shape = hull_of(trunk, "collision")
    finish("SM_TestTree", parts, [shape])


def test_rock():
    empty_scene()
    rnd = random.Random(5)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=1.0, location=(0, 0, 0))
    rock = bpy.context.object
    for vert in rock.data.vertices:
        vert.co.x *= 1.0 + rnd.uniform(-0.25, 0.25)
        vert.co.y *= 1.0 + rnd.uniform(-0.25, 0.25)
        vert.co.z = max(vert.co.z * 0.55 + rnd.uniform(-0.1, 0.1), -0.1)
    rock.location.z = 0.45
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)
    rock.data.materials.append(material("MI_ConcreteDark"))
    shape = hull_of(rock, "collision")
    finish("SM_TestRock", [rock], [shape])


os.makedirs(EXPORT, exist_ok=True)
os.makedirs(SOURCES, exist_ok=True)
barricade_layers("Door", DOOR[0], DOOR[2], [{"rows": [0.30, 1.05, 1.80]}, {"rows": [0.68, 1.43, 2.00]}, {"cross": True}])
barricade_layers("Window", WINDOW[0], WINDOW[2], [{"rows": [0.25, 0.75]}, {"rows": [0.08, 0.50, 0.93]}, {"cross": True}])
test_house()
test_ground()
test_path()
test_hill()
test_tree()
test_rock()
