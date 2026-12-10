"""Keys AS_M4_Fire / FireLast / Reload / ReloadEmpty on M4_Armature (run after build_m4.py)."""
import bpy
from math import radians

arm = bpy.data.objects["M4_Armature"]
scene = bpy.context.scene
scene.render.fps = 60
FPS = 60

if bpy.context.object and bpy.context.object.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
if arm.animation_data:
    arm.animation_data.action = None
for old in list(bpy.data.actions):
    if old.name.startswith("AS_M4_"):
        bpy.data.actions.remove(old)
bpy.ops.object.select_all(action="DESELECT")
arm.select_set(True); bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="POSE")
ANIM_BONES = ("root", "bolt", "charging_handle", "magazine", "trigger")
for n in ANIM_BONES:
    arm.pose.bones[n].rotation_mode = "XYZ"

# tuning numbers (metres / radians). Bone axes = world axes: +X muzzle, +Z up.
BOLT_BACK = -0.040            # bolt carrier travel to the rear (stays inside the port window)
CHARGE_PULL = -0.04           # charging handle pull (DA ChargePull = 4 cm)
TRIGGER_PULL = 0.35           # positive = blade tip moves rearwards
MAG_DROP = (0.048, 0.0, -0.21)      # DA MagDropOffset  (cm: 4.8, 0, -21.0)
MAG_HAND = (0.024, 0.0, -0.105)     # DA MagHandoverOffset (cm: 2.4, 0, -10.5)
MAG_TILT_DROP, MAG_TILT_HAND = -0.20, -0.10   # rotate about Y: negative = bottom swings forward
F = lambda t: int(round(t * FPS))   # seconds -> frame


def reset_pose():
    for p in arm.pose.bones:
        p.location = (0, 0, 0); p.rotation_euler = (0, 0, 0); p.scale = (1, 1, 1)


def new_action(name, last):
    reset_pose()
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    if arm.animation_data is None:
        arm.animation_data_create()
    arm.animation_data.action = act
    act.frame_range = (0, last)
    return act


def key(bone, frame, loc=None, rot=None, scl=None):
    p = arm.pose.bones[bone]
    if loc is not None: p.location = loc
    if rot is not None: p.rotation_euler = rot
    if scl is not None: p.scale = (scl, scl, scl)
    for path in ("location", "rotation_euler", "scale"):
        p.keyframe_insert(path, frame=frame)


def hold_const(act, bone, path, frames):
    """Constant interpolation from these keys on (pops/hiding the magazine)."""
    for fc in act.fcurves:
        if fc.data_path == f'pose.bones["{bone}"].{path}':
            for kp in fc.keyframe_points:
                if int(round(kp.co[0])) in frames:
                    kp.interpolation = "CONSTANT"


def bookend(act, last, skip=()):
    """Rest key on every animated bone at the first and last frame (clean loops for UE)."""
    for n in ANIM_BONES:
        if n in skip: continue
        key(n, 0); key(n, last)


def mag_swap(act):
    """Mag out, drop, fresh mag in (timing = code defaults: 0.27 / 0.46 / 0.99 / 1.12 s)."""
    key("magazine", F(0.27), (0, 0, 0), (0, 0, 0), 1.0)
    key("magazine", F(0.46), MAG_DROP, (0, MAG_TILT_DROP, 0), 1.0)      # let go
    key("magazine", F(0.46) + 1, MAG_DROP, (0, MAG_TILT_DROP, 0), 0.0001)  # hidden while it falls / is fetched
    key("magazine", F(0.99) - 1, MAG_HAND, (0, MAG_TILT_HAND, 0), 0.0001)
    key("magazine", F(0.99), MAG_HAND, (0, MAG_TILT_HAND, 0), 1.0)      # fresh mag arrives in the hand
    key("magazine", F(1.12), (0, 0, 0), (0, 0, 0), 1.0)                 # seated
    hold_const(act, "magazine", "scale", {F(0.46), F(0.46) + 1, F(0.99) - 1})


def trigger_pull(start):
    key("trigger", start, rot=(0, 0, 0))
    key("trigger", start + 2, rot=(0, TRIGGER_PULL, 0))
    key("trigger", start + 8, rot=(0, TRIGGER_PULL, 0))
    key("trigger", start + 11, rot=(0, 0, 0))


# ---------------- AS_M4_Fire (12 frames = 0.2 s) ----------------
last = 12
a = new_action("AS_M4_Fire", last); bookend(a, last)
trigger_pull(0)
key("bolt", 3, loc=(0, 0, 0)); key("bolt", 5, loc=(BOLT_BACK, 0, 0)); key("bolt", 8, loc=(0, 0, 0))

# ---------------- AS_M4_FireLast: bolt stays locked to the rear ----------------
last = 12
a = new_action("AS_M4_FireLast", last); bookend(a, last, skip=("bolt",))
trigger_pull(0)
key("bolt", 0, loc=(0, 0, 0)); key("bolt", 3, loc=(0, 0, 0))
key("bolt", 5, loc=(BOLT_BACK, 0, 0)); key("bolt", last, loc=(BOLT_BACK, 0, 0))

# ---------------- AS_M4_Reload (120 frames = 2.0 s), bolt closed ----------------
last = F(2.0)
a = new_action("AS_M4_Reload", last); bookend(a, last)
mag_swap(a)

# ---------------- AS_M4_ReloadEmpty: bolt starts locked back, charging handle chambers a round ----------------
a = new_action("AS_M4_ReloadEmpty", last); bookend(a, last, skip=("bolt",))
mag_swap(a)
key("bolt", 0, loc=(BOLT_BACK, 0, 0)); key("bolt", F(1.4), loc=(BOLT_BACK, 0, 0))
key("bolt", F(1.45), loc=(0, 0, 0)); key("bolt", last, loc=(0, 0, 0))
key("charging_handle", F(1.3), loc=(0, 0, 0))
key("charging_handle", F(1.4), loc=(CHARGE_PULL, 0, 0))
key("charging_handle", F(1.45), loc=(0, 0, 0))

reset_pose()
arm.animation_data.action = None
bpy.ops.object.mode_set(mode="OBJECT")
for act in bpy.data.actions:
    if act.name.startswith("AS_M4_"):
        n = sum(len(fc.keyframe_points) for fc in act.fcurves)
        print(act.name, "frames", tuple(act.frame_range), "curves", len(act.fcurves), "keys", n)
