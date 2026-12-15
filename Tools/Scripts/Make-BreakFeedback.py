"""Imports the wood sounds and wires the break feedback of M6c into the data assets.

Run it inside the open editor (python tool of the editor MCP), after Tools/Scripts/Make-WoodSounds.py:
    ns = {}; exec(open(r"<repo>/Tools/Scripts/Make-BreakFeedback.py").read(), ns); await ns["main"](call_tool)
Imports SourceArt/Building/Sounds/*.wav to /Game/Ashfall/Audio/SFX/Building and fills the Break profile of
DA_Barricade_Door, DA_Barricade_Window and DA_BuildPiece_WoodFence. Safe to run again.
"""
import json
import os

import unreal

SOUND_DIR = "/Game/Ashfall/Audio/SFX/Building"
HITS = ["SW_Wood_Hit_01", "SW_Wood_Hit_02", "SW_Wood_Hit_03"]
BREAKS = ["SW_Wood_Break_01", "SW_Wood_Break_02"]
SPLINTER_COLOR = {"R": 0.28, "G": 0.17, "B": 0.08, "A": 1.0}

# (asset, Break profile values): doors and windows are sturdier boards than a garden fence
TARGETS = {
    "/Game/Ashfall/Building/DA_Barricade_Door": {"SplintersPerHit": 6, "SplintersPerBreak": 24, "SplinterSizeCm": 18.0, "StandOffsetCm": 110.0},
    "/Game/Ashfall/Building/DA_Barricade_Window": {"SplintersPerHit": 5, "SplintersPerBreak": 18, "SplinterSizeCm": 16.0, "StandOffsetCm": 110.0},
    "/Game/Ashfall/Building/DA_BuildPiece_WoodFence": {"SplintersPerHit": 6, "SplintersPerBreak": 26, "SplinterSizeCm": 18.0, "StandOffsetCm": 100.0},
}
PROPERTY_OF = {
    "DA_Barricade_Door": "Break",
    "DA_Barricade_Window": "Break",
    "DA_BuildPiece_WoodFence": "Break",
}


def import_sounds():
    wav_dir = os.path.join(unreal.Paths.project_dir(), "SourceArt", "Building", "Sounds")
    tasks = []
    for name in HITS + BREAKS:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(wav_dir, name + ".wav"))
        task.set_editor_property("destination_path", SOUND_DIR)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in HITS + BREAKS:
        if not unreal.EditorAssetLibrary.does_asset_exist("%s/%s" % (SOUND_DIR, name)):
            raise RuntimeError("sound not imported: " + name)


def ref(name):
    return "%s/%s.%s" % (SOUND_DIR, name, name)


async def main(call_tool):
    import_sounds()
    for path, values in TARGETS.items():
        asset_name = path.split("/")[-1]
        profile = dict(values)
        profile["HitSounds"] = [ref(n) for n in HITS]
        profile["BreakSounds"] = [ref(n) for n in BREAKS]
        profile["SplinterColor"] = SPLINTER_COLOR
        ok = await call_tool("EditorToolset.ObjectToolset.SetProperties", instance={"refPath": "%s.%s" % (path, asset_name)},
                             values=json.dumps({PROPERTY_OF[asset_name]: profile}))
        if not ok:
            raise RuntimeError("could not set the break profile on " + path)
        unreal.EditorAssetLibrary.save_asset(path)
        unreal.log_warning("BreakFeedback: %s done" % asset_name)
