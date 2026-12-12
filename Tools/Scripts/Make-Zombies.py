"""Creates DA_Zombie_Shambler (+ skin material) and places three zombies in L_Test_Warehouse (rebuilt on every run).

The body parts are copied from the Raider so the zombie has the same modular look; the skin material turns them grey.
Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-Zombies.py -unattended -nullrhi
"""
import unreal

MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
DATA_DIR = "/Game/Ashfall/Zombies/Data"
DEF_NAME = "DA_Zombie_Shambler"
SKIN_NAME = "MI_Zombie_Skin"
RAIDER = "/Game/Ashfall/Survivors/Bandit/Raider/DA_Enemy_Raider"
LABEL_PREFIX = "Zombie_"

unreal.EditorAssetLibrary.make_directory(DATA_DIR)
tools = unreal.AssetToolsHelpers.get_asset_tools()

# ---- skin: flat grey-green material instance on the engine's basic shape material
skin_path = "%s/%s" % (DATA_DIR, SKIN_NAME)
if unreal.EditorAssetLibrary.does_asset_exist(skin_path):
    skin = unreal.load_asset(skin_path)
else:
    skin = tools.create_asset(SKIN_NAME, DATA_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
parent = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
skin.set_editor_property("parent", parent)
unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(skin, "Color", unreal.LinearColor(0.16, 0.2, 0.15, 1.0))
unreal.EditorAssetLibrary.save_asset(skin_path)

# ---- definition
def_path = "%s/%s" % (DATA_DIR, DEF_NAME)
if unreal.EditorAssetLibrary.does_asset_exist(def_path):
    definition = unreal.load_asset(def_path)
else:
    definition = tools.create_asset(DEF_NAME, DATA_DIR, unreal.AshfallZombieDefinition, unreal.DataAssetFactory())
raider = unreal.load_asset(RAIDER)
definition.set_editor_property("display_name", "Shambler")
definition.set_editor_property("parts", raider.get_editor_property("parts"))
definition.set_editor_property("body_material", skin)
definition.set_editor_property("max_health", 100.0)
definition.set_editor_property("walk_speed", 90.0)
definition.set_editor_property("chase_speed", 220.0)
unreal.EditorAssetLibrary.save_asset(def_path)

# ---- zombies in the level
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
floor_z = base.z - 88.0 + 90.0   # capsule half height 90
# players spawn facing -X; the zombies stand 22 m in front of them, behind the training dummies (outside their 15 m sight, inside the 35 m range of a gunshot)
for i, dy in enumerate([-250, 0, 250]):
    z = sub.spawn_actor_from_class(unreal.AshfallZombieCharacter, unreal.Vector(base.x - 2200, base.y + dy, floor_z), unreal.Rotator(0, 0, 0))
    z.set_actor_label("%s%d" % (LABEL_PREFIX, i + 1))
    z.set_editor_property("definition", definition)
# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in sub.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        sub.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log_warning("Zombies placed: 3 near %s" % base)
