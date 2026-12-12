"""Creates DA_LootTable_Warehouse and places loot containers in L_Test_Warehouse (rebuilt on every run).

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-LootContainers.py -unattended -nullrhi
"""
import unreal

MAP = "/Game/Ashfall/Maps/Dev/L_Test_Warehouse"
TABLE_DIR = "/Game/Ashfall/Items/LootTables"
TABLE = "DA_LootTable_Warehouse"
LABEL_PREFIX = "LootBox_"
ITEM_ROOT = "/Game/Ashfall/Items"

# (item asset name, weight, min, max); None = nothing found
ENTRIES = [
    ("DA_Item_Food_CannedBeans", 5, 1, 2),
    ("DA_Item_Food_CannedFish", 4, 1, 1),
    ("DA_Item_Food_EnergyBar", 4, 1, 3),
    ("DA_Item_Drink_WaterBottle", 5, 1, 1),
    ("DA_Item_Bandage", 4, 1, 3),
    ("DA_Item_Medical_Painkillers", 2, 1, 1),
    ("DA_Item_Medical_FirstAidKit", 1, 1, 1),
    ("DA_Item_Ammo9mm", 3, 6, 18),
    ("DA_Item_Tools_Battery", 2, 1, 2),
    ("DA_Item_Materials_ScrapMetal", 3, 1, 3),
    ("DA_Item_Materials_DuctTape", 2, 1, 1),
    (None, 3, 1, 1),
]

def find_asset(name):
    for path in unreal.EditorAssetLibrary.list_assets(ITEM_ROOT, recursive=True, include_folder=False):
        if path.split("/")[-1].split(".")[0] == name:
            return unreal.load_asset(path)
    unreal.log_warning("item asset not found: %s" % name)
    return None

# ---- loot table
unreal.EditorAssetLibrary.make_directory(TABLE_DIR)
table_path = "%s/%s" % (TABLE_DIR, TABLE)
if unreal.EditorAssetLibrary.does_asset_exist(table_path):
    table = unreal.load_asset(table_path)
else:
    table = unreal.AssetToolsHelpers.get_asset_tools().create_asset(TABLE, TABLE_DIR, unreal.AshfallLootTable, unreal.DataAssetFactory())
entries = []
for name, weight, lo, hi in ENTRIES:
    e = unreal.AshfallLootTableEntry()
    if name:
        item = find_asset(name)
        if not item:
            continue
        e.set_editor_property("item", item)
    e.set_editor_property("weight", float(weight))
    e.set_editor_property("count_min", lo)
    e.set_editor_property("count_max", hi)
    entries.append(e)
table.set_editor_property("entries", entries)
table.set_editor_property("min_rolls", 2)
table.set_editor_property("max_rolls", 4)
unreal.EditorAssetLibrary.save_asset(table_path)

# ---- containers in the level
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
floor_z = base.z - 88.0   # capsule half height of the player
offsets = [(-350, 250, 0), (-350, -250, 90), (-600, 0, 0)]   # players face -X
for i, (dx, dy, yaw) in enumerate(offsets):
    box = sub.spawn_actor_from_class(unreal.AshfallLootContainer, unreal.Vector(base.x + dx, base.y + dy, floor_z),
                                     unreal.Rotator(0, 0, yaw))
    box.set_actor_label("%s%d" % (LABEL_PREFIX, i + 1))
    box.set_editor_property("loot_table", table)
    box.set_editor_property("container_name", "Crate")

# ---- weapon crate: always the same content, so tests never need console cheats. Weapons come loaded.
WEAPON_CRATE = [("DA_Item_Pistol", 2, True), ("DA_Item_SMG", 2, True), ("DA_Item_Ammo9mm", 150, False), ("DA_Item_Crowbar", 1, False)]
crate = sub.spawn_actor_from_class(unreal.AshfallLootContainer, unreal.Vector(base.x - 220, base.y, floor_z), unreal.Rotator(0, 0, 0))
crate.set_actor_label(LABEL_PREFIX + "Weapons")
crate.set_editor_property("container_name", "Weapon Crate")
contents = crate.get_component_by_class(unreal.AshfallContainerComponent)
contents.set_editor_property("grid_size", unreal.IntPoint(10, 6))
stacks = []
for name, count, is_gun in WEAPON_CRATE:
    item = find_asset(name)
    if not item:
        continue
    for _ in range(count if is_gun else 1):
        stack = unreal.AshfallItemStack()
        stack.set_editor_property("item", item)
        stack.set_editor_property("count", 1 if is_gun else count)
        if is_gun:
            weapon = item.get_editor_property("weapon")
            stack.set_editor_property("loaded", weapon.get_editor_property("magazine_size") if weapon else 0)
        stacks.append(stack)
contents.set_editor_property("start_items", stacks)
# A headless run creates a RecastNavMesh when the level loads and would save it EMPTY; the game would then never rebuild it
# and every AI stands still. Remove it before saving, the game builds its own at start.
for _a in sub.get_all_level_actors():
    if _a.get_class().get_name() == "RecastNavMesh":
        sub.destroy_actor(_a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log("LootContainers placed: %d near %s, weapon crate with %d stacks" % (len(offsets), base, len(stacks)))
