"""Exports the 5.56 set and splits the scene into one .blend per model (run after build_ammo.py; the split is the last step):
  ExternalAssets/Export/Items/Ammo/SM_Item_Ammo556, SM_Item_MagM4, SM_Item_MagM4Ext  (+ UCX_ box each)
  ExternalAssets/Export/Weapons/Shared/SM_Casing_556
Each FBX is re-imported and compared with the source (vertex count, size, collision count).
"""
import os
import bpy
from mathutils import Matrix

root = os.path.expanduser("~/Desktop/ashfall/ExternalAssets")
O = bpy.data.objects
combined = os.path.join(bpy.app.tempdir, "_ammo_combined.blend")   # scratch file, split at the end
bpy.ops.wm.save_as_mainfile(filepath=combined, copy=True)

TARGETS = {"SM_Item_Ammo556": "Items/Ammo", "SM_Item_MagM4": "Items/Ammo",
           "SM_Item_MagM4Ext": "Items/Ammo", "SM_Casing_556": "Weapons/Shared"}
FBX = dict(use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_UNITS", global_scale=1.0,
           axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_mesh_modifiers=False,
           add_leaf_bones=False, bake_anim=False)
src = {}
for name, folder in TARGETS.items():
    os.makedirs(f"{root}/Export/{folder}", exist_ok=True)
    objs = [O[name]] + sorted([o for o in O if o.name.startswith(f"UCX_{name}_")], key=lambda o: o.name)
    saved = [o.location.copy() for o in objs]
    for o in objs:
        o.location = (0, 0, 0)
    for o in O:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(filepath=f"{root}/Export/{folder}/{name}.fbx", **FBX)
    for o, loc in zip(objs, saved):
        o.location = loc
    src[name] = (len(objs[0].data.vertices), sorted(round(d * 100, 2) for d in objs[0].dimensions), len(objs) - 1)

problems = []
for name, folder in TARGETS.items():
    before = set(O.keys())
    bpy.ops.import_scene.fbx(filepath=f"{root}/Export/{folder}/{name}.fbx")
    new = [O[k] for k in O.keys() if k not in before]
    meshes = [o for o in new if o.type == "MESH" and not o.name.startswith("UCX_")]
    ucx = [o for o in new if o.name.startswith("UCX_")]
    if len(meshes) != 1:
        problems.append((name, "expected 1 visual mesh, got", len(meshes)))
    else:
        m = meshes[0]
        s = m.matrix_world.to_scale()[0]
        dims = sorted(round(d * 100 * s, 2) for d in m.dimensions)
        if len(m.data.vertices) != src[name][0]:
            problems.append((name, "vertex count", len(m.data.vertices), "!=", src[name][0]))
        if any(abs(a - b) > 0.05 for a, b in zip(dims, src[name][1])):
            problems.append((name, "size mismatch", dims, src[name][1]))
        if not m.material_slots:
            problems.append((name, "no materials after import"))
    if len(ucx) != src[name][2]:
        problems.append((name, "UCX count", len(ucx), "!=", src[name][2]))
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
print("EXPORT round trip problems:", problems if problems else "none")
for name, folder in TARGETS.items():
    print(f"{folder}/{name}.fbx", os.path.getsize(f"{root}/Export/{folder}/{name}.fbx"), "bytes")

# ---- one .blend per model ----
import sys
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import split_blends
BL = root + "/Blender"
split_blends.run(combined, [
    dict(target=f"{BL}/Items/Ammo/SM_Item_Ammo556.blend", objects=["SM_Item_Ammo556", "UCX_SM_Item_Ammo556_01"]),
    dict(target=f"{BL}/Items/Ammo/SM_Item_MagM4.blend", objects=["SM_Item_MagM4", "UCX_SM_Item_MagM4_01"]),
    dict(target=f"{BL}/Items/Ammo/SM_Item_MagM4Ext.blend", objects=["SM_Item_MagM4Ext", "UCX_SM_Item_MagM4Ext_01"]),
    dict(target=f"{BL}/Weapons/Shared/SM_Casing_556.blend", objects=["SM_Casing_556"]),
])
