# ExternalAssets

Source files that do not belong in `Content/`. See `docs/FOLDER_STRUCTURE.md` section 6.

Pipeline: `AI_Raw/` -> clean up in Blender (checklist in `CLAUDE.md` section 6) -> save `.blend` in `Blender/` -> `gltfpack -noq` (never `-c`) -> `Export/<Feature>/` -> import into `Content/Ashfall/<Feature>/`.

`AI_Raw/` and `Audio_Raw/` are git-ignored: back them up locally. Record provenance (tool, version, prompt, date) in `docs/assets/PROVENANCE.md` / `docs/audio/PROVENANCE.md`.

One `.blend` per asset (never several assets in one file), named like the asset or the set it belongs to (`Blender/Weapons/Melee/FireAxe.blend`). `Tools/Blender/split_blends.py` does this when a script builds a whole set.
