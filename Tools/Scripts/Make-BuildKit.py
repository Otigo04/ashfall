"""M6d: imports the floor and wall meshes of Make-BuildMeshes.py, creates DA_BuildPiece_WoodFloor, _WoodWall, _WoodDoorway and
_WoodWindowWall (sockets, costs, hit points, openings with barricade slots) and puts extra planks and nails near the start of L_Test_Warehouse. Safe to run again.

Run headless (editor closed, after a C++ build), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-BuildKit.py -unattended -nullrhi

The pieces still have to be listed in Config/DefaultGame.ini ([/Script/Ashfall.AshfallBuildSettings] +Pieces=...).
"""
import os
import unreal

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
EXPORT = os.path.join(ROOT, "ExternalAssets", "Export", "Building")
BUILD_DIR = "/Game/Ashfall/Building"
MATERIAL_DIR = "/Game/Ashfall/Environment/Warehouse/Materials"
MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
PLANK = "/Game/Ashfall/Items/Materials/DA_Item_Materials_WoodPlank"
NAILS = "/Game/Ashfall/Items/Materials/DA_Item_Materials_NailBundle"
SUPPLY_PREFIX = "BuildSupply_M6d_"
# players start at x = 1800 facing -X; M6a's supplies lie at y -330 .. -80
SUPPLIES = [("Planks_%d" % i, PLANK, 8, (1500.0, 30.0 + 50.0 * i)) for i in range(6)] + \
           [("Nails_%d" % i, NAILS, 10, (1500.0, 350.0 + 50.0 * i)) for i in range(2)]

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


def wall_boxes(width, sill, height):
    """The collision of a wall (200 x 20 x 300) with an opening, as Make-BuildMeshes.py cuts it (cm): both piers, the header, the sill."""
    half = width / 2.0
    pier = 100.0 - half
    boxes = [(-(half + pier / 2), 0, 150, pier, 20, 300), (half + pier / 2, 0, 150, pier, 20, 300)]
    top = sill + height
    boxes.append((0, 0, (top + 300) / 2, width, 20, 300 - top))
    if sill > 0:
        boxes.append((0, 0, sill / 2, width, 20, sill))
    return boxes


def socket(kind, x, y, z, angle):
    s = unreal.AshfallBuildSocket()
    s.set_editor_property("kind", kind)
    s.set_editor_property("location_cm", unreal.Vector(x, y, z))
    s.set_editor_property("angle_degrees", angle)
    return s


def piece(name, label, mesh, plank_count, nail_count, health, offers, attaches, must_attach, ground_points, ground_tolerance,
          openings=(), zombies_break=True):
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
    asset.set_editor_property("offers", offers)
    asset.set_editor_property("attaches", attaches)
    asset.set_editor_property("must_attach", must_attach)
    asset.set_editor_property("ground_points_cm", ground_points)
    asset.set_editor_property("ground_tolerance_cm", ground_tolerance)
    asset.set_editor_property("blocks_camera", True)
    asset.set_editor_property("openings", list(openings))
    asset.set_editor_property("breakable_by_zombies", zombies_break)
    asset.set_editor_property("max_health", health)
    # splinters and sounds like the fence
    fence = unreal.load_asset(BUILD_DIR + "/DA_BuildPiece_WoodFence")
    for key in ("break_", "break"):
        try:
            asset.set_editor_property(key, fence.get_editor_property(key))
            break
        except Exception:
            continue
    assets.save_asset(path, only_if_is_dirty=False)
    return asset


floor_mesh = import_mesh("SM_Build_WoodFloor", BUILD_DIR)
wall_mesh = import_mesh("SM_Build_WoodWall", BUILD_DIR)
doorway_mesh = import_mesh("SM_Build_WoodDoorway", BUILD_DIR, wall_boxes(130.0, 0.0, 210.0))
window_mesh = import_mesh("SM_Build_WoodWindowWall", BUILD_DIR, wall_boxes(120.0, 100.0, 100.0))
roof_mesh = import_mesh("SM_Build_WoodRoof", BUILD_DIR)

EDGE = unreal.AshfallSocketKind.FLOOR_EDGE
TOP = unreal.AshfallSocketKind.WALL_TOP
ROOF = unreal.AshfallSocketKind.ROOF_EDGE
# A floor is 200 x 200 x 20. Its four edges offer a socket at the top and attach with the same four, each pointing away from the floor.
edges = [(100, 0, 20, 0), (0, 100, 20, 90), (-100, 0, 20, 180), (0, -100, 20, -90)]
floor = piece("DA_BuildPiece_WoodFloor", "Wooden floor", floor_mesh, 6, 3, 300.0,
              [socket(EDGE, *e) for e in edges], [socket(EDGE, *e) for e in edges], False,
              [unreal.Vector(100, 100, 0), unreal.Vector(-100, 100, 0), unreal.Vector(100, -100, 0), unreal.Vector(-100, -100, 0)], 8.0)
# A wall is 200 wide (X), 20 thick (Y), 300 high. It stands on a floor edge with either face inward; its top offers a socket for
# whatever comes next (roof, M6d-3).
wall = piece("DA_BuildPiece_WoodWall", "Wooden wall", wall_mesh, 4, 2, 400.0,
             [socket(TOP, 0, 0, 300, 90), socket(TOP, 0, 0, 300, -90)], [socket(EDGE, 0, 0, 0, 90), socket(EDGE, 0, 0, 0, -90)], True, [], 6.0)



def opening(barricade_path, z, width, height):
    o = unreal.AshfallPieceOpening()
    o.set_editor_property("barricade", unreal.load_asset(barricade_path))
    o.set_editor_property("location_cm", unreal.Vector(0, 0, z))
    o.set_editor_property("size_cm", unreal.Vector2D(width, height))
    return o


# Doors and windows: the opening sizes match the boards of M6b (door 130 x 210 from the floor, window 120 x 100 from 100 cm up).
# Walls and floors of a house are not something zombies break (their boards are).
# The plain wall and the floor are for zombies as hard as the rest of the house.
for name in ("DA_BuildPiece_WoodFloor", "DA_BuildPiece_WoodWall"):
    loaded = unreal.load_asset(BUILD_DIR + "/" + name)
    loaded.set_editor_property("breakable_by_zombies", False)
    assets.save_asset(BUILD_DIR + "/" + name, only_if_is_dirty=False)

offers_top = [socket(TOP, 0, 0, 300, 90), socket(TOP, 0, 0, 300, -90)]   # a roof can lie on either side of the wall top
wall_attach = [socket(EDGE, 0, 0, 0, 90), socket(EDGE, 0, 0, 0, -90)]
DOOR = unreal.AshfallSocketKind.DOOR_FRAME
# the door leaf (Make-BaseKit.py) joins the doorway at the middle of its underside, on either face
offers_door = [socket(DOOR, 0, 0, 0, 90), socket(DOOR, 0, 0, 0, -90)]
piece("DA_BuildPiece_WoodDoorway", "Wooden doorway", doorway_mesh, 4, 2, 400.0, offers_top + offers_door, wall_attach, True, [], 6.0,
      openings=[opening(BUILD_DIR + "/DA_Barricade_Door", 0.0, 130.0, 210.0)], zombies_break=False)
piece("DA_BuildPiece_WoodWindowWall", "Wooden window wall", window_mesh, 4, 2, 400.0, offers_top, wall_attach, True, [], 6.0,
      openings=[opening(BUILD_DIR + "/DA_Barricade_Window", 100.0, 120.0, 100.0)], zombies_break=False)

# A roof tile is 200 x 200 x 20 and lies on the wall tops with one of its edges on the middle of a wall; further tiles join its edges.
roof_edges = [(100, 0, 0), (0, 100, 90), (-100, 0, 180), (0, -100, -90)]
piece("DA_BuildPiece_WoodRoof", "Wooden roof", roof_mesh, 6, 3, 300.0,
      [socket(ROOF, x, y, 10, a) for x, y, a in roof_edges],
      [socket(TOP, x, y, 0, a) for x, y, a in roof_edges] + [socket(ROOF, x, y, 10, a) for x, y, a in roof_edges],
      True, [], 6.0, zombies_break=False)

# ---- supplies in the test level
unreal.EditorLevelLibrary.load_level(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in actors.get_all_level_actors():
    if a.get_actor_label().startswith(SUPPLY_PREFIX):
        actors.destroy_actor(a)
for label, item_path, count, (x, y) in SUPPLIES:
    pickup = actors.spawn_actor_from_class(unreal.AshfallItemPickup, unreal.Vector(x, y, 1.0), unreal.Rotator(0, 0, 90))
    pickup.set_actor_label(SUPPLY_PREFIX + label)
    stack = unreal.AshfallItemStack()
    stack.set_editor_property("item", unreal.load_asset(item_path))
    stack.set_editor_property("count", count)
    pickup.set_editor_property("stack", stack)

# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in actors.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        actors.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log_warning("BuildKit: done, %d supplies placed" % len(SUPPLIES))
