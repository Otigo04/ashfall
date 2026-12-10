"""Exports to ExternalAssets/Export/Weapons/Melee and splits the scene into one .blend per weapon under
ExternalAssets/Blender/Weapons/Melee (the split is the last step):
  SM_Weapon_<Name>.fbx           static mesh + UCX_ collision boxes
  SK_Weapon_<Name>.fbx           skinned mesh + one-bone skeleton (root at the grip)
  AS_<Name>_AttackLight/Heavy.fbx   baked animations, armature only
Run after build_melee.py and anim_melee.py. Every FBX is re-imported into the scene and compared with the source.
"""
import os
import bpy

root = os.path.expanduser("~/Desktop/ashfall/ExternalAssets")
O = bpy.data.objects
NAMES = ["FireAxe", "Crowbar", "BaseballBat", "NailedBat", "Machete", "Sledgehammer", "CombatKnife", "PipeWrench", "Spear"]
KINDS = ("AttackLight", "AttackHeavy")
out = root + "/Export/Weapons/Melee/"
os.makedirs(out, exist_ok=True)
sc = bpy.context.scene

# saved preview state: static meshes + collision visible, rig copies hidden
for o in O:
    o.hide_set(o.name.startswith(("SK_Weapon_", "Armature_")))
for n in NAMES:
    O[f"Armature_{n}"].animation_data.action = None
combined = os.path.join(bpy.app.tempdir, "_melee_combined.blend")   # scratch file, split at the end
bpy.ops.wm.save_as_mainfile(filepath=combined, copy=True)

FBX = dict(use_selection=True, apply_scale_options="FBX_SCALE_UNITS", global_scale=1.0,
           axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_mesh_modifiers=False,
           add_leaf_bones=False)


def select(objs):
    for o in O:
        o.select_set(False)
    for o in objs:
        o.hide_set(False)
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]


src = {}
for n in NAMES:
    # ---- static mesh with collision, exported at the world origin ----
    objs = [O[f"SM_Weapon_{n}"]] + sorted([o for o in O if o.name.startswith(f"UCX_SM_Weapon_{n}_")], key=lambda o: o.name)
    saved = [o.location.copy() for o in objs]
    for o in objs:
        o.location = (0, 0, 0)
    select(objs)
    bpy.ops.export_scene.fbx(filepath=out + f"SM_Weapon_{n}.fbx", object_types={"MESH"}, bake_anim=False, **FBX)
    for o, loc in zip(objs, saved):
        o.location = loc
    m = objs[0]
    src[n] = (len(m.data.vertices), sorted(round(d * 100, 1) for d in m.dimensions), len(objs) - 1)

    # ---- skinned mesh + skeleton (armature temporarily named "Armature", moved to the origin) ----
    arm, sk = O[f"Armature_{n}"], O[f"SK_Weapon_{n}"]
    arm_loc = arm.location.copy()
    arm.name = "Armature"
    arm.location = (0, 0, 0)
    select([arm, sk])
    bpy.ops.export_scene.fbx(filepath=out + f"SK_Weapon_{n}.fbx", object_types={"ARMATURE", "MESH"}, bake_anim=False, **FBX)

    # ---- animations ----
    for kind in KINDS:
        act = bpy.data.actions[f"AS_{n}_{kind}"]
        arm.animation_data.action = act
        sc.frame_start, sc.frame_end = int(act.frame_range[0]), int(act.frame_range[1])
        select([arm])
        bpy.ops.export_scene.fbx(filepath=out + f"AS_{n}_{kind}.fbx", object_types={"ARMATURE"}, bake_anim=True,
                                 bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False,
                                 bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True,
                                 bake_anim_step=1.0, bake_anim_simplify_factor=0.0, **FBX)
        src[(n, kind)] = int(act.frame_range[1])
    arm.animation_data.action = None
    arm.location = arm_loc
    arm.name = f"Armature_{n}"
    sk.hide_set(True)
    arm.hide_set(True)

# ---- round trip: re-import every FBX, compare, remove again ----
problems = []


def new_stuff(before_objs, before_actions):
    objs = [O[k] for k in O.keys() if k not in before_objs]
    acts = [a for a in bpy.data.actions if a.name not in before_actions]
    return objs, acts


def cleanup(objs, acts):
    for o in objs:
        bpy.data.objects.remove(o, do_unlink=True)
    for a in acts:
        bpy.data.actions.remove(a)


for n in NAMES:
    for kind_path in (f"SM_Weapon_{n}", f"SK_Weapon_{n}", f"AS_{n}_AttackLight", f"AS_{n}_AttackHeavy"):
        before_o, before_a = set(O.keys()), {a.name for a in bpy.data.actions}
        bpy.ops.import_scene.fbx(filepath=out + kind_path + ".fbx")
        objs, acts = new_stuff(before_o, before_a)
        meshes = [o for o in objs if o.type == "MESH" and not o.name.startswith("UCX_")]
        arms = [o for o in objs if o.type == "ARMATURE"]
        ucx = [o for o in objs if o.name.startswith("UCX_")]
        if kind_path.startswith(("SM_", "SK_")):
            if len(meshes) != 1:
                problems.append((kind_path, "expected 1 visual mesh, got", len(meshes)))
            else:
                m = meshes[0]
                sc_x = m.matrix_world.to_scale()[0]
                dims = sorted(round(d * 100 * sc_x, 1) for d in m.dimensions)
                if len(m.data.vertices) != src[n][0]:
                    problems.append((kind_path, "vertex count", len(m.data.vertices), "!=", src[n][0]))
                if any(abs(a - b) > 0.3 for a, b in zip(dims, src[n][1])):
                    problems.append((kind_path, "size mismatch", dims, src[n][1]))
                if not m.material_slots:
                    problems.append((kind_path, "no materials after import"))
            if kind_path.startswith("SM_") and len(ucx) != src[n][2]:
                problems.append((kind_path, "UCX count", len(ucx), "!=", src[n][2]))
            if kind_path.startswith("SK_"):
                if len(arms) != 1 or [b.name for b in arms[0].data.bones] != ["root"]:
                    problems.append((kind_path, "skeleton is not a single `root` bone"))
        else:
            kind = kind_path.split("_", 2)[2]
            frames = None
            for a in acts:
                frames = a.frame_range[1] - a.frame_range[0]
            if frames is None:
                problems.append((kind_path, "no animation after import"))
            elif abs(frames - src[(n, kind)]) > 1:
                problems.append((kind_path, "frame count", frames, "!=", src[(n, kind)]))
            if not arms or [b.name for b in arms[0].data.bones] != ["root"]:
                problems.append((kind_path, "animation skeleton is not a single `root` bone"))
        cleanup(objs, acts)

print("EXPORT round trip problems:", problems if problems else "none")
files = sorted(os.listdir(out))
print(len(files), "files,", round(sum(os.path.getsize(out + f) for f in files) / 1024), "KB total")

# ---- one .blend per weapon (static mesh + collision + skinned mesh + rig + both attack clips) ----
import sys
sys.path.insert(0, os.path.expanduser("~/Desktop/ashfall/Tools/Blender"))
import importlib, split_blends
importlib.reload(split_blends)          # Blender keeps old module versions alive between runs
split_blends.run(combined, [
    dict(target=f"{root}/Blender/Weapons/Melee/{n}.blend",
         objects=[f"SM_Weapon_{n}", f"UCX_SM_Weapon_{n}_01", f"UCX_SM_Weapon_{n}_02", f"SK_Weapon_{n}", f"Armature_{n}"],
         actions=[f"AS_{n}_AttackLight", f"AS_{n}_AttackHeavy"]) for n in NAMES])
