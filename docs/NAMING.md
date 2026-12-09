# Naming & Folder Conventions

Source of truth: `CLAUDE.md` section 3. Engine units: 1 UU = 1 cm.

## Asset prefixes
| Prefix | Type | Prefix | Type |
|---|---|---|---|
| `BP_` | Blueprint | `T_` | Texture |
| `WBP_` | UI widget | `DA_` | Data Asset |
| `ABP_` | Animation Blueprint | `DT_` | Data Table |
| `SM_` | Static Mesh | `IA_` | Input Action |
| `SK_` | Skeletal Mesh | `IMC_` | Input Mapping Context |
| `M_` | Master Material | `L_` | Level |
| `MI_` | Material Instance | `MPC_` | Material Parameter Collection |
| `NS_` | Niagara System | `UCX_` | Collision mesh (Blender/import file only) |
| `AM_` | Anim Montage | `AS_` | Anim Sequence |
| `BS_` | Blend Space | `CR_` | Control Rig |
| `SKEL_` | Skeleton | `PHYS_` | Physics Asset |
| `MF_` | Material Function | `CV_` | Curve |
| `BPI_` | Blueprint Interface | `E_` / `F_` | Blueprint enum / struct |
| `W_` | Sound Wave | `MS_` | MetaSound |
| `SC_` | Sound Class | `ATT_` | Attenuation |

## C++ prefixes
`A` Actor, `U` UObject/Component, `F` struct, `E` enum, `I` interface, `b` bool.
Network functions: `Server_`, `Client_`, `Multicast_`, `OnRep_`.

## Folders
- Source: `Source/Ashfall/{Core,Player,Survival,Inventory,Combat,AI,Building,Save,UI,_Dev}` - header and cpp side by side per feature folder; include as `"Core/AshfallLog.h"`. `_Dev` = temporary placeholders.
- Content: see `docs/FOLDER_STRUCTURE.md` (feature-based under `Content/Ashfall/`).

## Collision channels (Config/DefaultEngine.ini)
| Name | Slot | Kind | Default |
|---|---|---|---|
| `Interact` | `ECC_GameTraceChannel1` | Trace | Ignore |
| `Weapon` | `ECC_GameTraceChannel2` | Trace | Ignore |
| `BuildPiece` | `ECC_GameTraceChannel3` | Object | Block |

## Gameplay tag roots
`Item.*`, `Faction.{Trader,Neutral,Bandit}`, `Quest.Objective.*`, `Noise.*` (Config/DefaultGameplayTags.ini).

## Schema
`<Prefix>_<Category>_<Name>_<Variant>`, e.g. `SM_Prop_Crate_A`, `DA_Item_Food_CannedBeans`, `BP_Zombie_Walker`, `W_SFX_Footstep_Gravel_03`. Variants `_A/_B` or `_01`. Asset names are unique project-wide. No spaces, umlauts or special characters.

Full folder rules: `docs/FOLDER_STRUCTURE.md`.
