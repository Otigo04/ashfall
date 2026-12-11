"""Imports the Blender-built crowbar and creates DA_Item_Crowbar (first melee weapon, M4d).

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-Crowbar.py -unattended -nullrhi

Source mesh: ExternalAssets/Export/Weapons/Melee/SM_Weapon_Crowbar.fbx (see docs/assets/MELEE_WEAPONS.md).
Placeholder look: the FBX materials are kept as they come (no palette yet). Safe to run again.
"""
import os
import unreal

MESH_DIR = "/Game/Ashfall/Weapons/Melee/Crowbar"
ITEM_DIR = "/Game/Ashfall/Items/Melee"
ITEM_NAME = "DA_Item_Crowbar"
FBX = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                                    "ExternalAssets", "Export", "Weapons", "Melee", "SM_Weapon_Crowbar.fbx"))


def tag(name):
    t = unreal.GameplayTag()
    t.set_editor_property("tag_name", name)
    return t


unreal.EditorAssetLibrary.make_directory(MESH_DIR)
unreal.EditorAssetLibrary.make_directory(ITEM_DIR)

mesh_path = MESH_DIR + "/SM_Weapon_Crowbar"
if not unreal.EditorAssetLibrary.does_asset_exist(mesh_path):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", FBX)
    task.set_editor_property("destination_path", MESH_DIR)
    task.set_editor_property("destination_name", "SM_Weapon_Crowbar")
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("replace_existing", True)
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("import_materials", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_animations", False)
    opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
    task.set_editor_property("options", opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
mesh = unreal.load_asset(mesh_path)
if not mesh:
    raise RuntimeError("crowbar mesh import failed: " + FBX)

item_path = "%s/%s" % (ITEM_DIR, ITEM_NAME)
if unreal.EditorAssetLibrary.does_asset_exist(item_path):
    item = unreal.load_asset(item_path)
else:
    item = unreal.AssetToolsHelpers.get_asset_tools().create_asset(ITEM_NAME, ITEM_DIR, unreal.AshfallItemDefinition, unreal.DataAssetFactory())

item.set_editor_property("display_name", "Crowbar")
item.set_editor_property("short_name", "Crowbar")
item.set_editor_property("description", "Heavy, slow and loud enough to be heard. Good against whatever is at the door.")
item.set_editor_property("size", unreal.IntPoint(1, 4))
item.set_editor_property("weight", 2.5)
item.set_editor_property("allowed_slots", [unreal.AshfallEquipSlot.PRIMARY])
tags = item.get_editor_property("item_tags")
tags.import_text('(GameplayTags=((TagName="Item.Weapon.Melee")))')
item.set_editor_property("item_tags", tags)
item.set_editor_property("world_mesh", mesh)

stats = unreal.AshfallMeleeStats()
stats.set_editor_property("enabled", True)
stats.set_editor_property("damage", 40.0)
stats.set_editor_property("range_cm", 150.0)
stats.set_editor_property("radius_cm", 40.0)
stats.set_editor_property("windup_seconds", 0.45)
stats.set_editor_property("recover_seconds", 0.75)
stats.set_editor_property("stamina_cost", 14.0)
stats.set_editor_property("stagger_seconds", 1.0)
stats.set_editor_property("knockback_speed", 250.0)
item.set_editor_property("melee", stats)
unreal.EditorAssetLibrary.save_asset(item_path, only_if_is_dirty=False)

back = unreal.load_asset(item_path)
unreal.log("Crowbar: slots=%s melee=%s mesh=%s bounds=%s" % (
    [str(s) for s in back.get_editor_property("allowed_slots")],
    back.get_editor_property("melee").get_editor_property("enabled"),
    back.get_editor_property("world_mesh").get_name(),
    back.get_editor_property("world_mesh").get_bounds().box_extent))
