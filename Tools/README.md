# Tools

PowerShell scripts for Windows, run from the repo root:

| Script | Purpose |
|---|---|
| `Scripts/Create-FolderStructure.ps1 [-Scope M1\|All] [-WhatIf]` | Creates the folder layout from `docs/FOLDER_STRUCTURE.md` |
| `Scripts/Build-Editor.ps1 [-EnginePath ...] [-AllowParallelEditor]` | Builds `AshfallEditor Win64 Development` |
| `Scripts/Run-ListenServer.ps1` | Starts host (`?listen`) and a client as standalone instances |
| `Scripts/Check-NoPlayerIndex0.ps1` | Fails if `GetPlayerCharacter(0)` and similar appear in `Source/` |
| `Scripts/Optimize-Gltf.ps1` | gltfpack wrapper (`-noq` always) |

Example: `powershell -ExecutionPolicy Bypass -File Tools\Scripts\Build-Editor.ps1`
