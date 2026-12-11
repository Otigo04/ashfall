# Melee weapon set (Blender export)

Sources: one `.blend` per weapon in `ExternalAssets/Blender/Weapons/Melee/<Name>.blend` (static mesh, collision, skinned mesh, rig and both attack clips of that weapon). FBX files in `ExternalAssets/Export/Weapons/Melee/`.
Rebuild (run in Blender, in this order): `Tools/Blender/build_melee.py`, `anim_melee.py`, `export_melee.py`.
Status: **Crowbar imported into UE and used in M4d (2026-12-11, `Tools/Scripts/Make-Crowbar.py`, FBX materials kept, no palette yet). The other weapons are not imported.**

Existing melee weapons in the project (not rebuilt): Wooden Club, Smuggler's Cutlass, Stone Axe.

## Files per weapon
| File | Content |
|---|---|
| `SM_Weapon_<Name>.fbx` | static mesh + two convex `UCX_SM_Weapon_<Name>_01/02` boxes (pickups, dropped weapon) |
| `SK_Weapon_<Name>.fbx` | same mesh skinned to the shared one-bone skeleton `root` (for animated attacks) |
| `AS_<Name>_AttackLight.fbx`, `AS_<Name>_AttackHeavy.fbx` | baked animations, 60 fps, armature only |

## Weapons
| Asset | Size (cm) | Tris | Type |
|---|---|---|---|
| `FireAxe` | 101.5 x 3.8 x 31.4 | 356 | axe with pick |
| `Crowbar` | 88.1 x 3.1 x 10.4 | 508 | blunt tool, gentle claw and chisel end |
| `BaseballBat` | 86.0 x 7.1 x 7.1 | 568 | plain bat |
| `NailedBat` | 86.0 x 14.9 x 15.0 | 1016 | same bat with 8 nails |
| `Machete` | 60.3 x 2.6 x 8.7 | 540 | long blade |
| `Sledgehammer` | 87.4 x 21.6 x 10.0 | 392 | heavy blunt |
| `CombatKnife` | 30.3 x 2.8 x 4.9 | 352 | short blade |
| `PipeWrench` | 64.0 x 6.9 x 18.9 | 636 | Stillson style: hook jaw, sliding jaw with teeth, knurled nut |
| `Spear` | 181.1 x 2.8 x 10.0 | 680 | polearm |

## Orientation (all weapons)
Origin = grip centre. Long axis = +X (tip / head forward). Cutting edge or spike = +Z. Flat sides = +/-Y (+Y = left). Hold offsets (`AttachLocation`, `AttachForward`, `AttachUp`) are not tuned yet: adjust them in the data asset after the first in-engine test.

## Skeleton
One bone, `root`, at the grip (the mesh origin), identical for every weapon, so all `SK_Weapon_*` can share one skeleton asset and every clip works on every weapon. Bone axes equal the weapon axes: location is cm along X/Y/Z, rotation is roll (X), pitch (Y, positive = tip down) and yaw (Z, positive = tip to the left).
Hit sockets are not bones; add them in UE (suggested start/end of the damage area, cm in weapon space):
FireAxe (60,0,5)-(60,0,17), Crowbar (40,0,3)-(49,0,8), Bats (35,0,0)-(55,0,0), Machete (12,0,3)-(52,0,3), Sledgehammer (46.5,-10,0)-(46.5,10,0), CombatKnife (8,0,1)-(23.5,0,1), PipeWrench (30,0,5)-(30,0,13), Spear (100,0,0)-(128,0,0).

## Animations
Weapon-only motion: the hands follow the weapon in code. Clips start and end at rest.
| Clip | Motion | Frames (60 fps) | Hit window (s) |
|---|---|---|---|
| `FireAxe_AttackLight` | slash | 45 | 0.32 - 0.46 |
| `FireAxe_AttackHeavy` | overhead | 72 | 0.60 - 0.74 |
| `Crowbar_AttackLight` | slash | 36 | 0.25 - 0.37 |
| `Crowbar_AttackHeavy` | overhead | 60 | 0.50 - 0.62 |
| `BaseballBat_AttackLight` | slash | 36 | 0.25 - 0.37 |
| `BaseballBat_AttackHeavy` | wide sweep | 60 | 0.52 - 0.78 |
| `NailedBat_AttackLight` | slash | 39 | 0.27 - 0.40 |
| `NailedBat_AttackHeavy` | wide sweep | 63 | 0.55 - 0.82 |
| `Machete_AttackLight` | slash | 33 | 0.23 - 0.34 |
| `Machete_AttackHeavy` | diagonal chop | 54 | 0.45 - 0.58 |
| `Sledgehammer_AttackLight` | slash | 54 | 0.38 - 0.56 |
| `Sledgehammer_AttackHeavy` | overhead | 90 | 0.75 - 0.93 |
| `CombatKnife_AttackLight` | slash | 33 | 0.23 - 0.34 |
| `CombatKnife_AttackHeavy` | thrust | 48 | 0.37 - 0.53 |
| `PipeWrench_AttackLight` | slash | 39 | 0.27 - 0.40 |
| `PipeWrench_AttackHeavy` | overhead | 63 | 0.53 - 0.65 |
| `Spear_AttackLight` | thrust | 42 | 0.32 - 0.46 |
| `Spear_AttackHeavy` | wide sweep | 63 | 0.55 - 0.82 |

The hit window is the strike phase in which the weapon should be able to hurt; use it for the trace window or an anim notify. Peak hand speed in every clip is at most 6.8 m/s and peak rotation at most 1560 deg/s.

## Collision
Two convex `UCX_` boxes per weapon (handle and head or blade), inside the visual bounds. The nails of the bat are not part of the collision.

## Materials
Slots mirror the shared weapon instances: `M_W_Steel`, `M_W_SteelEdge`, `M_W_Grip`, `M_W_Brass`, `M_W_Bore`. Two are new and need material instances: `M_W_Wood` (shafts, bats, spear) and `M_W_Cloth` (wrapped grips, spear binding).

## Checked in Blender
Every part is a closed shell with outward normals and no zero-area faces. Collision boxes are inside the visual bounds. All 36 FBX files were re-imported and match the source: vertex count, size, collision count, single `root` bone, frame count. Animation peak speeds are measured, not estimated.

## To verify in UE
FBX axes and scale (export: Z up, -Y forward, FBX units scale, 1 m = 100 UU), `UCX_` detection on import, whether one shared skeleton accepts all nine skinned meshes, hold offsets, and that two-handed weapons (spear, sledgehammer, fire axe) get a sensible support hand position. The code has no melee system yet, so nothing plays these clips so far.
