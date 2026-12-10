# M4 weapon set (Blender export)

Source: `ExternalAssets/Blender/Weapons/SK_M4.blend`. FBX files in `ExternalAssets/Export/Weapons/`. Rebuild: `Tools/Blender/build_m4.py`, then `anim_m4.py`, then `export_m4.py` (run in Blender). Status: **not yet imported or tested in UE**.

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
