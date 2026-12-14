"""Creates what building needs: the meshes from Make-BuildMeshes.py, the preview material, the hammer item,
DA_BuildPiece_WoodFence, and hammer, planks and nails to pick up near the start of L_Test_Warehouse. Safe to run again.

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-BuildPieces.py -unattended -nullrhi
"""
import os
import unreal

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
EXPORT = os.path.join(ROOT, "ExternalAssets", "Export", "Building")
BUILD_DIR = "/Game/Ashfall/Building"
TOOL_DIR = "/Game/Ashfall/Items/Tools"
MATERIAL_DIR = "/Game/Ashfall/Environment/Warehouse/Materials"
MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
PLANK = "/Game/Ashfall/Items/Materials/DA_Item_Materials_WoodPlank"
NAILS = "/Game/Ashfall/Items/Materials/DA_Item_Materials_NailBundle"
SUPPLY_PREFIX = "BuildSupply_"
# players start at x = 1800 facing -X
SUPPLIES = [("Hammer", "hammer", 1, (1500.0, -330.0)), ("Planks_1", PLANK, 4, (1500.0, -250.0)),
            ("Planks_2", PLANK, 4, (1500.0, -200.0)), ("Planks_3", PLANK, 4, (1500.0, -150.0)),
            ("Nails", NAILS, 10, (1500.0, -80.0))]

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets.make_directory(BUILD_DIR)


def data_asset(name, folder, cls):
    path = "%s/%s" % (folder, name)
    if assets.does_asset_exist(path):
        return unreal.load_asset(path), path
    return tools.create_asset(name, folder, cls, unreal.DataAssetFactory()), path


def import_mesh(name, folder):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(EXPORT, name + ".fbx"))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.static_mesh_import_data.set_editor_property("combine_meshes", True)
    ui.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
    task.set_editor_property("options", ui)
    tools.import_asset_tasks([task])
    mesh = unreal.load_asset("%s/%s" % (folder, name))
    if not mesh:
        raise RuntimeError("import failed: " + name)
    for index, slot in enumerate(mesh.static_materials):
        material = unreal.load_asset("%s/%s" % (MATERIAL_DIR, slot.material_slot_name))
        if not material:
            raise RuntimeError("%s: no material %s" % (name, slot.material_slot_name))
        mesh.set_material(index, material)
    # one box around it: what bodies and bullets meet. Written directly, the editor library adds nothing in a commandlet.
    bounds = mesh.get_bounds()
    extent = bounds.box_extent
    element = unreal.KBoxElem()
    element.set_editor_property("center", bounds.origin)
    element.set_editor_property("x", extent.x * 2)
    element.set_editor_property("y", extent.y * 2)
    element.set_editor_property("z", extent.z * 2)
    geometry = unreal.KAggregateGeom()
    geometry.set_editor_property("box_elems", [element])
    setup = mesh.get_editor_property("body_setup")
    setup.set_editor_property("agg_geom", geometry)
    mesh.set_editor_property("body_setup", setup)
    mesh.modify(True)
    assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    if "Center=" not in mesh.get_editor_property("body_setup").get_editor_property("agg_geom").export_text():
        raise RuntimeError(name + ": no collision box")
    unreal.log_warning("BuildPieces: %s %.0f x %.0f x %.0f cm" % (name, extent.x * 2, extent.y * 2, extent.z * 2))
    return mesh


# ---- preview material: flat translucent colour
ghost_path = BUILD_DIR + "/M_BuildGhost"
if not assets.does_asset_exist(ghost_path):
    ghost = tools.create_asset("M_BuildGhost", BUILD_DIR, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary
    ghost.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    ghost.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    colour = lib.create_material_expression(ghost, unreal.MaterialExpressionVectorParameter, -400, 0)
    colour.set_editor_property("parameter_name", "Color")
    colour.set_editor_property("default_value", unreal.LinearColor(0.15, 0.8, 0.25, 1.0))
    lib.connect_material_property(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = lib.create_material_expression(ghost, unreal.MaterialExpressionConstant, -400, 200)
    opacity.set_editor_property("r", 0.45)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(ghost)
    assets.save_loaded_asset(ghost)

fence_mesh = import_mesh("SM_Build_WoodFence", BUILD_DIR)
hammer_mesh = import_mesh("SM_Item_Hammer", TOOL_DIR)

# ---- the hammer
hammer, hammer_path = data_asset("DA_Item_Tools_Hammer", TOOL_DIR, unreal.AshfallItemDefinition)
hammer.set_editor_property("display_name", "Hammer")
hammer.set_editor_property("short_name", "Hammer")
hammer.set_editor_property("description", "A claw hammer. Nothing gets built without one.")
hammer.set_editor_property("size", unreal.IntPoint(2, 1))
hammer.set_editor_property("weight", 0.9)
hammer.set_editor_property("base_value", 15.0)
hammer.set_editor_property("allowed_slots", [unreal.AshfallEquipSlot.PRIMARY])
tags = hammer.get_editor_property("item_tags")
tags.import_text('(GameplayTags=((TagName="Item.Tool.Hammer")))')
hammer.set_editor_property("item_tags", tags)
hammer.set_editor_property("world_mesh", hammer_mesh)
assets.save_asset(hammer_path, only_if_is_dirty=False)

# ---- the fence
plank = unreal.load_asset(PLANK)
nails = unreal.load_asset(NAILS)
if not plank or not nails:
    raise RuntimeError("missing material items")
fence, fence_path = data_asset("DA_BuildPiece_WoodFence", BUILD_DIR, unreal.AshfallBuildPieceDefinition)
fence.set_editor_property("display_name", "Wooden fence")
fence.set_editor_property("mesh", fence_mesh)
costs = []
for item, count in ((plank, 3), (nails, 1)):
    cost = unreal.AshfallBuildCost()
    cost.set_editor_property("item", item)
    cost.set_editor_property("count", count)
    costs.append(cost)
fence.set_editor_property("cost", costs)
tool = unreal.GameplayTag()
tool.import_text('(TagName="Item.Tool.Hammer")')
fence.set_editor_property("tool_tag", tool)
fence.set_editor_property("snap_points_cm", [unreal.Vector(-100, 0, 0), unreal.Vector(100, 0, 0)])
assets.save_asset(fence_path, only_if_is_dirty=False)

# ---- supplies in the test level
unreal.EditorLevelLibrary.load_level(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in actors.get_all_level_actors():
    if a.get_actor_label().startswith(SUPPLY_PREFIX):
        actors.destroy_actor(a)
for label, item_path, count, (x, y) in SUPPLIES:
    item = hammer if item_path == "hammer" else unreal.load_asset(item_path)
    pickup = actors.spawn_actor_from_class(unreal.AshfallItemPickup, unreal.Vector(x, y, 1.0), unreal.Rotator(0, 0, 90))
    pickup.set_actor_label(SUPPLY_PREFIX + label)
    stack = unreal.AshfallItemStack()
    stack.set_editor_property("item", item)
    stack.set_editor_property("count", count)
    pickup.set_editor_property("stack", stack)

# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in actors.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        actors.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log_warning("BuildPieces: done, %d supplies placed" % len(SUPPLIES))
