# Setup

- Engine: UE 5.9 (`F:\UE5\UE_5.9`), Visual Studio 2022 toolchain.
- Git LFS required (`git lfs install`).
- Plugins `ModelContextProtocol`, `EditorToolset`, `AllToolsets` ship with the engine (Experimental) - nothing to commit.
- Build: `Engine\Build\BatchFiles\Build.bat AshfallEditor Win64 Development -Project=<repo>\Ashfall.uproject -WaitMutex`
  - If another UE editor of the same engine runs with Live Coding, add `-NoHotReloadFromIDE`.
- Steam: test App ID 480, NULL online subsystem is the default (PIE needs no Steam client).
