"""Gives DA_Item_Bandage the tag Item.Consumable.Medical (revive needs a medical item).

Run headless:
  UnrealEditor-Cmd.exe Ashfall.uproject -run=pythonscript -script=<abs path>/Set-BandageTag.py -unattended -nosplash -nullrhi
"""
import unreal

PATH = "/Game/Ashfall/Items/Medical/DA_Item_Bandage"
TAG = "Item.Consumable.Medical"

item = unreal.load_asset(PATH)
if not item:
    unreal.log_error("Set-BandageTag: asset not found: " + PATH)
else:
    before = str(item.get_editor_property("item_tags"))
    cont = unreal.GameplayTagContainer()
    cont.import_text('(GameplayTags=((TagName="%s")))' % TAG)
    item.set_editor_property("item_tags", cont)
    unreal.EditorAssetLibrary.save_asset(PATH)
    unreal.log("Set-BandageTag: %s -> %s (was %s)" % (PATH, str(item.get_editor_property("item_tags")), before))
