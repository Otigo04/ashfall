"""Places the zombie spawners of L_Test_Warehouse (rebuilt on every run). Needs DA_Zombie_Shambler (Make-Zombies.py).

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-ZombieSpawners.py -unattended -nullrhi
"""
import unreal

MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
DEFINITION = "/Game/Ashfall/Zombies/Data/DA_Zombie_Shambler"
LABEL_PREFIX = "ZombieSpawner_"
# label, location (players start at x = 1800 facing -X), number of zombies, spawn radius, activation distance
SPAWNERS = [("Back", (-1900.0, 0.0, 20.0), 4, 600.0, 2500.0)]

unreal.EditorLevelLibrary.load_level(MAP)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in sub.get_all_level_actors():
    if a.get_actor_label().startswith(LABEL_PREFIX):
        sub.destroy_actor(a)

definition = unreal.load_asset(DEFINITION)
if not definition:
    raise RuntimeError("missing " + DEFINITION)
for label, location, count, radius, activation in SPAWNERS:
    spawner = sub.spawn_actor_from_class(unreal.AshfallZombieSpawner, unreal.Vector(*location), unreal.Rotator(0, 0, 0))
    spawner.set_actor_label(LABEL_PREFIX + label)
    entry = unreal.AshfallZombieSpawnEntry()
    entry.set_editor_property("definition", definition)
    spawner.set_editor_property("spawns", [entry])
    spawner.set_editor_property("count", count)
    spawner.set_editor_property("spawn_radius_cm", radius)
    spawner.set_editor_property("activation_distance_cm", activation)

# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in sub.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        sub.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log_warning("Zombie spawners placed: %d" % len(SPAWNERS))
