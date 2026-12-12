"""Places the M4f test enemies in L_Test_Warehouse (rebuilt on every run): one dummy that strikes back and one punching bag.

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-TrainingDummies.py -unattended -nullrhi
"""
import unreal

MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
LABEL_PREFIX = "Dummy_"

unreal.EditorLevelLibrary.load_level(MAP)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = sub.get_all_level_actors()
for a in actors:
    if a.get_actor_label().startswith(LABEL_PREFIX):
        sub.destroy_actor(a)
starts = [a for a in actors if isinstance(a, unreal.PlayerStart)]
if not starts:
    raise RuntimeError("no PlayerStart in " + MAP)
base = starts[0].get_actor_location()
floor_z = base.z - 88.0 + 90.0   # the dummy's origin is the capsule centre (half height 90)
# players spawn facing -X; dummies stand in front of them, the first one hits, the second one is a punching bag
placements = [("Striker", -1100, 350, True), ("Bag", -1100, -350, False)]
for name, dx, dy, attacks in placements:
    dummy = sub.spawn_actor_from_class(unreal.AshfallTrainingDummy, unreal.Vector(base.x + dx, base.y + dy, floor_z),
                                       unreal.Rotator(0, 0, 0))
    dummy.set_actor_label(LABEL_PREFIX + name)
    dummy.set_editor_property("attacks", attacks)
# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in sub.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        sub.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log("TrainingDummies placed: %d near %s" % (len(placements), base))
