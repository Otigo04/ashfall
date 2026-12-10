"""Splits a combined .blend into one .blend per model.

Rule: one asset = one .blend file (ExternalAssets/Blender/<Feature>/...). The build scripts create all models of a set in
one scene, save it as a scratch file and then call run(); every job re-opens the scratch file, keeps only the objects
(and actions) of one model, resets preview offsets and saves the result under its final name.

Usage (inside Blender):
    import split_blends
    split_blends.run(scratch_path, [
        dict(target=".../SM_Item_Ammo556.blend", objects=["SM_Item_Ammo556", "UCX_SM_Item_Ammo556_01"]),
        dict(target=".../FireAxe.blend", objects=[...], actions=["AS_FireAxe_AttackLight"], unparent=["SM_M4_RedDot"]),
        dict(target=".../Kit.blend", objects=[...], reset_location=False),   # keep the assembled positions (lids)
    ])
The session ends in the last split file; run it as the final step of a script.
"""
import os
import bpy
from mathutils import Matrix


def _prune(keep_objects, keep_actions, unparent, reset_location=True):
    O = bpy.data.objects
    missing = [n for n in keep_objects if n not in O]
    if missing:
        raise RuntimeError(f"objects not found in combined file: {missing}")
    for name in unparent:                                   # attachments built in gun space: back to their own origin
        if name in O:
            O[name].parent = None
            O[name].matrix_world = Matrix.Identity(4)
    # layout parents (preview empties) are not part of the model: put them at the origin and detach the kept objects
    view_layer = bpy.context.scene.view_layers[0]
    for name in keep_objects:
        p = O[name].parent
        if p is not None and p.name not in keep_objects:
            p.location, p.rotation_euler, p.scale = (0, 0, 0), (0, 0, 0), (1, 1, 1)
    view_layer.update()
    for name in keep_objects:
        o = O[name]
        if o.parent is not None and o.parent.name not in keep_objects:
            mw = o.matrix_world.copy()
            o.parent = None
            o.matrix_world = mw
    for o in list(O):
        if o.name not in keep_objects:
            O.remove(o, do_unlink=True)
    for o in O:                                             # visible, no active animation
        o.hide_set(False)
        o.hide_viewport = False
        if reset_location and o.parent is None:             # preview offsets baked into object locations
            o.location = (0, 0, 0)
        if o.animation_data:
            o.animation_data.action = None
    for coll in list(bpy.data.collections):
        if not coll.objects and not coll.children:
            bpy.data.collections.remove(coll)
    for act in list(bpy.data.actions):
        if act.name not in keep_actions:
            bpy.data.actions.remove(act)
    for block in (bpy.data.meshes, bpy.data.armatures, bpy.data.materials, bpy.data.images):
        for item in list(block):
            if item.users == 0:
                block.remove(item)


def run(combined, jobs):
    problems = []
    for job in jobs:
        bpy.ops.wm.open_mainfile(filepath=combined)
        _prune(set(job["objects"]), set(job.get("actions", [])), job.get("unparent", []), job.get("reset_location", True))
        os.makedirs(os.path.dirname(job["target"]), exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=job["target"])
        # verify what was written
        n_obj = len(bpy.data.objects)
        if n_obj != len(job["objects"]):
            problems.append((job["target"], "object count", n_obj, "!=", len(job["objects"])))
    print("SPLIT problems:", problems if problems else "none")
    return problems
