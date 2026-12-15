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
COLOURS = {"MI_WoodLight": (0.36, 0.22, 0.11, 1), "MI_WoodDark": (0.13, 0.08, 0.045, 1), "MI_SteelDark": (0.08, 0.085, 0.09, 1)}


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
hammer()
