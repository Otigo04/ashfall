"""M6b: imports the meshes of Make-BarricadeMeshes.py, creates DA_Barricade_Door / DA_Barricade_Window, adds Noise.Hammer to
the noise profile and builds the outdoor test area in L_Test_Warehouse: the gate is open, a small landscape lies outside
and a test house stands in it with a boardable opening (AshfallBarricadeSlot) at each door and window.

Run it in the open editor through the Python tool of the editor MCP (properties of the C++ classes are written with
EditorToolset.ObjectToolset, so it also works right after a Live Coding build, before the Python bindings are refreshed):

    ns = {}
    exec(open(r"<abs>/Tools/Scripts/Make-Barricades.py").read(), ns)
    await ns["main"](call_tool)

Safe to run again: everything it places in the level has the label prefix "M6b_" and is replaced.
"""
import json
import math
import os
import random

import unreal

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else "C:/Users/Otigo/Documents/GitHub/ashfall/Tools/Scripts", "..", ".."))
EXPORT = os.path.join(ROOT, "ExternalAssets", "Export", "Building")
BUILD_DIR = "/Game/Ashfall/Building"
AREA_DIR = "/Game/Ashfall/Environment/TestArea"
MATERIAL_DIR = "/Game/Ashfall/Environment/Warehouse/Materials"
MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
PLANK = "/Game/Ashfall/Items/Materials/DA_Item_Materials_WoodPlank"
NAILS = "/Game/Ashfall/Items/Materials/DA_Item_Materials_NailBundle"
NOISE_PROFILE = "/Game/Ashfall/Data/DA_NoiseProfile"
PREFIX = "M6b_"

# ---- where things stand (cm). The warehouse outer wall is at x = 2440, the gate is in it at y = 0.
GROUND_X0, GROUND_LENGTH, GROUND_WIDTH = 2440.0, 6000.0, 5000.0
HOUSE = (6200.0, 0.0)                       # centre of the house
PATH_X, PATH_LENGTH = 4300.0, 3000.0
GATE_ACTOR = "SM_WH_RollerDoor_6x8_01"
GATE_SCALE_Z, GATE_Z = 0.45, 445.0          # rolled up: a low band under the roof edge, 4.4 m of clear height

HILLS = [(4400, -2000, 1.0), (7700, 1700, 1.3), (5300, 1900, 0.9), (8000, -1500, 1.1), (3500, 1800, 0.8)]   # x, y, scale
TREE_COUNT, ROCK_COUNT = 18, 10

# openings of the house: (label, local x, local y, sill z, yaw, width, height, definition)   local = from the house centre
OPENINGS = [
    ("Door_Front", -340.0, 0.0, 0.0, 0.0, 130.0, 210.0, "Door"),
    ("Door_Back", 340.0, 0.0, 0.0, 180.0, 130.0, 210.0, "Door"),
    ("Window_FrontA", -340.0, -160.0, 100.0, 0.0, 120.0, 100.0, "Window"),
    ("Window_FrontB", -340.0, 160.0, 100.0, 0.0, 120.0, 100.0, "Window"),
    ("Window_Right", 0.0, 240.0, 100.0, -90.0, 120.0, 100.0, "Window"),
]
COST_PLANKS, COST_NAILS = 2, 1              # per layer

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def import_mesh(name, folder, need_collision):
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
    geometry = mesh.get_editor_property("body_setup").get_editor_property("agg_geom")
    shapes = len(geometry.get_editor_property("convex_elems")) + len(geometry.get_editor_property("box_elems"))
    if need_collision and shapes == 0:
        raise RuntimeError(name + ": no collision shapes (UCX_ meshes not imported)")
    mesh.modify(True)
    assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    bounds = mesh.get_bounds()
    unreal.log_warning("Barricades: %s %.0f x %.0f x %.0f cm, %d collision shapes" % (
        name, bounds.box_extent.x * 2, bounds.box_extent.y * 2, bounds.box_extent.z * 2, shapes))
    return mesh


async def set_props(call_tool, path, values):
    ok = await call_tool("EditorToolset.ObjectToolset.SetProperties", instance={"refPath": path}, values=json.dumps(values))
    if not ok:
        raise RuntimeError("could not set %s on %s" % (list(values), path))


def data_asset(name, folder, class_path):
    path = "%s/%s" % (folder, name)
    if not assets.does_asset_exist(path):
        tools.create_asset(name, folder, unreal.load_class(None, class_path), unreal.DataAssetFactory())
    return "%s.%s" % (path, name)


def place_mesh(label, mesh, x, y, z, yaw=0.0, scale=(1.0, 1.0, 1.0)):
    actor = actors.spawn_actor_from_object(mesh, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    actor.set_actor_label(PREFIX + label)
    actor.set_actor_scale3d(unreal.Vector(*scale))
    actor.set_folder_path("M6b_TestArea")
    return actor


async def main(call_tool):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if MAP.split("/")[-1] not in world.get_path_name():
        raise RuntimeError("open %s first" % MAP)

    # ---- meshes
    for folder in (BUILD_DIR, AREA_DIR):
        assets.make_directory(folder)
    layer_meshes = {}
    for kind in ("Door", "Window"):
        layer_meshes[kind] = [import_mesh("SM_Barricade_%s_L%d" % (kind, n), BUILD_DIR, True) for n in (1, 2, 3)]
    house = import_mesh("SM_TestHouse", AREA_DIR, True)
    ground = import_mesh("SM_TestGround", AREA_DIR, True)
    path_mesh = import_mesh("SM_TestPath", AREA_DIR, False)
    hill = import_mesh("SM_TestHill", AREA_DIR, True)
    tree = import_mesh("SM_TestTree", AREA_DIR, True)
    rock = import_mesh("SM_TestRock", AREA_DIR, True)

    # ---- barricade definitions
    plank, nails, hammer_tag = unreal.load_asset(PLANK), unreal.load_asset(NAILS), "Item.Tool.Hammer"
    definitions = {}
    for kind in ("Door", "Window"):
        path = data_asset("DA_Barricade_" + kind, BUILD_DIR, "/Script/Ashfall.AshfallBarricadeDefinition")
        await set_props(call_tool, path, {
            "DisplayName": "door" if kind == "Door" else "window",
            "LayerMeshes": [m.get_path_name() for m in layer_meshes[kind]],
            "CostPerLayer": [{"Item": PLANK + "." + PLANK.split("/")[-1], "Count": COST_PLANKS},
                             {"Item": NAILS + "." + NAILS.split("/")[-1], "Count": COST_NAILS}],
            "ToolTag": {"TagName": hammer_tag},
            "SecondsToBoardUp": 4.0, "SecondsToTearDown": 2.5, "RefundFraction": 0.5,
        })
        assets.save_asset(path.split(".")[0], only_if_is_dirty=False)
        definitions[kind] = path

    # ---- Noise.Hammer in the noise profile
    # (written through ObjectToolset: a tag that the editor has not loaded yet would end up as "None" with import_text)
    profile_ref = NOISE_PROFILE + "." + NOISE_PROFILE.split("/")[-1]
    current = json.loads(await call_tool("EditorToolset.ObjectToolset.GetProperties", instance={"refPath": profile_ref}, properties=["Entries"]))["Entries"]
    entries = [e for e in current if e["kind"]["tagName"] != "None"]
    if not any(e["kind"]["tagName"] == "Noise.Hammer" for e in entries):
        entries.append({"kind": {"tagName": "Noise.Hammer"}, "rangeCm": 1500.0, "loudness": 1.0})
    if entries != current:
        await set_props(call_tool, profile_ref, {"Entries": []})
        await set_props(call_tool, profile_ref, {"Entries": entries})
        assets.save_asset(NOISE_PROFILE, only_if_is_dirty=False)

    # ---- the level: remove what an earlier run placed
    for a in actors.get_all_level_actors():
        if a.get_actor_label().startswith(PREFIX):
            actors.destroy_actor(a)

    # the gate: rolled up
    for a in actors.get_all_level_actors():
        if a.get_actor_label() == GATE_ACTOR:
            location = a.get_actor_location()
            a.set_actor_location(unreal.Vector(location.x, location.y, GATE_Z), False, False)
            a.set_actor_scale3d(unreal.Vector(1.0, 1.0, GATE_SCALE_Z))

    # the ground, the path, the house
    place_mesh("Ground", ground, GROUND_X0 + GROUND_LENGTH / 2, 0.0, -100.0)
    place_mesh("Path", path_mesh, PATH_X, 0.0, 0.0)
    place_mesh("House", house, HOUSE[0], HOUSE[1], 0.0)

    # hills, then trees and rocks that keep clear of the hills, the path and the house
    for index, (x, y, s) in enumerate(HILLS):
        place_mesh("Hill_%d" % index, hill, x, y, 0.0, yaw=index * 37.0, scale=(s, s, 1.0))

    rnd = random.Random(12)

    def clear(x, y, margin):
        if abs(y) < 300 + margin and x < HOUSE[0]:
            return False                                                    # the path
        if abs(x - HOUSE[0]) < 500 + margin and abs(y - HOUSE[1]) < 400 + margin:
            return False                                                    # the house
        if x < GROUND_X0 + 400 + margin:
            return False                                                    # the gate
        return all(math.hypot(x - hx, y - hy) > 1050 * hs + margin for hx, hy, hs in HILLS)

    def scatter(label, mesh, count, margin, scale_range):
        placed = 0
        while placed < count:
            x = rnd.uniform(GROUND_X0 + 300, GROUND_X0 + GROUND_LENGTH - 300)
            y = rnd.uniform(-GROUND_WIDTH / 2 + 300, GROUND_WIDTH / 2 - 300)
            if not clear(x, y, margin):
                continue
            s = rnd.uniform(*scale_range)
            place_mesh("%s_%d" % (label, placed), mesh, x, y, 0.0, yaw=rnd.uniform(0, 360), scale=(s, s, s * rnd.uniform(0.9, 1.15)))
            placed += 1

    scatter("Tree", tree, TREE_COUNT, 150, (0.9, 1.4))
    scatter("Rock", rock, ROCK_COUNT, 60, (0.6, 1.6))

    # the boardable openings
    slot_class = unreal.load_class(None, "/Script/Ashfall.AshfallBarricadeSlot")
    for label, lx, ly, sill, yaw, width, height, kind in OPENINGS:
        slot = actors.spawn_actor_from_class(slot_class, unreal.Vector(HOUSE[0] + lx, HOUSE[1] + ly, sill), unreal.Rotator(0, 0, yaw))
        slot.set_actor_label(PREFIX + "Slot_" + label)
        slot.set_folder_path("M6b_TestArea")
        await set_props(call_tool, slot.get_path_name(), {"Definition": definitions[kind], "OpeningSizeCm": {"X": width, "Y": height}})

    # one dim light inside, without shadows (the closed roof keeps the sky out; the flashlight does the rest)
    lamp = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(HOUSE[0], HOUSE[1], 230.0))
    lamp.set_actor_label(PREFIX + "HouseLight")
    lamp.set_folder_path("M6b_TestArea")
    lamp_component = lamp.get_component_by_class(unreal.PointLightComponent)
    lamp_component.set_editor_property("intensity", 40.0)
    lamp_component.set_editor_property("attenuation_radius", 600.0)
    lamp_component.set_editor_property("light_color", unreal.Color(255, 200, 140, 255))
    lamp_component.set_editor_property("cast_shadows", False)
    lamp_component.set_editor_property("max_draw_distance", 4000.0)
    lamp_component.set_editor_property("max_distance_fade_range", 1000.0)

    # more building material next to the front door (the supplies at the start are not enough for five openings)
    stack_class = unreal.AshfallItemStack
    hammer_def = unreal.load_asset("/Game/Ashfall/Items/Tools/DA_Item_Tools_Hammer")
    supplies = [("Hammer", hammer_def, 1, -80.0)] + [("Planks_%d" % n, plank, 4, -40.0 + 40.0 * n) for n in range(6)] \
        + [("Nails_%d" % n, nails, 10, 250.0 + 50.0 * n) for n in range(2)]
    for label, item, count, dy in supplies:
        pickup = actors.spawn_actor_from_class(unreal.AshfallItemPickup, unreal.Vector(HOUSE[0] - 600.0, dy, 1.0), unreal.Rotator(0, 0, 90))
        pickup.set_actor_label(PREFIX + "Supply_" + label)
        pickup.set_folder_path("M6b_TestArea")
        stack = stack_class()
        stack.set_editor_property("item", item)
        stack.set_editor_property("count", count)
        pickup.set_editor_property("stack", stack)

    # the navigation volume has to cover the new ground, too
    for a in actors.get_all_level_actors():
        if a.get_class().get_name() == "NavMeshBoundsVolume":
            origin, extent = a.get_actor_bounds(False)
            new_min_x, new_max_x = origin.x - extent.x, GROUND_X0 + GROUND_LENGTH + 100.0
            half_x = (new_max_x - new_min_x) / 2
            half_y = GROUND_WIDTH / 2 + 150.0
            scale = a.get_actor_scale3d()
            a.set_actor_scale3d(unreal.Vector(scale.x * half_x / extent.x, scale.y * half_y / extent.y, scale.z))
            a.set_actor_location(unreal.Vector(new_min_x + half_x, 0.0, origin.z), False, False)

    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    unreal.log_warning("Barricades: done")
    return "done"
