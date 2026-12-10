"""Sets AllowedSlots (and the flashlight tag) on the item data assets.

Run headless:
  UnrealEditor-Cmd.exe Ashfall.uproject -run=pythonscript -script=Tools/Scripts/Set-ItemEquipSlots.py -unattended -nosplash -nullrhi
"""
import unreal

SLOT = unreal.AshfallEquipSlot
# asset name -> (slots, optional extra tag). Melee items follow with M4.
TABLE = {
    "DA_Item_Tools_Flashlight": ([SLOT.SECONDARY], "Item.Tool.Flashlight"),
    "DA_Item_Pistol": ([SLOT.PISTOL], None),
    "DA_Item_SMG": ([SLOT.BACK], None),
}

registry = unreal.AssetRegistryHelpers.get_asset_registry()
by_name = {}
for data in registry.get_assets_by_class(unreal.AshfallItemDefinition.static_class().get_class_path_name(), True):
    by_name[str(data.asset_name)] = data

for name, (slots, extra_tag) in TABLE.items():
    data = by_name.get(name)
    if not data:
        unreal.log_warning("missing " + name)
        continue
    asset = data.get_asset()
    asset.modify()
    asset.set_editor_property("allowed_slots", slots)
    if extra_tag:
        tags = asset.get_editor_property("item_tags")
        text = '(GameplayTags=((TagName="Item.Tool"),(TagName="%s")))' % extra_tag
        tags.import_text(text)
        asset.set_editor_property("item_tags", tags)
    unreal.EditorAssetLibrary.save_asset(data.package_name, only_if_is_dirty=False)
    unreal.log("set %s -> %s" % (name, [str(s) for s in asset.get_editor_property("allowed_slots")]))
