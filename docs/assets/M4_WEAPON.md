# M4 weapon set (Blender export)

Sources: one `.blend` per model in `ExternalAssets/Blender/Weapons/M4/` (`SK_M4`, `SK_M4_ExtMag` with rig and animations, `SM_M4_Magazine`, `SM_M4_ExtendedMagazine`, `SM_M4_Suppressor`, `SM_M4_RedDot`). FBX files in `ExternalAssets/Export/Weapons/`. Rebuild: `Tools/Blender/build_m4.py`, then `anim_m4.py`, then `export_m4.py` (run in Blender). Status: **not yet imported or tested in UE**.

## Files
| File | Type | Origin / notes |
|---|---|---|
| `SK_M4.fbx` | skeletal mesh + skeleton | standard magazine skinned to bone `magazine`; origin = top of pistol grip, +X = muzzle |
| `SK_M4_ExtMag.fbx` | skeletal mesh | same skeleton, extended magazine skinned instead. Import with the skeleton of `SK_M4` |
| `SM_M4_Magazine.fbx` | static mesh | origin = magazine attach point (= bone `magazine`), for hand/dropped magazine |
| `SM_M4_ExtendedMagazine.fbx` | static mesh | same origin as above |
| `SM_M4_Suppressor.fbx` | static mesh | origin = barrel mount, attach to bone `attach_muzzle`. Muzzle point at the tip: bone `muzzle_suppressed` |
| `SM_M4_RedDot.fbx` | static mesh | simple hollow-tube red dot sight (open bore, glass lenses, dot on the front lens); origin = base centre, attach to bone `attach_sight` (top of the carry handle) |
| `AS_M4_Fire / FireLast / Reload / ReloadEmpty.fbx` | animations | 60 fps, armature only |

## Skeleton
`root`, `bolt`, `charging_handle`, `eject`, `magazine`, `muzzle`, `trigger`, plus sockets `attach_muzzle`, `muzzle_suppressed`, `attach_sight`. All bones point along +Y, so bone axes equal weapon axes (+X muzzle, +Z up).
`muzzle` and `eject` are the names `AshfallWeaponComponent` already looks up. A suppressed muzzle flash needs the socket moved to `muzzle_suppressed` (the code only reads `muzzle`).

## Animations
Weapon-only: bolt, trigger, charging handle, magazine. Recoil, weapon sway and hands stay in code (`KickBack`, `ReloadPose`, `ReloadMotion`), so `root` is not animated.
- `Fire` (12 frames): trigger pull, bolt carrier 4 cm back and forward.
- `FireLast`: like `Fire`, bolt stays locked back (4 cm).
- `Reload` (2.0 s): magazine out, hidden (scale 0.0001) while it drops and the new one is fetched, back in.
- `ReloadEmpty` (2.0 s): starts with the bolt locked back; charging handle 4 cm back and forward between 1.3 and 1.45 s, bolt closes at 1.45 s.

Suggested `DA_Weapon_M4` values (cm, weapon space, +X forward): `MagOutTime 0.27`, `MagDropTime 0.46`, `MagInHandTime 0.66`, `MagHandoverTime 0.99`, `MagSeatTime 1.12`, `SlideTime 1.45`, `ChargeStartTime 1.3`, `ChargeEndTime 1.4`, `ChargePull 4`, `ReloadDuration 2.0`, `MagDropOffset (4.8, 0, -21)`, `MagHandoverOffset (2.4, 0, -10.5)`.
With the extended magazine, set `bHandPullsMagazine = true` (it is 18.6 cm long).

## Materials
Slots mirror the shared weapon instances: `M_W_Steel`, `M_W_SteelEdge`, `M_W_Polymer`, `M_W_Grip`, `M_W_Bore`, `M_W_Bright`. The red dot adds `M_W_Glass` (translucent lenses, new) and `M_W_Dot` (already exists as `MI_W_Dot`).

## To verify in UE
FBX axes and scale (export: Z up, -Y forward, FBX units scale, 1 m = 100 UU), bone orientation of the sockets, and that zero-scale magazine keys hide the skinned magazine.

## Ammo and loot items (5.56 x 45)
Sources: one `.blend` per model in `ExternalAssets/Blender/Items/Ammo/` (`SM_Item_MagM4`, `SM_Item_MagM4Ext`; the ammo box is in `LOOT_ITEMS.md`) and `ExternalAssets/Blender/Weapons/Shared/SM_Casing_556.blend`. Rebuild: `Tools/Blender/build_ammo.py`, then `export_ammo.py` (run in Blender).
| Asset | Path | Size (cm) | Tris | Notes |
|---|---|---|---|---|
| `SM_Item_Ammo556` | `Export/Items/Ammo/` | 15.4 x 8.0 x 4.3 | 992 | moved to `LOOT_ITEMS.md`: cardboard box with 14 rounds inside and a separate lid (`SM_Item_Ammo556_Lid`) |
| `SM_Item_MagM4` | `Export/Items/Ammo/` | 13.6 x 10.8 x 2.6 | 884 | loaded standard magazine lying on its side, two rounds visible at the feed end; origin = bottom centre; `UCX_` box |
| `SM_Item_MagM4Ext` | `Export/Items/Ammo/` | 20.1 x 13.3 x 2.6 | 1140 | same for the extended magazine |
| `SM_Casing_556` | `Export/Weapons/Shared/` | 4.5 x 0.9 x 0.9 | 152 | spent case for the ejection FX (next to `SM_Casing_9mm`); origin = centre, long axis +X; no collision |

Slots: the box uses the same slots as `SM_Item_Ammo9mm` (`M_Item_Card`, `M_Item_Label`, `M_Item_Stripe`, `M_Item_Brass`). Magazines and casing use the weapon slots (`M_W_Steel`, `M_W_SteelEdge`, `M_W_Polymer`, `M_W_Brass`, `M_W_Copper`, `M_W_Bore`).
Not made in Blender: `DA_Item_*` data assets (stack size and weight: compare with `DA_Item_Ammo9mm`), `T_Icon_Item_*` icons, and the `CasingMesh` hookup in `DA_Weapon_M4`. For the held or dropped magazine in reloads use `SM_M4_Magazine` / `SM_M4_ExtendedMagazine` (origin = attach point), not the lying loot items.

