"""Creates DA_NoiseProfile (range per noise kind) and sets the noise tag on the firearm definitions.

Run headless (editor closed), SCRIPT must be an absolute path:
  UnrealEditor-Cmd.exe <abs>/Ashfall.uproject -run=pythonscript -script=<abs>/Tools/Scripts/Make-NoiseProfile.py -unattended -nullrhi

The profile is assigned in Config/DefaultGame.ini ([/Script/Ashfall.AshfallCombatSettings] NoiseProfile), not here.
Safe to run again: the asset is rewritten, the weapon tags are set again.
"""
import unreal

DIR = "/Game/Ashfall/Data"
NAME = "DA_NoiseProfile"

# (tag, range in cm, loudness)
ENTRIES = [
    ("Noise.Gunshot", 3500, 1.0),          # parent: any gun without an entry of its own
    ("Noise.Gunshot.Pistol", 3000, 1.0),
    ("Noise.Gunshot.Smg", 4500, 1.0),
    ("Noise.Reload", 600, 1.0),
    ("Noise.Melee", 500, 1.0),
    ("Noise.Footstep.Sprint", 900, 1.0),
    ("Noise.Item.Drop", 300, 1.0),
    ("Noise.Hammer", 1500, 1.0),            # boarding up: carries farther than a swing, nails are loud
]

# weapon definition -> noise tag
WEAPONS = {
    "/Game/Ashfall/Weapons/Firearms/Pistol/DA_Weapon_Pistol": "Noise.Gunshot.Pistol",
    "/Game/Ashfall/Weapons/Firearms/SMG/DA_Weapon_SMG": "Noise.Gunshot.Smg",
}


def make_tag(name):
    tag = unreal.GameplayTag()
    tag.import_text(name) if hasattr(tag, "import_text") else None
    try:
        tag.set_editor_property("tag_name", name)
    except Exception:
        pass
    return tag


unreal.EditorAssetLibrary.make_directory(DIR)
path = "%s/%s" % (DIR, NAME)
if unreal.EditorAssetLibrary.does_asset_exist(path):
    profile = unreal.load_asset(path)
else:
    profile = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DIR, unreal.AshfallNoiseProfile, unreal.DataAssetFactory())

entries = []
for tag, rng, loud in ENTRIES:
    e = unreal.AshfallNoiseEntry()
    e.set_editor_property("kind", make_tag(tag))
    e.set_editor_property("range_cm", float(rng))
    e.set_editor_property("loudness", float(loud))
    entries.append(e)
profile.set_editor_property("entries", entries)
unreal.EditorAssetLibrary.save_asset(path)

for asset_path, tag in WEAPONS.items():
    weapon = unreal.load_asset(asset_path)
    if not weapon:
        unreal.log_warning("weapon definition not found: " + asset_path)
        continue
    weapon.set_editor_property("noise_tag", make_tag(tag))
    unreal.EditorAssetLibrary.save_asset(asset_path)

# read back, so a tag that did not take shows up in the log
back = unreal.load_asset(path).get_editor_property("entries")
unreal.log("NoiseProfile written: %s" % ", ".join("%s=%d" % (str(e.get_editor_property("kind").get_editor_property("tag_name")),
                                                               e.get_editor_property("range_cm")) for e in back))
for asset_path in WEAPONS:
    w = unreal.load_asset(asset_path)
    unreal.log("NoiseTag %s = %s" % (asset_path.split("/")[-1], w.get_editor_property("noise_tag").get_editor_property("tag_name")))
