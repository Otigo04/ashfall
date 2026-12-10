"""Saves SK_M4.blend and exports FBX files to ExternalAssets/Export/Weapons (run after anim_m4.py)."""
import bpy, os
from mathutils import Matrix
root = os.path.expanduser("~/Desktop/ashfall/ExternalAssets")
arm = bpy.data.objects["M4_Armature"]
sc = bpy.context.scene
O = bpy.data.objects

O["SK_M4"].hide_set(False); O["SK_M4_ExtMag"].hide_set(True)
for n in ("SM_M4_Suppressor", "SM_M4_RedDot"): O[n].hide_set(False)
arm.animation_data.action = None
bpy.ops.wm.save_as_mainfile(filepath=root + "/Blender/Weapons/SK_M4.blend", copy=True)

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
