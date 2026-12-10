"""Sets up a preview of every item that opens (run right after build_items.py, before export_items.py):
one demo clip per lid / cap (open, hold, close), a camera that cuts from item to item, floor and light.
The scene is saved as a scratch file; render it in the background (see the printed command) to get an MP4.
Nothing here goes into the repo."""
import os, json, math
import bpy

O = bpy.data.objects
sc = bpy.context.scene
FPS = 30
sc.render.fps = FPS

# order, camera centre offset (cm, relative to the item origin) and distance (m)
SHOTS = [("FirstAidKit", (13, 0, 4), 1.10), ("Ammo556", (8, 0, 2), 0.78), ("CannedBeans", (0, 0, 7), 0.58),
         ("CannedFish", (3, 0, 2), 0.46), ("WaterBottle", (3, 0, 11), 0.72), ("Canteen", (3, 0, 11), 0.72),
         ("Painkillers", (2, 0, 7), 0.45), ("Antibiotics", (2, 0, 7), 0.45), ("Flashlight", (-2, 0, 3), 0.68),
         ("Lighter", (0, 0, 3), 0.32)]
HOLD_OPEN, HOLD_END = 0.9, 0.5

for o in list(O):
    if o.name.startswith("PREVIEW_"):
        bpy.data.objects.remove(o, do_unlink=True)
for a in list(bpy.data.actions):
    if a.name.endswith("_Demo") or a.name.startswith("PREVIEW_"):
        bpy.data.actions.remove(a)

shot_names = {s[0] for s in SHOTS}
for o in O:                                               # only the items that open are rendered
    n = o.name[len("SM_Item_"):] if o.name.startswith("SM_Item_") else ""
    base = n.split("_")[0] if n else ""
    if o.name.startswith(("SM_Item_", "UCX_")):
        o.hide_render = base not in shot_names

start = 0
cam_keys = []
for k, (item, off, dist) in enumerate(SHOTS):
    layout = O[f"LAYOUT_{item}"]
    layout.location = (k * 1.5, 0, 0)
    for lid in [o for o in O if o.name.startswith(f"SM_Item_{item}_") and "motion" in o]:
        motion = json.loads(lid["motion"])
        rest = list(lid["rest_location"])
        end = motion["seconds"]
        act = bpy.data.actions.new(f"AN_{item}_{lid.name.split('_')[-1]}_Demo")
        act.use_fake_user = True
        lid.animation_data_create()
        lid.animation_data.action = act
        lid.rotation_mode = motion["mode"]
        keys = [(start + round(t * FPS), d, r) for t, d, r in motion["keys"]]
        t_close = start + round(end * FPS) + round(HOLD_OPEN * FPS)
        keys += [(t_close + round((end - t) * FPS), d, r) for t, d, r in motion["keys"]]
        for f, d, r in sorted(keys, key=lambda x: x[0]):
            lid.location = [rest[i] + d[i] * 0.01 for i in range(3)]
            lid.rotation_euler = [math.radians(a) for a in r]
            lid.keyframe_insert("location", frame=f)
            lid.keyframe_insert("rotation_euler", frame=f)
        seg_end = t_close + round(end * FPS) + round(HOLD_END * FPS)
    cam_keys.append((start, (k * 1.5 + off[0] / 100, off[1] / 100, off[2] / 100), dist))
    start = seg_end
sc.frame_start, sc.frame_end = 0, start

# stage: floor, sun, world
bpy.ops.mesh.primitive_plane_add(size=30, location=(7, 0, -0.0005))
floor = bpy.context.active_object; floor.name = "PREVIEW_Floor"
mat = bpy.data.materials.get("PREVIEW_FloorMat") or bpy.data.materials.new("PREVIEW_FloorMat"); mat.use_nodes = True
next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.17, 0.18, 0.19, 1)
floor.data.materials.clear(); floor.data.materials.append(mat)
sun = bpy.data.objects.new("PREVIEW_Sun", bpy.data.lights.new("PREVIEW_Sun", "SUN")); sun.data.energy = 3.0
sun.rotation_euler = (math.radians(50), math.radians(8), math.radians(35)); sc.collection.objects.link(sun)
w = bpy.data.worlds.new("PREVIEW_World"); w.use_nodes = True
w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.35, 0.36, 0.38, 1)
sc.world = w

# camera: a target empty jumps between the items (constant interpolation), the camera hangs on it at a fixed angle
target = bpy.data.objects.new("PREVIEW_Target", None); sc.collection.objects.link(target)
cam = bpy.data.objects.new("PREVIEW_Cam", bpy.data.cameras.new("PREVIEW_Cam")); sc.collection.objects.link(cam)
cam.data.lens = 50
el = math.radians(30)
cam.parent = target
cam.rotation_euler = (math.radians(90) - el, 0, 0)
target.animation_data_create()
target.animation_data.action = bpy.data.actions.new("PREVIEW_CamPath")
for f, loc, dist in cam_keys:
    target.location = loc
    target.keyframe_insert("location", frame=f)
    cam.location = (0, -dist * math.cos(el), dist * math.sin(el))
    cam.keyframe_insert("location", frame=f)
for ob in (target, cam):
    for fc in ob.animation_data.action.fcurves:
        for kp in fc.keyframe_points:
            kp.interpolation = "CONSTANT"
if not cam.animation_data or not cam.animation_data.action:
    pass
sc.camera = cam

# render settings
sc.render.resolution_x, sc.render.resolution_y = 1280, 720
for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
    try:
        sc.render.engine = eng
        break
    except TypeError:
        continue
sc.eevee.taa_render_samples = 16
out = os.path.expanduser("~/Desktop/Ashfall_Loot_Items_Oeffnen.mp4")
sc.render.filepath = out
sc.render.image_settings.file_format = "FFMPEG"
sc.render.ffmpeg.format = "MPEG4"
sc.render.ffmpeg.codec = "H264"
sc.render.ffmpeg.constant_rate_factor = "MEDIUM"

scratch = os.path.join(bpy.app.tempdir, "_items_preview.blend")
bpy.ops.wm.save_as_mainfile(filepath=scratch, copy=True)
print("frames", sc.frame_end, "=", round(sc.frame_end / FPS, 1), "s | order:", [s[0] for s in SHOTS])
print("scratch:", scratch)
print("output:", out)
