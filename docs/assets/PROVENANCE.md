# Asset provenance (AI-generated and third-party)

Needed for the Steam AI-content disclosure. One row per asset.

| Asset (UE name) | Generator / tool + version | Prompt / source | Date | Cleanup (Blender) | Notes |
|---|---|---|---|---|---|
| `SM_Prop_Crate_A` | Blender 4.3 + MCP for Blender (procedural, no AI generator) | Hand-built by script: 0.8 m crate, UCX box | 2026-12-10 | n/a (built clean); gltfpack 1.3 `-noq` | Pipeline test asset; placeholder material `M_Placeholder_Wood`, no palette yet |
| `SK_M4`, `SK_M4_ExtMag` | Blender 4.3 + MCP for Blender (procedural from side-view reference photo, no AI generator) | Built by script from `M4A1 schwarz.jpg`; one skeleton, 10 bones | 2026-12-10 | n/a (built clean; script validates closed shells and outward normals) | ~4.4k / 4.6k tris; slots mirror shared `MI_W_*`; see `docs/assets/M4_WEAPON.md`; not yet tested in UE |
| `SM_M4_Magazine`, `SM_M4_ExtendedMagazine` | Blender 4.3 + MCP for Blender (procedural) | Standard and extended magazine, origin = attach point | 2026-12-10 | n/a | ~0.5k / 0.8k tris |
| `SM_M4_Suppressor`, `SM_M4_RedDot` | Blender 4.3 + MCP for Blender (procedural) | Modular attachments, origin = mount point | 2026-12-10 | n/a | ~0.3k / 0.7k tris; red dot is a hollow tube (see-through), needs new `MI_W_Glass` |
| `AS_M4_Fire`, `AS_M4_FireLast`, `AS_M4_Reload`, `AS_M4_ReloadEmpty` | Blender 4.3 + MCP for Blender (hand-keyed by script) | Weapon-only bone animation, 60 fps | 2026-12-10 | n/a | timing matched to `UAshfallWeaponDefinition` defaults |
| `SM_Weapon_` / `SK_Weapon_` FireAxe, Crowbar, BaseballBat, NailedBat, Machete, Sledgehammer, CombatKnife, PipeWrench, Spear | Blender 4.3 + MCP for Blender (procedural, no AI generator) | Built by `Tools/Blender/build_melee.py`; designs chosen by Claude, not based on a reference image | 2026-12-10 | n/a (built clean; script validates closed shells, outward normals, UCX inside bounds; FBX round-trip checked) | 0.35k to 1.0k tris each; `UCX_` boxes on the SM files; new slots `M_W_Wood`, `M_W_Cloth`; see `docs/assets/MELEE_WEAPONS.md`; not yet tested in UE |
| `AS_<Weapon>_AttackLight` / `AttackHeavy` (9 weapons, 18 clips) | Blender 4.3 + MCP for Blender (hand-keyed by script) | `Tools/Blender/anim_melee.py`; one-bone skeleton, 60 fps, weapon-only motion | 2026-12-10 | n/a | peak hand speed measured and capped; hit windows in `MELEE_WEAPONS.md` |
