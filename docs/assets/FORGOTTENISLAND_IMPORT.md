# ForgottenIsland import

Ashfall took over the prototype **ForgottenIsland** (UE 5.8, `Documents/Unreal Projects/ForgottenIsland 5.8`) on 2026-12-09, as agreed with Orhan: everything except the other maps. The original project stays untouched as a reference.

## Status: ALPHA, single-player, not replicated

The imported gameplay code was written for single player. It breaks CLAUDE.md rules (server authority, no `GetPlayerCharacter(0)`, replication) on purpose, to have something playable now:

| System | Where | To do |
|---|---|---|
| Player character, camera (mouse-wheel zoom), `T` time control | `Source/Ashfall/Player`, `Content/Ashfall/Characters/Player`, `Lighting/TimeOfDay` | M2/M3: replicate, per-player camera |
| Grid inventory, pickups, loot, body search (F / Tab / R) | `Source/Ashfall/Inventory`, `Interaction`, `UI` | M3/M4: server-owned inventory, RPC for move/drop/use |
| Weapons (pistol, SMG), health, ragdoll, blood | `Source/Ashfall/Combat` | M4: server-side hit validation |
| Enemy AI (Raider, Marksman), barks, routines | `Source/Ashfall/AI`, `Content/Ashfall/Survivors/Bandit` | M4+: server-only AI |
| Audio subsystem (footsteps, impacts) | `Source/Ashfall/Audio`, `Content/Ashfall/Audio/SFX` | keep |

Architecture notes of the original: `Docs/Systems_Inventory.md`, `Docs/Systems_Combat_And_Enemies.md` in the ForgottenIsland project.

## What was renamed

- C++ module `ForgottenIsland` -> `Ashfall`; every class/struct/enum `FI*` -> `Ashfall*` (`UFIInventoryComponent` -> `UAshfallInventoryComponent`). Folders follow `Source/Ashfall/<System>/`.
- Self-test switches: `-FIWeaponTest`, `-FITest*` -> `-AshfallWeaponTest`, `-AshfallTest{AI,Combat,Hands,Hunt,Inventory,Life,Motion}`. They need a map with exactly **one** Raider and **one** Marksman; the warehouse map has 10 enemies, so copy it for tests.
- Log categories (`LogFI*`) and the `[FIAI]` tag in a few log strings are unchanged (cosmetic, rename later).
- Blueprint assets keep their legacy names (`BP_FIGameMode`, `BP_FIPlayerController`, `BP_FIHUD`, `BP_IslandHero`) so nothing breaks; rename them in M2 together with the real framework classes.

## Where the content went

| ForgottenIsland | Ashfall (`/Game/Ashfall/...`) |
|---|---|
| `Dev/Warehouse` (meshes, materials) | `Environment/Warehouse` |
| `Dev/Warehouse/Maps` | `Maps/Dev` (`L_Warehouse_TestScene`) |
| `Dev` (debug input) | `_Dev/Debug` |
| `Audio/*` | `Audio/SFX/{Combat,Footsteps,Weapons}` |
| `Blueprints`, `World` (time of day) | `Lighting/TimeOfDay` |
| `Character/*`, `Character/Input` | `Characters/Player`, `Core/Input` |
| `Characters/Mannequins` | `Characters/Mannequins` |
| `Combat/Blood` | `VFX/Combat/Blood` |
| `Core/BP_FI*` | `Core/{GameModes,Controllers,HUD}` |
| `Enemies` | `Survivors/Bandit` |
| `Items`, `Items/_Shared` | `Items`, `Items/Common` |
| `Materials`, `Meshes` (island) | `Environment/Island/{Materials,Meshes}` |
| `UI` | `UI` |
| `Weapons/{Pistol,SMG}` | `Weapons/Firearms/{Pistol,SMG}` |
| `Weapons/{Cutlass,StoneAxe,WoodenClub}` | `Weapons/Melee/...` |
| `ThirdPerson`, `Input/Touch` | `_Dev/ThirdPerson` (template leftovers, delete in M2) |

Not taken over: the other maps (island etc.). Their assets under `Environment/Island` are only what the warehouse scene and the player depend on.

## Art style

The whole game follows the warehouse scene: low poly but detailed, one shared `M_WH_LowPoly` master material with colour instances.

## Config taken over

`DefaultEngine.ini`: Lumen GI/reflections, virtual shadow maps, Substrate, DX12 SM6 (no hardware ray tracing), `RecastNavMesh RuntimeGeneration=Dynamic` (enemy cover search). `DefaultGame.ini`: always-cook directories for weapon effects, weapon sounds and player hand meshes (loaded by path from C++).

## Provenance

Assets were authored in ForgottenIsland by Orhan with Claude (Blender MCP, generated audio). The Mannequin meshes/animations are Epic's UE5 sample content (Epic Content License). Per-asset provenance: see `docs/assets/PROVENANCE.md` and `docs/audio/PROVENANCE.md`.

## How it was done (for the record)

1. C++ copied with the rename above; `/Game/` paths in C++ rewritten.
2. Packages copied to their original `/Game/...` paths, then moved in the editor (`AssetTools.rename_assets`, 653 assets) with temporary `[CoreRedirects]` for classes and packages.
3. Every asset re-saved, redirectors removed, temporary redirects deleted from `DefaultEngine.ini`. Check afterwards: all 656 assets load, all Blueprints compile, the warehouse map starts with `BP_FIGameMode`, the AI runs.
4. Pitfall found: `EditorAssetLibrary.delete_asset` on an old redirector path deletes the *moved* asset. Never do that.
