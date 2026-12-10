"""Rigs the 9 melee weapons (one `root` bone at the grip) and keys two attacks per weapon:
AS_<Weapon>_AttackLight and AS_<Weapon>_AttackHeavy, 60 fps. Run after build_melee.py.

Motion is weapon space (+X tip, +Z edge, +Y left). The root bone axes equal the world axes, so
location is metres along X/Y/Z and rotation is roll (X), pitch (Y, positive = tip down) and yaw (Z, positive = tip to the left).
Hands follow the weapon in code; these clips only move the weapon itself.
"""
import bpy
from math import radians

FPS = 60
O = bpy.data.objects
scene = bpy.context.scene
scene.render.fps = FPS

# time fraction, location (m), rotation (deg: roll, pitch, yaw)
TEMPLATES = {
    "slash": [(0.00, (0, 0, 0), (0, 0, 0)),
              (0.28, (-0.10, -0.18, 0.06), (-25, -8, -45)),
              (0.36, (-0.12, -0.20, 0.08), (-28, -10, -50)),
              (0.50, (0.12, 0.02, -0.01), (5, 14, 2)),
              (0.60, (0.20, 0.19, -0.06), (14, 24, 52)),
              (0.72, (0.16, 0.22, -0.08), (18, 26, 60)),
              (1.00, (0, 0, 0), (0, 0, 0))],
    "overhead": [(0.00, (0, 0, 0), (0, 0, 0)),
                 (0.32, (-0.14, 0, 0.32), (0, -68, 0)),
                 (0.44, (-0.16, 0, 0.36), (0, -78, 0)),
                 (0.54, (0.20, 0, -0.08), (0, 38, 0)),
                 (0.58, (0.26, 0, -0.16), (0, 52, 0)),
                 (0.70, (0.22, 0, -0.14), (0, 48, 0)),
                 (1.00, (0, 0, 0), (0, 0, 0))],
    "thrust": [(0.00, (0, 0, 0), (0, 0, 0)),
               (0.26, (-0.16, -0.05, 0), (-5, -3, -8)),
               (0.40, (-0.19, -0.06, 0), (-6, -3, -9)),
               (0.52, (0.20, 0, 0), (0, 0, 0)),
               (0.62, (0.36, 0, 0.01), (0, 0, 2)),
               (0.76, (0.26, 0, 0), (0, 0, 0)),
               (1.00, (0, 0, 0), (0, 0, 0))],
    "sweep": [(0.00, (0, 0, 0), (0, 0, 0)),
              (0.32, (-0.12, -0.26, 0.02), (-10, -3, -70)),
              (0.42, (-0.14, -0.28, 0.03), (-12, -3, -76)),
              (0.60, (0.12, 0, 0), (0, 2, 0)),
              (0.70, (0.14, 0.26, -0.02), (8, 4, 72)),
              (0.80, (0.10, 0.30, -0.03), (10, 4, 80)),
              (1.00, (0, 0, 0), (0, 0, 0))],
    "chop": [(0.00, (0, 0, 0), (0, 0, 0)),
             (0.32, (-0.12, -0.14, 0.28), (-30, -60, -25)),
             (0.44, (-0.14, -0.16, 0.32), (-32, -70, -28)),
             (0.56, (0.18, 0.08, -0.08), (10, 36, 18)),
             (0.60, (0.24, 0.12, -0.14), (14, 50, 28)),
             (0.72, (0.20, 0.10, -0.12), (14, 46, 26)),
             (1.00, (0, 0, 0), (0, 0, 0))],
}
# fraction of the clip in which the weapon can hurt (strike phase)
HIT_WINDOW = {"slash": (0.42, 0.62), "overhead": (0.50, 0.62), "thrust": (0.46, 0.66),
              "sweep": (0.52, 0.78), "chop": (0.50, 0.64)}

# weapon: (light, heavy, seconds light, seconds heavy, location amplitude, rotation amplitude)
PLAN = {
    "FireAxe":      ("slash", "overhead", 0.75, 1.20, 1.00, 1.00),
    "Crowbar":      ("slash", "overhead", 0.60, 1.00, 0.90, 1.00),
    "BaseballBat":  ("slash", "sweep",    0.60, 1.00, 1.00, 1.00),
    "NailedBat":    ("slash", "sweep",    0.65, 1.05, 1.00, 1.00),
    "Machete":      ("slash", "chop",     0.55, 0.90, 0.85, 1.00),
    "Sledgehammer": ("slash", "overhead", 0.90, 1.50, 1.00, 0.90),
    "CombatKnife":  ("slash", "thrust",   0.55, 0.80, 0.55, 0.70),
    "PipeWrench":   ("slash", "overhead", 0.65, 1.05, 0.90, 1.00),
    "Spear":        ("thrust", "sweep",   0.70, 1.05, 1.00, 0.80),
}

if bpy.context.object and bpy.context.object.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
for old in list(bpy.data.actions):
    if old.name.startswith("AS_"):
        bpy.data.actions.remove(old)
for name in list(O.keys()):
    if name.startswith(("Armature_", "SK_Weapon_")):
        bpy.data.objects.remove(O[name], do_unlink=True)
coll = bpy.data.collections["Melee"]

report = []
for wname, (light, heavy, d_light, d_heavy, a_loc, a_rot) in PLAN.items():
    sm = O[f"SM_Weapon_{wname}"]

    # --- skinned copy + armature (single bone `root` at the grip = origin) ---
    ad = bpy.data.armatures.new(f"Armature_{wname}")
    arm = bpy.data.objects.new(f"Armature_{wname}", ad)
    coll.objects.link(arm)
    arm.location = sm.location
    for o in scene.objects:
        o.select_set(False)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    eb = ad.edit_bones.new("root")
    eb.head, eb.tail = (0, 0, 0), (0, 0.03, 0)
    bpy.ops.object.mode_set(mode="OBJECT")

    sk = sm.copy()
    sk.data = sm.data.copy()
    sk.name = sk.data.name = f"SK_Weapon_{wname}"
    coll.objects.link(sk)
    vg = sk.vertex_groups.new(name="root")
    vg.add(list(range(len(sk.data.vertices))), 1.0, "REPLACE")
    sk.parent = arm
    sk.location = (0, 0, 0)
    sk.matrix_parent_inverse.identity()
    mod = sk.modifiers.new("Armature", "ARMATURE")
    mod.object = arm

    # --- actions ---
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    pb = arm.pose.bones["root"]
    pb.rotation_mode = "XYZ"
    if arm.animation_data is None:
        arm.animation_data_create()
    for kind, tname, seconds in (("AttackLight", light, d_light), ("AttackHeavy", heavy, d_heavy)):
        act = bpy.data.actions.new(f"AS_{wname}_{kind}")
        act.use_fake_user = True
        arm.animation_data.action = act
        last = round(seconds * FPS)
        for t, loc, rot in TEMPLATES[tname]:
            frame = round(t * last)
            pb.location = [c * a_loc for c in loc]
            pb.rotation_euler = [radians(c * a_rot) for c in rot]
            pb.keyframe_insert("location", frame=frame)
            pb.keyframe_insert("rotation_euler", frame=frame)
        act.frame_range = (0, last)
        h0, h1 = HIT_WINDOW[tname]
        report.append((act.name, tname, last, round(h0 * seconds, 2), round(h1 * seconds, 2)))
    pb.location = (0, 0, 0)
    pb.rotation_euler = (0, 0, 0)
    arm.animation_data.action = None
    bpy.ops.object.mode_set(mode="OBJECT")
    sk.hide_set(True)

# --- validation: clips start and end at rest, six curves, believable peak speeds ---
import math
MAX_SPEED, MAX_SPIN = 9.0, 2000.0          # m/s and deg/s
problems, peaks = [], []
for act in bpy.data.actions:
    if not act.name.startswith("AS_"):
        continue
    if len(act.fcurves) != 6:
        problems.append((act.name, "expected 6 curves, got", len(act.fcurves)))
    loc = {fc.array_index: fc for fc in act.fcurves if fc.data_path.endswith("location")}
    rot = {fc.array_index: fc for fc in act.fcurves if fc.data_path.endswith("rotation_euler")}
    for fc in act.fcurves:
        a0, a1 = fc.keyframe_points[0], fc.keyframe_points[-1]
        if abs(a0.co[1]) > 1e-6 or abs(a1.co[1]) > 1e-6:
            problems.append((act.name, fc.data_path, fc.array_index, "does not start/end at rest"))
        if any(b.co[0] <= a.co[0] for a, b in zip(fc.keyframe_points, fc.keyframe_points[1:])):
            problems.append((act.name, fc.data_path, "keys not increasing"))
    vmax = smax = 0.0
    for f in range(1, int(act.frame_range[1]) + 1):
        p0 = [loc[i].evaluate(f - 1) for i in range(3)]; p1 = [loc[i].evaluate(f) for i in range(3)]
        r0 = [math.degrees(rot[i].evaluate(f - 1)) for i in range(3)]; r1 = [math.degrees(rot[i].evaluate(f)) for i in range(3)]
        vmax = max(vmax, math.dist(p0, p1) * FPS)
        smax = max(smax, max(abs(x - y) for x, y in zip(r0, r1)) * FPS)
    peaks.append((act.name, vmax, smax))
    if vmax > MAX_SPEED:
        problems.append((act.name, f"peak speed {vmax:.1f} m/s > {MAX_SPEED}"))
    if smax > MAX_SPIN:
        problems.append((act.name, f"peak rotation {smax:.0f} deg/s > {MAX_SPIN:.0f}"))
print("ANIMATION problems:", problems if problems else "none")
print(f"{'clip':34s} {'type':9s} {'frames':>6s} {'hit window (s)':>15s} {'peak m/s':>9s} {'peak deg/s':>10s}")
pk = {n: (v, sp) for n, v, sp in peaks}
for name, tname, frames, h0, h1 in report:
    print(f"{name:34s} {tname:9s} {frames:6d} {h0:6.2f} - {h1:5.2f} {pk[name][0]:9.1f} {pk[name][1]:10.0f}")
