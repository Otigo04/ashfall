"""Exports the loot items (run right after build_items.py):
  ExternalAssets/Export/Items/<Category>/SM_Item_<Name>.fbx          body + UCX_ box
  ExternalAssets/Export/Items/<Category>/SM_Item_<Name>_Lid|Cap.fbx  separate lid / cap (origin = hinge or attach point) + UCX_ box
  ExternalAssets/Blender/Items/<Category>/SM_Item_<Name>.blend       one file per item: body, lid(s), collision, open/close actions
Every FBX is re-imported and compared with the source (vertex count, size, collision count, materials).
The split into one .blend per item (split_blends.py) is the last step.
"""
import os, sys
import bpy

root = os.path.expanduser("~/Desktop/ashfall/ExternalAssets")
O = bpy.data.objects
CATEGORIES = {
    "Food": ["CannedBeans", "CannedFish", "EnergyBar"],
    "Drink": ["WaterBottle", "Canteen"],
    "Medical": ["FirstAidKit", "Painkillers", "Antibiotics"],
    "Materials": ["RopeCoil", "ScrapMetal", "NailBundle", "WoodPlank", "DuctTape"],
    "Tools": ["Flashlight", "Lighter", "Battery"],
    "Ammo": ["Ammo556"],
}

# assembled pose, items on top of each other at the origin (the layout empties only exist for the preview)
bpy.context.scene.frame_set(0)
for o in O:
    if o.name.startswith("LAYOUT_"):
        o.location = (0, 0, 0)
    if o.animation_data:
        o.animation_data.action = None
for o in O:
    if "rest_location" in o:
        o.location = o["rest_location"]; o.rotation_euler = (0, 0, 0)
combined = os.path.join(bpy.app.tempdir, "_items_combined.blend")     # scratch file, split at the end
bpy.ops.wm.save_as_mainfile(filepath=combined, copy=True)

FBX = dict(use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_UNITS", global_scale=1.0,
           axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_mesh_modifiers=False,
           add_leaf_bones=False, bake_anim=False)


def export(mesh_name, cat, at_origin):
    objs = [O[mesh_name], O[f"UCX_{mesh_name}_01"]]
    for o in objs:
        o.hide_set(False)                                         # hidden objects cannot be selected, so they would not be exported
    saved = [o.location.copy() for o in objs]
    if at_origin:
        for o in objs:
            o.location = (0, 0, 0)
    for o in O:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(filepath=f"{root}/Export/Items/{cat}/{mesh_name}.fbx", **FBX)
    for o, loc in zip(objs, saved):
        o.location = loc
    m = objs[0]
    return (cat, len(m.data.vertices), sorted(round(d * 100, 2) for d in m.dimensions), len(m.material_slots))


src, jobs = {}, []
for cat, names in CATEGORIES.items():
    os.makedirs(f"{root}/Export/Items/{cat}", exist_ok=True)
    for n in names:
        body = f"SM_Item_{n}"
        pieces = sorted(o.name for o in O if o.name.startswith(body + "_") and o.type == "MESH" and not o.name.startswith("UCX_"))
        src[body] = export(body, cat, False)
        for p in pieces:
            src[p] = export(p, cat, True)                         # lid / cap: origin = hinge, so move to the world origin
        objects = [body, f"UCX_{body}_01"] + pieces + [f"UCX_{p}_01" for p in pieces]
        actions = [a.name for a in bpy.data.actions if a.name.startswith(f"AN_{n}_")]
        jobs.append(dict(target=f"{root}/Blender/Items/{cat}/{body}.blend", objects=objects, actions=actions,
                         reset_location=False))

problems = []
for name, (cat, nv, dims_src, nmat) in src.items():
    before = set(O.keys())
    bpy.ops.import_scene.fbx(filepath=f"{root}/Export/Items/{cat}/{name}.fbx")
    new = [O[k] for k in O.keys() if k not in before]
    meshes = [o for o in new if o.type == "MESH" and not o.name.startswith("UCX_")]
    ucx = [o for o in new if o.name.startswith("UCX_")]
    if len(meshes) != 1:
        problems.append((name, "expected 1 visual mesh, got", len(meshes)))
    else:
        m = meshes[0]
        s = m.matrix_world.to_scale()[0]
        dims = sorted(round(d * 100 * s, 2) for d in m.dimensions)
        if len(m.data.vertices) != nv:
            problems.append((name, "vertex count", len(m.data.vertices), "!=", nv))
        if any(abs(a - b) > 0.05 for a, b in zip(dims, dims_src)):
            problems.append((name, "size mismatch", dims, dims_src))
        if len(m.material_slots) != nmat:
            problems.append((name, "material slots", len(m.material_slots), "!=", nmat))
    if len(ucx) != 1:
        problems.append((name, "UCX count", len(ucx)))
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
print("EXPORT round trip problems:", problems if problems else "none")
print(len(src), "meshes exported (bodies and lids / caps)")

sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import importlib, split_blends
importlib.reload(split_blends)          # Blender keeps old module versions alive between runs
split_blends.run(combined, jobs)
