"""Gives L_Test_Warehouse its zombies: one AAshfallZombiePopulation over the whole hall (rebuilt on every run). Zombies
placed by hand under the label prefix "Zombie_" and older spawners are removed. Needs DA_Zombie_Shambler (Make-Zombies.py).

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-ZombiePopulation.py -unattended -nullrhi
"""
import unreal

MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
DEFINITION = "/Game/Ashfall/Zombies/Data/DA_Zombie_Shambler"
REMOVE_PREFIXES = ("Zombie_", "ZombieSpawner_", "ZombiePopulation_")
# label, centre, half size of the area (the hall is 48 x 30 m, players start at x = 1800), fewest and most zombies
AREAS = [("ZombiePopulation_Hall", (0.0, 0.0, 20.0), (2350.0, 1450.0, 150.0), 6, 12)]

unreal.EditorLevelLibrary.load_level(MAP)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in sub.get_all_level_actors():
    if a.get_actor_label().startswith(REMOVE_PREFIXES):
        sub.destroy_actor(a)

definition = unreal.load_asset(DEFINITION)
if not definition:
    raise RuntimeError("missing " + DEFINITION)
for label, location, extent, fewest, most in AREAS:
    area = sub.spawn_actor_from_class(unreal.AshfallZombiePopulation, unreal.Vector(*location), unreal.Rotator(0, 0, 0))
    area.set_actor_label(label)
    entry = unreal.AshfallZombieMixEntry()
    entry.set_editor_property("definition", definition)
    area.set_editor_property("mix", [entry])
    area.set_editor_property("area_half_extent_cm", unreal.Vector(*extent))
    area.set_editor_property("min_zombies", fewest)
    area.set_editor_property("max_zombies", most)

# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in sub.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        sub.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log_warning("Zombie areas placed: %d" % len(AREAS))
