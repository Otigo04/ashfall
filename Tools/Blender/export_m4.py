"""Exports FBX files to ExternalAssets/Export/Weapons and splits the scene into one .blend per model under
ExternalAssets/Blender/Weapons/M4 (run after anim_m4.py). The split is the last step."""
import bpy, os
from mathutils import Matrix
root = os.path.expanduser("~/Desktop/ashfall/ExternalAssets")
arm = bpy.data.objects["M4_Armature"]
sc = bpy.context.scene
O = bpy.data.objects

O["SK_M4"].hide_set(False); O["SK_M4_ExtMag"].hide_set(True)
for n in ("SM_M4_Suppressor", "SM_M4_RedDot"): O[n].hide_set(False)
arm.animation_data.action = None
combined = os.path.join(bpy.app.tempdir, "_m4_combined.blend")   # scratch file, split into one .blend per model at the end
bpy.ops.wm.save_as_mainfile(filepath=combined, copy=True)

def select(objs):
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in objs:
        o.hide_set(False); o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]

FBX = dict(use_selection=True, apply_scale_options="FBX_SCALE_UNITS", global_scale=1.0,
           axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_mesh_modifiers=False,
           add_leaf_bones=False, use_armature_deform_only=False)
out = root + "/Export/Weapons/"
done = []
for mesh in ("SK_M4", "SK_M4_ExtMag"):
    was = O[mesh].hide_get()
    select([arm, O[mesh]])
    bpy.ops.export_scene.fbx(filepath=out + mesh + ".fbx", object_types={"ARMATURE", "MESH"}, bake_anim=False, **FBX)
    O[mesh].hide_set(was); done.append(mesh)
for name in ("SM_M4_Magazine", "SM_M4_ExtendedMagazine", "SM_M4_Suppressor", "SM_M4_RedDot"):
    o = O[name]
    hid, par, mw = o.hide_get(), o.parent, o.matrix_world.copy()
    o.parent = None; o.matrix_world = Matrix.Identity(4)
    select([o])
    bpy.ops.export_scene.fbx(filepath=out + name + ".fbx", object_types={"MESH"}, bake_anim=False, **FBX)
    o.parent = par; o.matrix_world = mw; o.hide_set(hid); done.append(name)
for name in ("AS_M4_Fire", "AS_M4_FireLast", "AS_M4_Reload", "AS_M4_ReloadEmpty"):
    act = bpy.data.actions[name]
    arm.animation_data.action = act
    sc.frame_start, sc.frame_end = int(act.frame_range[0]), int(act.frame_range[1])
    select([arm])
    bpy.ops.export_scene.fbx(filepath=out + name + ".fbx", object_types={"ARMATURE"}, bake_anim=True,
        bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
        bake_anim_force_startend_keying=True, bake_anim_step=1.0, bake_anim_simplify_factor=0.0, **FBX)
    done.append(name)
arm.animation_data.action = None
for n in ("SM_M4_Magazine", "SM_M4_ExtendedMagazine"): O[n].hide_set(True)
for f in done: print(f, os.path.getsize(out + f + ".fbx"))

# ---- one .blend per model ----
import sys
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import importlib, split_blends
importlib.reload(split_blends)          # Blender keeps old module versions alive between runs
BL = root + "/Blender/Weapons/M4"
ACT = ["AS_M4_Fire", "AS_M4_FireLast", "AS_M4_Reload", "AS_M4_ReloadEmpty"]
split_blends.run(combined, [
    dict(target=f"{BL}/SK_M4.blend", objects=["SK_M4", "M4_Armature"], actions=ACT),
    dict(target=f"{BL}/SK_M4_ExtMag.blend", objects=["SK_M4_ExtMag", "M4_Armature"], actions=ACT),
    dict(target=f"{BL}/SM_M4_Magazine.blend", objects=["SM_M4_Magazine"]),
    dict(target=f"{BL}/SM_M4_ExtendedMagazine.blend", objects=["SM_M4_ExtendedMagazine"]),
    dict(target=f"{BL}/SM_M4_Suppressor.blend", objects=["SM_M4_Suppressor"], unparent=["SM_M4_Suppressor"]),
    dict(target=f"{BL}/SM_M4_RedDot.blend", objects=["SM_M4_RedDot"], unparent=["SM_M4_RedDot"]),
])
