"""Models the building meshes in Blender (low poly, bevelled planks) and exports them as FBX.

  blender --background --factory-startup --python Tools/Scripts/Make-BuildMeshes.py

Out: ExternalAssets/Export/Building/*.fbx, sources in ExternalAssets/Blender/Building/*.blend.
Metres in Blender; the pivot is the middle of the underside. Material names are the warehouse material instances.
"""
import math
import os
import random

import bpy

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
EXPORT = os.path.join(ROOT, "ExternalAssets", "Export", "Building")
SOURCES = os.path.join(ROOT, "ExternalAssets", "Blender", "Building")
COLOURS = {"MI_WoodLight": (0.36, 0.22, 0.11, 1), "MI_WoodDark": (0.13, 0.08, 0.045, 1), "MI_SteelDark": (0.08, 0.085, 0.09, 1),
           "MI_Rust": (0.32, 0.14, 0.07, 1)}


def material(name):
    mat = bpy.data.materials.get(name)
    if not mat:
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = COLOURS[name]
    return mat


def box(name, size, at, mat, turn=(0.0, 0.0, 0.0), bevel=0.008):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=at, rotation=turn)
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


def finish(name, parts):
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    bpy.context.scene.cursor.location = (0, 0, 0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(SOURCES, name + ".blend"))
    bpy.ops.export_scene.fbx(filepath=os.path.join(EXPORT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    print("exported", name, tuple(round(v, 3) for v in obj.dimensions))


def empty_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def wood_fence():
    """2 m wide, 1.2 m high: three posts and three rough planks nailed to their front."""
    empty_scene()
    rnd = random.Random(7)
    parts = []
    for x in (-0.93, 0.0, 0.93):
        height = 1.2 + rnd.uniform(-0.02, 0.02)
        parts.append(box("post", (0.12, 0.10, height), (x, 0.02, height / 2), "MI_WoodDark", bevel=0.012))
    for z in (0.3, 0.66, 1.02):
        tilt = math.radians(rnd.uniform(-0.7, 0.7))
        parts.append(box("plank", (1.99, 0.04, 0.17), (0.0, -0.05, z + rnd.uniform(-0.015, 0.015)), "MI_WoodLight", turn=(0, tilt, 0)))
        for x in (-0.93, 0.0, 0.93):
            for dz in (-0.045, 0.045):
                parts.append(box("nail", (0.016, 0.012, 0.016), (x, -0.073, z + dz), "MI_SteelDark", bevel=0))
    finish("SM_Build_WoodFence", parts)


def wood_floor():
    """2 m x 2 m, 0.2 m thick, pivot the middle of the underside: a frame of beams under boards laid along X."""
    empty_scene()
    rnd = random.Random(11)
    parts = []
    # beams under the boards (Y direction), three of them
    for x in (-0.90, 0.0, 0.90):
        parts.append(box("beam", (0.16, 1.98, 0.12), (x, 0.0, 0.06), "MI_WoodDark", bevel=0.01))
    # ten boards, 0.2 m wide, a little uneven in height
    for i in range(10):
        y = -0.9 + i * 0.2
        lift = rnd.uniform(-0.004, 0.004)
        parts.append(box("board", (1.99, 0.192, 0.08), (0.0, y, 0.16 + lift), "MI_WoodLight", bevel=0.006))
    finish("SM_Build_WoodFloor", parts)


def wood_wall():
    """2 m wide (X), 0.2 m thick (Y), 3 m high, pivot the middle of the underside: posts, rails and boards."""
    empty_scene()
    rnd = random.Random(23)
    parts = []
    for x in (-0.94, 0.0, 0.94):
        parts.append(box("post", (0.12, 0.14, 3.0), (x, 0.0, 1.5), "MI_WoodDark", bevel=0.012))
    for z in (0.08, 1.5, 2.92):
        parts.append(box("rail", (1.99, 0.14, 0.12), (0.0, 0.0, z), "MI_WoodDark", bevel=0.01))
    # horizontal boards on both faces
    for side in (-1, 1):
        for i in range(15):
            z = 0.1 + i * 0.2
            tilt = math.radians(rnd.uniform(-0.4, 0.4))
            parts.append(box("board", (1.99, 0.04, 0.185), (0.0, side * 0.08, z + rnd.uniform(-0.006, 0.006)), "MI_WoodLight",
                             turn=(0, tilt, 0), bevel=0.006))
    finish("SM_Build_WoodWall", parts)


def board_block(parts, collision, x0, x1, z0, z1, rnd):
    """A section of wall between x0..x1 and z0..z1 (m): a dark core with horizontal boards on both faces. Collision: one box."""
    width, height = x1 - x0, z1 - z0
    if width < 0.01 or height < 0.01:
        return
    cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    parts.append(box("core", (width, 0.14, height), (cx, 0.0, cz), "MI_WoodDark", bevel=0.008))
    count = max(1, round(height / 0.2))
    pitch = height / count
    for side in (-1, 1):
        for i in range(count):
            parts.append(box("board", (width - 0.004, 0.04, pitch - 0.012),
                             (cx, side * 0.08, z0 + pitch * (i + 0.5) + rnd.uniform(-0.004, 0.004)), "MI_WoodLight", bevel=0.005))
    collision.append(box("collision", (width, 0.2, height), (cx, 0.0, cz), None, bevel=0))


def frame_trim(parts, width, sill, height):
    """Dark trim around the opening on both faces (it is what the barricade boards rest against: 3 cm proud of the wall)."""
    trim_w, trim_t = 0.08, 0.03
    for face in (-1, 1):
        y = face * (0.1 + trim_t / 2 - 0.002)
        pieces = [(width + 2 * trim_w, trim_w, sill + height + trim_w / 2, 0.0),
                  (trim_w, height, sill + height / 2, -(width / 2 + trim_w / 2)),
                  (trim_w, height, sill + height / 2, width / 2 + trim_w / 2)]
        if sill > 0:
            pieces.append((width + 2 * trim_w, trim_w, sill - trim_w / 2, 0.0))
        for length, tall, z, x in pieces:
            parts.append(box("trim", (length, trim_t, tall), (x, y, z), "MI_WoodDark", bevel=0.006))


def finish_with_collision(name, parts, collision):
    """Like finish(), with UCX_ collision shapes exported along (Unreal turns them into the collision of the mesh)."""
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    bpy.context.scene.cursor.location = (0, 0, 0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    for index, shape in enumerate(collision):
        shape.name = "UCX_%s_%02d" % (name, index)
        shape.data.materials.clear()
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    for shape in collision:
        shape.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(SOURCES, name + ".blend"))
    bpy.ops.export_scene.fbx(filepath=os.path.join(EXPORT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
    print("exported", name, tuple(round(v, 3) for v in obj.dimensions), len(collision), "collision shapes")


def wall_with_opening(name, width, sill, height):
    """A wall piece (2 m x 0.2 m x 3 m, pivot the middle of the underside) with an opening of width x height whose underside
    is sill above the floor. The opening matches the barricade boards of the test house (door 1.3 x 2.1, window 1.2 x 1.0 at 1.0)."""
    empty_scene()
    rnd = random.Random(41)
    parts, collision = [], []
    left, right = -width / 2, width / 2
    board_block(parts, collision, -1.0, left, 0.0, 3.0, rnd)
    board_block(parts, collision, right, 1.0, 0.0, 3.0, rnd)
    board_block(parts, collision, left, right, sill + height, 3.0, rnd)
    if sill > 0:
        board_block(parts, collision, left, right, 0.0, sill, rnd)
    frame_trim(parts, width, sill, height)
    finish_with_collision(name, parts, collision)


def wood_roof():
    """2 m x 2 m, 0.2 m thick, pivot the middle of the underside: a dark slab under eight overlapping rusty sheets."""
    empty_scene()
    rnd = random.Random(53)
    parts = [box("slab", (1.99, 1.99, 0.12), (0.0, 0.0, 0.06), "MI_WoodDark", bevel=0.01)]
    for i in range(8):
        y = -0.875 + i * 0.25
        parts.append(box("sheet", (1.99, 0.26, 0.08), (0.0, y, 0.16 + rnd.uniform(-0.003, 0.003)), "MI_Rust", bevel=0.006))
    finish("SM_Build_WoodRoof", parts)


def storage_chest():
    """100 cm wide (X), 55 cm deep (Y), 70 cm high; pivot the middle of the underside. A plank box with a lid, two iron bands, a latch. The front faces -Y."""
    empty_scene()
    rnd = random.Random(61)
    parts = [
        box("body", (0.98, 0.54, 0.44), (0.0, 0.0, 0.25), "MI_WoodDark", bevel=0.012),
        box("foot_l", (0.10, 0.54, 0.04), (-0.44, 0.0, 0.02), "MI_WoodDark", bevel=0.006),
        box("foot_r", (0.10, 0.54, 0.04), (0.44, 0.0, 0.02), "MI_WoodDark", bevel=0.006),
        box("lid", (1.0, 0.56, 0.14), (0.0, 0.0, 0.57), "MI_WoodLight", bevel=0.018),
        box("latch", (0.10, 0.03, 0.12), (0.0, -0.285, 0.50), "MI_SteelDark", bevel=0.005),
    ]
    for z in (0.12, 0.26, 0.40):
        parts.append(box("plank", (0.99, 0.02, 0.12), (0.0, -0.275, z + rnd.uniform(-0.004, 0.004)), "MI_WoodLight", bevel=0.005))
    for x in (-0.33, 0.33):
        parts.append(box("band", (0.07, 0.585, 0.62), (x, 0.0, 0.37), "MI_SteelDark", bevel=0.006))
    finish("SM_Build_StorageChest", parts)


def workbench():
    """160 cm wide (X), 70 cm deep (Y), 92 cm high; pivot the middle of the underside. A thick top on four legs, a low shelf, a vice at the left end."""
    empty_scene()
    rnd = random.Random(67)
    parts = [box("top", (1.6, 0.7, 0.07), (0.0, 0.0, 0.885), "MI_WoodLight", bevel=0.012),
             box("shelf", (1.44, 0.58, 0.04), (0.0, 0.0, 0.26), "MI_WoodLight", bevel=0.008)]
    for x in (-0.72, 0.72):
        for y in (-0.28, 0.28):
            parts.append(box("leg", (0.09, 0.09, 0.85), (x, y, 0.425), "MI_WoodDark", bevel=0.008))
    for x in (-0.72, 0.72):
        parts.append(box("brace", (0.05, 0.56, 0.06), (x, 0.0, 0.70), "MI_WoodDark", bevel=0.006))
    for z in (0.55, 0.62):
        parts.append(box("rail", (1.44, 0.04, 0.05), (0.0, -0.28, z), "MI_WoodDark", bevel=0.006))
    parts.append(box("vice_jaw", (0.10, 0.20, 0.10), (-0.60, -0.36, 0.97), "MI_SteelDark", bevel=0.008))
    parts.append(box("vice_screw", (0.03, 0.03, 0.18), (-0.60, -0.40, 0.99), "MI_SteelDark", bevel=0.004))
    # a few boards left on the top, and a rusty tin
    for i in range(3):
        parts.append(box("scrap", (0.55, 0.12, 0.025), (0.28 + rnd.uniform(-0.03, 0.03), 0.12 - i * 0.02, 0.935 + i * 0.025), "MI_WoodLight",
                         turn=(0, 0, math.radians(rnd.uniform(-6, 6))), bevel=0.004))
    parts.append(box("tin", (0.09, 0.09, 0.1), (-0.25, 0.15, 0.97), "MI_Rust", bevel=0.006))
    finish("SM_Build_Workbench", parts)


def wood_door():
    """126 cm wide (X), 5 cm thick (Y), 206 cm high, pivot the middle of the underside. Fits the doorway of the wall kit (130 x 210).
    Vertical boards, two cross rails and a diagonal brace on the front (-Y), hinges on the left edge (x = -0.63), a handle on the right."""
    empty_scene()
    rnd = random.Random(71)
    parts = []
    width, height = 1.26, 2.06
    count = 7
    pitch = width / count
    for i in range(count):
        x = -width / 2 + pitch * (i + 0.5)
        parts.append(box("board", (pitch - 0.006, 0.04, height - rnd.uniform(0.0, 0.012)), (x, 0.0, height / 2), "MI_WoodLight", bevel=0.005))
    for z in (0.35, 1.7):
        parts.append(box("rail", (width - 0.02, 0.02, 0.14), (0.0, -0.03, z), "MI_WoodDark", bevel=0.005))
    run, rise = width - 0.2, 1.7 - 0.35
    parts.append(box("brace", (math.hypot(run, rise), 0.02, 0.12), (0.0, -0.035, (0.35 + 1.7) / 2), "MI_WoodDark",
                     turn=(0, -math.atan2(rise, run), 0), bevel=0.004))
    for z in (0.45, 1.6):
        parts.append(box("hinge", (0.16, 0.03, 0.07), (-0.55, -0.03, z), "MI_SteelDark", bevel=0.004))
    parts.append(box("handle", (0.03, 0.06, 0.16), (0.5, -0.05, 1.0), "MI_SteelDark", bevel=0.005))
    finish("SM_Build_WoodDoor", parts)


def hammer():
    """Lies flat, handle along X."""
    empty_scene()
    parts = [
        box("handle", (0.30, 0.034, 0.026), (-0.02, 0.0, 0.024), "MI_WoodLight", bevel=0.007),
        box("grip", (0.11, 0.038, 0.030), (-0.12, 0.0, 0.024), "MI_WoodDark", bevel=0.006),
        box("head", (0.045, 0.11, 0.045), (0.14, 0.012, 0.0225), "MI_SteelDark", bevel=0.006),
        box("face", (0.052, 0.022, 0.052), (0.14, 0.074, 0.026), "MI_SteelDark", bevel=0.005),
        box("claw_a", (0.015, 0.055, 0.020), (0.128, -0.065, 0.016), "MI_SteelDark", turn=(0, 0, math.radians(-14)), bevel=0.003),
        box("claw_b", (0.015, 0.055, 0.020), (0.152, -0.065, 0.016), "MI_SteelDark", turn=(0, 0, math.radians(14)), bevel=0.003),
    ]
    finish("SM_Item_Hammer", parts)


os.makedirs(EXPORT, exist_ok=True)
os.makedirs(SOURCES, exist_ok=True)
wood_fence()
wood_floor()
wood_wall()
wall_with_opening("SM_Build_WoodDoorway", 1.3, 0.0, 2.1)
wall_with_opening("SM_Build_WoodWindowWall", 1.2, 1.0, 1.0)
wood_roof()
storage_chest()
workbench()
wood_door()
hammer()
