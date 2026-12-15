"""M6e: imports the chest and workbench meshes of Make-BuildMeshes.py and creates DA_BuildPiece_StorageChest and _Workbench.
Safe to run again. Does not touch any level.

Run headless (editor closed, after a C++ build), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-BaseKit.py -unattended -nullrhi

The pieces still have to be listed in Config/DefaultGame.ini ([/Script/Ashfall.AshfallBuildSettings] +Pieces=...).
"""
import os
import unreal

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
EXPORT = os.path.join(ROOT, "ExternalAssets", "Export", "Building")
BUILD_DIR = "/Game/Ashfall/Building"
MATERIAL_DIR = "/Game/Ashfall/Environment/Warehouse/Materials"
PLANK = "/Game/Ashfall/Items/Materials/DA_Item_Materials_WoodPlank"
NAILS = "/Game/Ashfall/Items/Materials/DA_Item_Materials_NailBundle"

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def data_asset(name, folder, cls):
    path = "%s/%s" % (folder, name)
    if assets.does_asset_exist(path):
        return unreal.load_asset(path), path
    return tools.create_asset(name, folder, cls, unreal.DataAssetFactory()), path


def import_mesh(name, folder, boxes=None):
    """boxes: (centre x, y, z, size x, y, z) in cm, in mesh space; None = one box around the whole mesh."""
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
    # What bodies and bullets meet: boxes. Written directly: the editor library adds nothing in a commandlet, and a commandlet
    # does not import the UCX_ shapes of the FBX either.
    bounds = mesh.get_bounds()
    if boxes is None:
        boxes = [(bounds.origin.x, bounds.origin.y, bounds.origin.z, bounds.box_extent.x * 2, bounds.box_extent.y * 2, bounds.box_extent.z * 2)]
    elements = []
    for cx, cy, cz, sx, sy, sz in boxes:
        element = unreal.KBoxElem()
        element.set_editor_property("center", unreal.Vector(cx, cy, cz))
        element.set_editor_property("x", sx)
        element.set_editor_property("y", sy)
        element.set_editor_property("z", sz)
        elements.append(element)
    geometry = unreal.KAggregateGeom()
    geometry.set_editor_property("box_elems", elements)
    setup = mesh.get_editor_property("body_setup")
    setup.set_editor_property("agg_geom", geometry)
    mesh.set_editor_property("body_setup", setup)
    mesh.modify(True)
    assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    if len(mesh.get_editor_property("body_setup").get_editor_property("agg_geom").get_editor_property("box_elems")) != len(elements):
        raise RuntimeError(name + ": collision boxes not set")
    unreal.log_warning("BuildKit: %s %.0f x %.0f x %.0f cm, %d collision boxes" % (
        name, bounds.box_extent.x * 2, bounds.box_extent.y * 2, bounds.box_extent.z * 2, len(elements)))
    return mesh


def piece(name, label, mesh, plank_count, nail_count, half_x, half_y, health, storage=False, station=None):
    asset, path = data_asset(name, BUILD_DIR, unreal.AshfallBuildPieceDefinition)
    asset.set_editor_property("display_name", label)
    asset.set_editor_property("mesh", mesh)
    costs = []
    for item, count in ((unreal.load_asset(PLANK), plank_count), (unreal.load_asset(NAILS), nail_count)):
        cost = unreal.AshfallBuildCost()
        cost.set_editor_property("item", item)
        cost.set_editor_property("count", count)
        costs.append(cost)
    asset.set_editor_property("cost", costs)
    tool = unreal.GameplayTag()
    tool.import_text('(TagName="Item.Tool.Hammer")')
    asset.set_editor_property("tool_tag", tool)
    asset.set_editor_property("snap_points_cm", [])
    asset.set_editor_property("offers", [])
    asset.set_editor_property("attaches", [])
    asset.set_editor_property("must_attach", False)
    asset.set_editor_property("ground_points_cm", [unreal.Vector(sx * half_x, sy * half_y, 0) for sx in (-1, 1) for sy in (-1, 1)])
    asset.set_editor_property("ground_tolerance_cm", 6.0)
    asset.set_editor_property("blocks_camera", False)
    asset.set_editor_property("breakable_by_zombies", False)
    asset.set_editor_property("max_health", health)
    asset.set_editor_property("storage", storage)
    asset.set_editor_property("storage_grid", unreal.IntPoint(8, 6))
    if station:
        tag = unreal.GameplayTag()
        tag.import_text('(TagName="%s")' % station)
        asset.set_editor_property("station_tag", tag)
    fence = unreal.load_asset(BUILD_DIR + "/DA_BuildPiece_WoodFence")
    for key in ("break_", "break"):
        try:
            asset.set_editor_property(key, fence.get_editor_property(key))
            break
        except Exception:
            continue
    assets.save_asset(path, only_if_is_dirty=False)
    return asset


chest_mesh = import_mesh("SM_Build_StorageChest", BUILD_DIR)
bench_mesh = import_mesh("SM_Build_Workbench", BUILD_DIR)
piece("DA_BuildPiece_StorageChest", "Storage chest", chest_mesh, 8, 4, 45.0, 22.0, 250.0, storage=True)
piece("DA_BuildPiece_Workbench", "Workbench", bench_mesh, 10, 6, 70.0, 28.0, 300.0, station="Station.Workbench")
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log_warning("BaseKit: done")
