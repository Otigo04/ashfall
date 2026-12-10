"""Imports the M3 loot items from the Blender exports and builds their data assets.

Run headless (editor closed):
  UnrealEditor-Cmd.exe Ashfall.uproject -run=pythonscript -script=Tools/Scripts/Import-LootItems.py -unattended -nullrhi

Safe to run again: existing meshes, materials and data assets are replaced, not duplicated.
All gameplay numbers live in ITEMS below. Hunger and Thirst are needs (0 = fine, 100 = worst), so a
negative amount feeds or quenches. The player never sees these numbers, the UI shows moodles.
"""
import os
import unreal

PROJECT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXPORT = os.path.join(PROJECT, "ExternalAssets", "Export", "Items")
CONTENT = "/Game/Ashfall/Items"
COMMON = CONTENT + "/Common"
# Real sizes are too small next to a 180 cm character. Every loot item is shown this many times larger.
LOOT_WORLD_SCALE = 2.0
REPORT = os.environ.get("ASHFALL_IMPORT_REPORT", os.path.join(PROJECT, "Saved", "Import-LootItems.txt"))
log = []

# New material slots from the Blender build: name -> (linear base colour, roughness, metallic)
NEW_MATERIALS = {
    "M_Item_Tin": ((0.40, 0.42, 0.45), 0.45, 0.6),
    "M_Item_Plastic": ((0.62, 0.64, 0.62), 0.55, 0.0),
    "M_Item_PlasticClear": ((0.55, 0.72, 0.80), 0.2, 0.0),
    "M_Item_Amber": ((0.45, 0.22, 0.05), 0.3, 0.0),
    "M_Item_Wood": ((0.30, 0.19, 0.10), 0.85, 0.0),
    "M_Item_WoodDark": ((0.17, 0.10, 0.05), 0.9, 0.0),
    "M_Item_Rope": ((0.36, 0.30, 0.18), 0.95, 0.0),
    "M_Item_Rubber": ((0.05, 0.05, 0.055), 0.9, 0.0),
    "M_Item_Glass": ((0.55, 0.72, 0.85), 0.05, 0.0),
    "M_Item_Tape": ((0.55, 0.57, 0.58), 0.35, 0.5),
}
# Materials that already exist from the alpha items
OLD_MATERIALS = {
    "M_Item_Card": "/Game/Ashfall/Items/Ammo", "M_Item_Label": "/Game/Ashfall/Items/Ammo",
    "M_Item_Stripe": "/Game/Ashfall/Items/Ammo", "M_Item_Brass": "/Game/Ashfall/Items/Ammo",
    "M_Item_Cloth": "/Game/Ashfall/Items/Medical", "M_Item_Red": "/Game/Ashfall/Items/Medical",
    "M_Item_Core": "/Game/Ashfall/Items/Medical",
}

FOOD, DRINK, MED = "Item.Consumable.Food", "Item.Consumable.Drink", "Item.Consumable.Medical"
MAT, TOOL, AMMO = "Item.Material", "Item.Tool", "Item.Ammo"
H, T, HP, ST = "HUNGER", "THIRST", "HEALTH", "STAMINA"

# folder, asset, display name, description, cell size, max stack, kg, tag, base value, use seconds, effects,
# durability (0 = none), lid or cap pivot in cm (None = no separate part), caliber
ITEMS = [
    ("Food", "CannedBeans", "Canned beans", "Beans in tomato sauce. Cold, but it fills you up.", (1, 1), 4, 0.40, FOOD, 8, 6.0, [(H, -30)], 0, (-3.6, 0, 10.5), ""),
    ("Food", "CannedFish", "Canned fish", "Sardines in oil. Salty and heavy on the stomach.", (1, 1), 4, 0.25, FOOD, 10, 5.0, [(H, -25)], 0, (5.2, 0, 2.4), ""),
    ("Food", "EnergyBar", "Energy bar", "Dry and sweet. A little hunger gone, a little strength back.", (1, 1), 6, 0.08, FOOD, 6, 2.0, [(H, -12), (ST, 20)], 0, None, ""),
    ("Drink", "WaterBottle", "Water bottle", "Clean drinking water.", (1, 2), 1, 0.55, DRINK, 5, 4.0, [(T, -35)], 0, (0, 0, 18.1), ""),
    ("Drink", "Canteen", "Canteen", "A dented field flask with water.", (1, 2), 1, 0.75, DRINK, 12, 5.0, [(T, -45)], 0, (0, 0, 18.0), ""),
    ("Medical", "FirstAidKit", "First aid kit", "Bandages, gauze and antiseptic in a red case.", (2, 2), 1, 0.90, MED, 40, 8.0, [(HP, 60)], 0, (0, 0.1, 6.5), ""),
    ("Medical", "Painkillers", "Painkillers", "White tablets. They take the edge off.", (1, 1), 3, 0.06, MED, 12, 2.0, [(HP, 10)], 0, (0, 0, 8.6), ""),
    ("Medical", "Antibiotics", "Antibiotics", "Amber bottle. For wounds that turn bad.", (1, 1), 3, 0.06, MED, 30, 2.0, [(HP, 5)], 0, (0, 0, 8.6), ""),
    ("Materials", "RopeCoil", "Rope coil", "A coil of old rope.", (2, 1), 3, 0.35, MAT, 6, 0.0, [], 0, None, ""),
    ("Materials", "ScrapMetal", "Scrap metal", "Bent sheet metal. Good for repairs and barricades.", (2, 1), 4, 0.80, MAT, 3, 0.0, [], 0, None, ""),
    ("Materials", "NailBundle", "Nails", "A bundle of rusty nails.", (1, 1), 10, 0.15, MAT, 2, 0.0, [], 0, None, ""),
    ("Materials", "WoodPlank", "Wood plank", "A rough plank. Walls are made of these.", (1, 3), 4, 1.20, MAT, 4, 0.0, [], 0, None, ""),
    ("Materials", "DuctTape", "Duct tape", "Holds almost anything together.", (1, 1), 3, 0.25, MAT, 7, 0.0, [], 0, None, ""),
    ("Tools", "Flashlight", "Flashlight", "Needs a battery.", (2, 1), 1, 0.30, TOOL, 25, 0.0, [], 100, (-7.7, 0, 3.0), ""),
    ("Tools", "Lighter", "Lighter", "Still has some fuel.", (1, 1), 1, 0.05, TOOL, 8, 0.0, [], 100, (0, 0.6, 3.7), ""),
    ("Tools", "Battery", "Battery", "Size D. Maybe still good.", (1, 1), 4, 0.05, TOOL, 10, 0.0, [], 0, None, ""),
    ("Ammo", "Ammo556", "5.56 x 45 mm rounds", "Rifle rounds in a cardboard box.", (1, 1), 60, 0.0125, AMMO, 1, 0.0, [], 0, (0, 0, 3.0), "5.56"),
]


def tag_container(name):
    cont = unreal.GameplayTagContainer()
    cont.import_text('(GameplayTags=((TagName="%s")))' % name)
    return cont


def ensure_material(name, color, rough, metal):
    path = "%s/%s" % (COMMON, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, COMMON, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary
    col = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -400, 0)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 200)
    r.set_editor_property("r", rough)
    lib.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    if metal > 0:
        m = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 300)
        m.set_editor_property("r", metal)
        lib.connect_material_property(m, "", unreal.MaterialProperty.MP_METALLIC)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def material_path(slot):
    if slot in NEW_MATERIALS:
        return "%s/%s" % (COMMON, slot)
    if slot in OLD_MATERIALS:
        return "%s/%s" % (OLD_MATERIALS[slot], slot)
    return None


def import_mesh(fbx, dest):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = ui.static_mesh_import_data
    sm.set_editor_property("combine_meshes", True)  # needed so UCX_ boxes become collision
    sm.set_editor_property("auto_generate_collision", False)
    sm.set_editor_property("generate_lightmap_u_vs", True)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    out = task.get_editor_property("imported_object_paths")
    return unreal.load_asset(str(out[0])) if out else None


def fix_materials(mesh):
    for i, slot in enumerate(mesh.static_materials):
        name = str(slot.material_slot_name)
        path = material_path(name)
        if path and unreal.EditorAssetLibrary.does_asset_exist(path):
            mesh.set_material(i, unreal.load_asset(path))
        else:
            log.append("  !! %s slot '%s' has no material" % (mesh.get_name(), name))


def bounds(mesh):
    b = mesh.get_bounds()
    e = b.box_extent
    return "%.1f x %.1f x %.1f cm" % (e.x * 2, e.y * 2, e.z * 2)


def collision_count(mesh):
    """Number of simple collision shapes on the mesh (reads the aggregate geometry as text)."""
    try:
        text = mesh.get_editor_property("body_setup").get_editor_property("agg_geom").export_text()
        return text.count("(Center=") + text.count("(VertexData=")
    except Exception as ex:
        log.append("  collision read failed: %s" % ex)
        return -1


def ensure_box_collision(mesh):
    """The FBX UCX_ boxes do not survive the import, a box around the mesh is the same shape."""
    if collision_count(mesh) > 0:
        return
    try:
        unreal.EditorStaticMeshLibrary.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
    except Exception as ex:
        log.append("  !! add box collision failed for %s: %s" % (mesh.get_name(), ex))


def make_item(row):
    folder, name, disp, desc, size, stack, kg, tag, value, use_s, effects, dura, pivot, caliber = row
    dest = "%s/%s" % (CONTENT, folder)
    body = import_mesh(os.path.join(EXPORT, folder, "SM_Item_%s.fbx" % name), dest)
    if not body:
        log.append("!! no body mesh for %s" % name)
        return
    fix_materials(body)
    ensure_box_collision(body)
    log.append("%s body %s, collision shapes: %d" % (name, bounds(body), collision_count(body)))
    part = None
    for suffix in ("_Lid", "_Cap"):
        fbx = os.path.join(EXPORT, folder, "SM_Item_%s%s.fbx" % (name, suffix))
        if os.path.exists(fbx):
            part = import_mesh(fbx, dest)
            if part:
                fix_materials(part)
                log.append("  part %s %s" % (part.get_name(), bounds(part)))
    da_name = "DA_Item_%s_%s" % (folder, name)
    path = "%s/%s" % (dest, da_name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    da = unreal.AssetToolsHelpers.get_asset_tools().create_asset(da_name, dest, unreal.AshfallItemDefinition, unreal.DataAssetFactory())
    da.set_editor_property("display_name", disp)
    da.set_editor_property("short_name", disp)
    da.set_editor_property("description", desc)
    da.set_editor_property("size", unreal.IntPoint(size[0], size[1]))
    da.set_editor_property("max_stack", stack)
    da.set_editor_property("weight", kg)
    da.set_editor_property("item_tags", tag_container(tag))
    da.set_editor_property("base_value", float(value))
    da.set_editor_property("consumable", bool(effects))
    da.set_editor_property("use_time_seconds", use_s)
    effs = []
    for stat, amount in effects:
        e = unreal.AshfallItemEffect()
        e.set_editor_property("stat", getattr(unreal.AshfallItemStat, stat))
        e.set_editor_property("amount", float(amount))
        effs.append(e)
    da.set_editor_property("effects", effs)
    da.set_editor_property("has_durability", dura > 0)
    if dura > 0:
        da.set_editor_property("max_durability", float(dura))
    da.set_editor_property("world_mesh", body)
    da.set_editor_property("world_scale", LOOT_WORLD_SCALE)
    if part and pivot:
        p = unreal.AshfallItemPart()
        p.set_editor_property("mesh", part)
        p.set_editor_property("pivot_cm", unreal.Vector(pivot[0], pivot[1], pivot[2]))
        da.set_editor_property("world_parts", [p])
    if caliber:
        da.set_editor_property("caliber", caliber)
    unreal.EditorAssetLibrary.save_loaded_asset(da)


for n, (c, r, m) in NEW_MATERIALS.items():
    ensure_material(n, c, r, m)
log.append("materials: %d created" % len(NEW_MATERIALS))
for row in ITEMS:
    try:
        make_item(row)
    except Exception as ex:
        log.append("!! %s failed: %s" % (row[1], ex))
unreal.EditorAssetLibrary.save_directory(CONTENT, only_if_is_dirty=True, recursive=True)
os.makedirs(os.path.dirname(REPORT), exist_ok=True)
open(REPORT, "w").write("\n".join(log))
