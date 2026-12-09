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
| `NS_` | Niagara System | `UCX_` | Collision mesh (Blender export) |

## C++ prefixes
`A` Actor, `U` UObject/Component, `F` struct, `E` enum, `I` interface, `b` bool.
Network functions: `Server_`, `Client_`, `Multicast_`, `OnRep_`.

## Folders
- Source: `Source/Ashfall/{Core,Player,Survival,Inventory,Combat,AI,Building,Save,UI,_Dev}` - header and cpp side by side per feature folder; include as `"Core/AshfallLog.h"`. `_Dev` = temporary placeholders.
- Content: `Content/Ashfall/{Characters,Items,Environment,UI,Maps,Audio,Materials,Data,_Dev}`.

## Collision channels (Config/DefaultEngine.ini)
| Name | Slot | Kind | Default |
|---|---|---|---|
| `Interact` | `ECC_GameTraceChannel1` | Trace | Ignore |
| `Weapon` | `ECC_GameTraceChannel2` | Trace | Ignore |
| `BuildPiece` | `ECC_GameTraceChannel3` | Object | Block |

## Gameplay tag roots
`Item.*`, `Faction.{Trader,Neutral,Bandit}`, `Quest.Objective.*`, `Noise.*` (Config/DefaultGameplayTags.ini).
