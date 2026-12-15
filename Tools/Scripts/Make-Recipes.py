"""Creates the first crafting recipes (DA_Recipe_*) in /Game/Ashfall/Crafting. Safe to run again (existing recipes are updated).
The recipes still have to be listed in Config/DefaultGame.ini ([/Script/Ashfall.AshfallCraftingSettings] +Recipes=...).

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-Recipes.py -unattended -nullrhi
"""
import unreal

RECIPE_DIR = "/Game/Ashfall/Crafting"
SCRAP = "/Game/Ashfall/Items/Materials/DA_Item_Materials_ScrapMetal"
TAPE = "/Game/Ashfall/Items/Materials/DA_Item_Materials_DuctTape"
NAILS = "/Game/Ashfall/Items/Materials/DA_Item_Materials_NailBundle"
CROWBAR = "/Game/Ashfall/Items/Melee/DA_Item_Crowbar"

# name, display, description, inputs [(item, count)], output, output count, seconds, tool
RECIPES = [
    ("DA_Recipe_Nails", "Nails", "Cut and straighten scrap metal into nails.", [(SCRAP, 1)], NAILS, 10, 4.0, True),
    ("DA_Recipe_Crowbar", "Crowbar", "Bend and weld scrap into a lever that opens doors and heads.", [(SCRAP, 3), (TAPE, 1)], CROWBAR, 1, 8.0, True),
]

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets.make_directory(RECIPE_DIR)


def load(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError("missing asset: " + path)
    return asset


def tag(name):
    value = unreal.GameplayTag()
    value.import_text('(TagName="%s")' % name)
    return value


for name, display, description, inputs, output, count, seconds, needs_hammer in RECIPES:
    path = "%s/%s" % (RECIPE_DIR, name)
    recipe = unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, RECIPE_DIR, unreal.AshfallRecipe, unreal.DataAssetFactory())
    recipe.set_editor_property("display_name", display)
    recipe.set_editor_property("description", description)
    costs = []
    for item, amount in inputs:
        cost = unreal.AshfallBuildCost()
        cost.set_editor_property("item", load(item))
        cost.set_editor_property("count", amount)
        costs.append(cost)
    recipe.set_editor_property("inputs", costs)
    recipe.set_editor_property("output_item", load(output))
    recipe.set_editor_property("output_count", count)
    recipe.set_editor_property("craft_seconds", seconds)
    recipe.set_editor_property("station_tag", tag("Station.Workbench"))
    if needs_hammer:
        recipe.set_editor_property("tool_tag", tag("Item.Tool.Hammer"))
    assets.save_asset(path, only_if_is_dirty=False)
    unreal.log("Recipe %s ready" % name)
