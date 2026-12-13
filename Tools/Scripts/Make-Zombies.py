"""Creates DA_Zombie_Shambler and its skin material. The level gets its zombies from Make-ZombiePopulation.py.

The body parts are copied from the Raider so the zombie has the same modular look; the skin material turns them grey.
Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-Zombies.py -unattended -nullrhi
"""
import unreal

DATA_DIR = "/Game/Ashfall/Zombies/Data"
DEF_NAME = "DA_Zombie_Shambler"
SKIN_NAME = "MI_Zombie_Skin"
RAIDER = "/Game/Ashfall/Survivors/Bandit/Raider/DA_Enemy_Raider"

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
unreal.log_warning("Zombie definition written: %s" % def_path)
