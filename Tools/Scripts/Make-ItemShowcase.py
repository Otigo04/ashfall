"""Builds /Game/Ashfall/Maps/Dev/L_Dev_ItemShowcase: every loot item on a flat floor with its name above it.

Run headless (editor closed):
  UnrealEditor-Cmd.exe Ashfall.uproject -run=pythonscript -script=Tools/Scripts/Make-ItemShowcase.py -unattended -nullrhi
"""
import unreal

MAP = "/Game/Ashfall/Maps/Dev/L_Dev_ItemShowcase"
ITEM_ROOT = "/Game/Ashfall/Items"
PER_ROW = 6
SPACING = 110.0    # cm between items
ROW_GAP = 170.0    # cm between rows

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    unreal.EditorAssetLibrary.delete_asset(MAP)  # rebuilt from scratch every run
unreal.EditorLevelLibrary.new_level(MAP)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    a = sub.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(*rot))
    if label:
        a.set_actor_label(label)
    return a


# floor
floor = spawn(unreal.StaticMeshActor, (0, 0, 0), label="Floor")
floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
floor.set_actor_scale3d(unreal.Vector(30, 30, 1))
# light
sun = spawn(unreal.DirectionalLight, (0, 0, 500), (0, -50, 30), "Sun")
sun.get_component_by_class(unreal.DirectionalLightComponent).set_editor_property("intensity", 4.0)
spawn(unreal.SkyLight, (0, 0, 300), label="SkyLight")
spawn(unreal.PlayerStart, (-150, 0, 100), label="PlayerStart")

# items, sorted by folder then name
assets = []
for path in unreal.EditorAssetLibrary.list_assets(ITEM_ROOT, recursive=True, include_folder=False):
    name = path.split("/")[-1].split(".")[0]
    if name.startswith("DA_Item_") and name.count("_") >= 3:   # new naming: DA_Item_<Folder>_<Name>
        assets.append(name)
assets.sort()

count = 0
for i, name in enumerate(assets):
    folder = name.split("_")[2]
    path = "%s/%s/%s" % (ITEM_ROOT, folder, name)
    da = unreal.load_asset(path)
    if not da:
        continue
    row, col = divmod(i, PER_ROW)
    x = 160.0 + row * ROW_GAP
    y = (col - (PER_ROW - 1) / 2.0) * SPACING
    pickup = spawn(unreal.AshfallItemPickup, (x, y, 0), label="Pickup_" + name[8:])
    stack = unreal.AshfallItemStack()
    stack.set_editor_property("item", da)
    stack.set_editor_property("count", 1)
    pickup.set_editor_property("stack", stack)
    text = spawn(unreal.TextRenderActor, (x, y, 60), (0, 0, 180), "Label_" + name[8:])
    comp = text.text_render
    comp.set_editor_property("text", str(da.get_editor_property("display_name")))
    comp.set_editor_property("world_size", 6.0)
    comp.set_editor_property("horizontal_alignment", unreal.HorizTextAligment.EHTA_CENTER)
    comp.set_editor_property("text_render_color", unreal.Color(235, 235, 235, 255))
    count += 1

world = sub.get_all_level_actors()[0].get_world()
world.get_world_settings().set_editor_property(
    "default_game_mode", unreal.EditorAssetLibrary.load_blueprint_class("/Game/Ashfall/Core/GameModes/BP_AshfallGameMode"))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log("ItemShowcase built with %d items" % count)
