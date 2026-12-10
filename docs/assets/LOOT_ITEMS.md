# Loot items for M3 (Blender export)

Sources: one `.blend` per item in `ExternalAssets/Blender/Items/<Category>/SM_Item_<Name>.blend` (body, lid or cap, collision, open and close actions). FBX files in `ExternalAssets/Export/Items/<Category>/`, one per mesh.
Rebuild (run in Blender, in this order): start from an empty file, `Tools/Blender/build_items.py`, optionally `preview_items.py` (video), then `export_items.py` (it ends in the last item file, so run it last).
Status: **imported into UE** (2026-12-10, `Tools/Scripts/Import-LootItems.py`, see `docs/milestones/M3_Vitals_Inventar_Interaktion.md`): meshes, `M_Item_*` materials in `Items/Common`, and `DA_Item_<Folder>_<Name>` data assets in `Content/Ashfall/Items/<Folder>`. Lids and caps are `WorldParts` of the data asset. Still open: `T_Icon_Item_*` icons, the code that plays the open motion, simple collision (the `UCX_` boxes are not taken over by the import).

## Conventions
Real-world size in cm, Z up, label towards -Y. Origin of the body = bottom centre of the assembled item (standing items stand on it, lying items rest on it). One convex `UCX_` box per mesh.

## Things that open are separate meshes
The body is hollow, so you can look inside (bandage rolls in the first aid kit, sauce in the bean can, sardines in the fish tin, rounds in the ammo box, a battery in the flashlight). The lid or cap is its **own mesh** `SM_Item_<Name>_Lid` or `_Cap` with its own FBX and its own `UCX_` box. Its **origin is the hinge or attach point**, so in UE it can be attached at that point and rotated or removed. The attach point relative to the body origin is the `pivot` below.
Each piece has two keyed actions in its `.blend` (30 fps): `AN_<Name>_<Lid|Cap>_Open` and `_Close` (the reverse). The keys are also stored as JSON in the custom property `motion` of the piece (seconds, offset in cm, rotation in degrees, relative to the rest pose), so the motion can be rebuilt as a timeline or curve in UE.

| Piece | Pivot (cm, in body space) | Motion | Open (s) |
|---|---|---|---|
| `SM_Item_CannedBeans_Lid` | (-3.6, 0, 10.5) hinge edge | ring pull: peels back about Y, 155 degrees | 1.1 |
| `SM_Item_CannedFish_Lid` | (5.2, 0, 2.4) hinge edge | ring pull: peels back about Y, 155 degrees | 1.1 |
| `SM_Item_WaterBottle_Cap` | (0, 0, 18.1) | unscrews two turns about Z while rising, lifts away | 1.55 |
| `SM_Item_Canteen_Cap` | (0, 0, 18.0) | same | 1.55 |
| `SM_Item_Painkillers_Cap` | (0, 0, 8.6) | same | 1.55 |
| `SM_Item_Antibiotics_Cap` | (0, 0, 8.6) | same | 1.55 |
| `SM_Item_Flashlight_Cap` | (-7.7, 0, 3.0) tail end | unscrews two turns about X, slides away | 1.55 |
| `SM_Item_FirstAidKit_Lid` | (0, 0.1, 6.5) | lifts off, moves 26 cm sideways, is put down | 1.7 |
| `SM_Item_Ammo556_Lid` | (0, 0, 3.0) | lifts off, moves 18 cm sideways, is put down | 1.7 |
| `SM_Item_Lighter_Lid` | (0, 0.6, 3.7) hinge | flips open about X, 113 degrees with a small bounce | 0.5 |

## Items (assembled size including lid, triangles of all meshes of the item)
| Asset | Category | Size (cm) | Tris |
|---|---|---|---|
| `SM_Item_CannedBeans` | Food | 7.3 x 7.3 x 10.8 | 652 |
| `SM_Item_CannedFish` | Food | 10.5 x 7.0 x 2.8 | 504 |
| `SM_Item_EnergyBar` | Food | 14.8 x 4.8 x 1.2 | 188 |
| `SM_Item_WaterBottle` | Drink | 6.3 x 6.3 x 19.8 | 648 |
| `SM_Item_Canteen` | Drink | 10.0 x 6.5 x 19.4 | 372 |
| `SM_Item_FirstAidKit` | Medical | 22.4 x 15.6 x 9.6 | 568 |
| `SM_Item_Painkillers` | Medical | 4.2 x 4.2 x 10.1 | 528 |
| `SM_Item_Antibiotics` | Medical | 4.2 x 4.2 x 10.1 | 528 |
| `SM_Item_RopeCoil` | Materials | 20.6 x 15.9 x 3.8 | 620 |
| `SM_Item_ScrapMetal` | Materials | 17.6 x 17.3 x 4.7 | 248 |
| `SM_Item_NailBundle` | Materials | 8.0 x 1.2 x 1.3 | 584 |
| `SM_Item_WoodPlank` | Materials | 59.9 x 9.0 x 3.5 | 176 |
| `SM_Item_DuctTape` | Materials | 9.8 x 9.8 x 4.8 | 256 |
| `SM_Item_Flashlight` | Tools | 17.4 x 6.0 x 6.0 | 1092 |
| `SM_Item_Lighter` | Tools | 3.8 x 1.7 x 5.4 | 236 |
| `SM_Item_Battery` | Tools | 3.4 x 3.4 x 6.3 | 216 |
| `SM_Item_Ammo556` | Ammo | 15.4 x 8.0 x 4.3 | 992 |

The two pill bottles share one build function (white with red cap, amber with white cap). The magazines and the casing of the 5.56 set are in `M4_WEAPON.md`.

## Material slots
Reused from the existing items (`SM_Item_Ammo9mm`, `SM_Item_Bandage`): `M_Item_Card`, `M_Item_Label`, `M_Item_Stripe`, `M_Item_Brass`, `M_Item_Cloth`, `M_Item_Red`.
New, need a material or instance in UE: `M_Item_Tin`, `M_Item_Plastic`, `M_Item_PlasticClear` (bottles), `M_Item_Amber`, `M_Item_Wood`, `M_Item_WoodDark`, `M_Item_Rope`, `M_Item_Rubber`, `M_Item_Glass` (flashlight lens), `M_Item_Tape`.

## Checked in Blender
Every part is a closed shell with outward normals and no zero-area faces; every joined mesh has no open edges. Hollow bodies and lids are real shells (rim, inner walls, inner floor). The collision box of each mesh is inside its bounds. All 27 FBX files were re-imported and match the source in vertex count, size, material slot count and collision count. In every `.blend` the lid sits at its pivot and its Open action moves it. Items are not welded across parts, so touching parts do not create non-manifold edges.
