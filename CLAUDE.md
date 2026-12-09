# CLAUDE.md — Ashfall: Project Architecture & Development Guidelines

> **Working title:** Ashfall · **Engine:** Unreal Engine 5.8.4 · **Repo:** https://github.com/Otigo04/ashfall · **Target:** Windows, Steam release

## 0. Start Here (Read Before Every Task)
1. **Where the plan lives:**
   - `docs/ROADMAP.md` — milestone overview (M1–M8 + parallel art/lighting track A), dependencies, standard test setup.
   - `docs/milestones/` — one self-contained work order per milestone (e.g. `docs/milestones/M1_Projekt-Setup.md`). **Before starting work, open the milestone file for the current milestone and follow it.** Do not start a later milestone before the current one meets its Definition of Done.
2. **Roles:** Orhan is project lead and tester. Claude builds almost everything (C++, Blueprints via the editor MCP, configs, docs). Every PIE test step Claude writes is Orhan's acceptance test, so test steps must be concrete, numbered, and executable by a non-programmer.
3. **Language:** Talk to Orhan in **German**. Code, identifiers, code comments, commit messages, and this file's rules stay in **English**.
4. **Binding decisions (as of 2026-12-09)** — do not reopen without Orhan's explicit approval:
   - **Vitals:** Own replicated `USurvivalStatsComponent`, **no GAS**. GAS will only be re-evaluated if it becomes necessary after M4.
   - **Networking start:** The game runs as a **Listen Server without an online session** at first (PIE / `?listen` + direct connect). **Steam sessions (Create/Find/Join) come later** in a dedicated step. Steam plugins are already enabled in M1 so the code base is Steam-ready.
   - **Singleplayer** = Listen Server without a session. There is **no separate singleplayer code path**.
   - **Art assets** are mostly **AI-generated** and must pass the import checklist in Section 6 before use.
   - **Steam App ID:** Development uses test App ID `480`; an own App ID is needed before the first external playtest.
   - Legal questions around AI-generated assets and Steam's AI disclosure must be resolved before release.
5. **Keep docs in sync:** When a milestone is finished or a decision changes, update the milestone file's status section and `docs/ROADMAP.md` in the same change.

---


## 1. Project Identity & Core Vision
- **Engine:** Unreal Engine **5.8.4** (C++ project, primary module `Ashfall`)
- **Platform / Release:** Windows, distributed via Steam
- **Genre:** Hardcore, slow-paced, atmospheric Open-World Zombie & Survivor Survival
- **Game Mode:** Singleplayer & **2–4 Player Online Co-op (Listen-Server / Steam P2P)**
- **Visual Style:** Detailed Stylized Low Poly ("Clean Low Poly") — crisp silhouettes, controlled bevels/chamfers, flat/faceted or clean gradient-based shading, zero photorealistic texture noise.
- **Atmosphere & Tone:** Oppressive, overcast, gloomy, and tense — even during daytime. Heavy cloud cover, diffuse ambient light, fog, low saturation, high contrast between cold environmental shadows and warm localized light sources (campfires, flashlights, lanterns, muzzle flashes).
- **Pacing & Feel:** Deliberate, weighty, cautious. Every bullet, stamina point, injury, noise event, and expedition carries risk. Combat is lethal and resource-intensive, never arcade "run-and-gun."

---

## 2. Core Gameplay Pillars (Design Constraints for Every System)
Whenever implementing or refactoring a feature, validate it against these five pillars:
1. **Risk-Reward Loop:** Leaving the base must feel dangerous; returning with loot must feel earned.
2. **Sensory Tension:** Sound propagation (footsteps, reloading, doors, gunfire) and sightlines (fog, overcast darkness, flashlight cones) are core gameplay mechanics, not just aesthetics.
3. **Scarcity & Weight:** Inventory is limited by weight/slots. Ammo, medicine, food, clean water, and repair materials are scarce.
4. **Systemic World:** Zombies are persistent environmental threats; human survivors/factions are unpredictable (traders, neutral scavengers, hostile raiders).
5. **Co-op Sanctuary & Division of Labor:** Base building provides shared storage, crafting, rest, and defense — clearly readable against the natural world, encouraging players to watch each other's backs, share supplies, and coordinate expeditions.

---

## 3. Technical Architecture: C++ vs. Blueprints Strategy
Follow a strict **Hybrid C++ / Blueprint Architecture** optimized for multiplayer replication, modularity, and performance:

### Put in C++ (Core Systems & Heavy Logic)
- Core data structures (`USTRUCT`, `UENUM`, `UPrimaryDataAsset`) for items, recipes, loot tables, weapons, quests, and survival stats.
- Replicated components and server-authoritative logic: inventory locking/transactions, grid/snapping validation for base building, AI perception/hearing managers, save/load serialization, and World Partition streaming helpers.
- Base classes (`ACharacter`, `AActor`, `UActorComponent`, `AGameModeBase`, `AGameStateBase`, `APlayerState`, `UGameInstanceSubsystem`, `UWorldSubsystem`) exposing clean `UPROPERTY` and `UFUNCTION` hooks.
- A replicated modular Attribute/Status component (`USurvivalStatsComponent`) for Health, Stamina, Hunger, Thirst, Body Temperature, Wetness, Bleeding, Fatigue, and Infection. **Decision: no Gameplay Ability System (GAS)** — see Section 0.

### Put in Blueprints (Content, Tuning & Visual Glue)
- Data-only child classes (`BP_Item_*`, `BP_Weapon_*`, `BP_Zombie_*`, `BP_BuildPiece_*`) inheriting from C++ base classes.
- Animation Blueprints (`ABP_*`), Montages, Control Rig, IK setups, and State Machines (driven by replicated variables).
- VFX/SFX triggers (Niagara particles, MetaSounds, camera shakes, post-process blends).
- UI widgets (`WBP_*` using CommonUI / UMG) bound to ViewModels or `OnRep` delegates — **never put gameplay or authority logic inside UI widgets**.

### Coding & Naming Standards (Strict UE5 Conventions)
- Follow Epic's C++ Coding Standard (`PascalCase`, prefixes: `A` for Actors, `U` for UObjects/Components, `F` for Structs, `E` for Enums, `I` for Interfaces, `b` for booleans).
- Network Function Prefixes: `Server_` for Server RPCs, `Client_` for Client RPCs, `Multicast_` for NetMulticast RPCs, `OnRep_` for RepNotify callbacks.
- Asset Naming Convention:
  - `BP_` Blueprints | `WBP_` UI Widgets | `ABP_` Anim Blueprints
  - `SM_` Static Meshes | `SK_` Skeletal Meshes | `M_` Master Materials | `MI_` Material Instances
  - `T_` Textures | `DA_` Data Assets | `DT_` Data Tables | `IA_` Input Actions | `IMC_` Input Mapping Contexts
- **Decoupling Rule:** Communicate across systems via **Gameplay Tags**, **Interfaces (`BPI_` / `I*`)**, and **Event Dispatchers / Delegates**. Avoid hard `Cast<BP_SpecificClass>` chains that create memory bloat and circular dependencies.

---

## 4. Multiplayer & 2–4 Player Co-op Replication Rules (Mandatory from Day 1)
Every gameplay system MUST be built multiplayer-ready for **2–4 player Listen-Server Co-op** (Steam Online Subsystem). Never write singleplayer-only shortcuts that assume `GetPlayerCharacter(0)` or local authority.

### Core Networking Principles
1. **Server Authority Everything:**
   - The Host (Listen-Server) is the single source of truth for health, stamina, damage, inventory contents, loot generation, base building placement, AI decisions, quest progression, and world time/weather.
   - Clients **request** actions via `Server_` RPCs (with `WithValidation` where appropriate); the Server validates distance, resources, cooldowns, and state before mutating replicated properties.
2. **Proper UE5 Framework Separation:**
   - **`AGameModeBase` (Server Only):** Match rules, player spawning/respawning, host save/load orchestration, global encounter directors. Never accessed on clients.
   - **`AGameStateBase` (Replicated to All):** Shared world state — time of day, dynamic overcast/rain weather state, global faction events, shared quest progression.
   - **`APlayerState` (Replicated to All):** Persistent per-player data — player name, Steam ID, survival stats summary, personal faction reputation, downed/alive status.
   - **`APlayerController` (Owning Client + Server):** Input handling, UI management, server RPC entry points, World Partition streaming source.
   - **`ACharacter` / `APawn` (Replicated to All):** Physical body, equipped weapon mesh, flashlight toggle state, movement, hit reactions, local interaction traces.
3. **Replication Hygiene & Bandwidth Control:**
   - Prefer **`ReplicatedUsing = OnRep_...`** over `NetMulticast` for persistent state changes (e.g., door open/closed, flashlight on/off, build piece health, container looted state, equipped weapon). Late-joining or far-away players automatically receive the true state when entering relevancy.
   - Reserve `NetMulticast` strictly for transient one-off audiovisual events (gunshots, muzzle flashes, footsteps, melee impacts, blood/dust bursts).
   - Use **`FFastArraySerializer`** for replicated inventory arrays and modular base piece lists to avoid resending entire arrays on single-slot updates.
   - Implement **Container Interaction Locks** on the server so two players looting the same crate simultaneously cannot duplicate or desync items.
4. **Co-op Specific Mechanics:**
   - Include a **Downed / Revive State** (`DBNO` - Down But Not Out) before full death so teammates can stabilize/revive each other under fire, plus a configurable **Friendly Fire** multiplier.
   - **Shared vs. Personal Quests:** World/story progression is shared via `GameState` so the group progresses together; personal survival vitals and inventory remain per-player.
5. **Session Strategy (Phased):**
   - **Phase 1 (now):** Listen Server without a session. Host via PIE (`Play As Listen Server`) or `open <Map>?listen`; clients connect directly (`open 127.0.0.1`). Singleplayer uses the same path.
   - **Phase 2 (later, own work order):** Steam sessions via Online Subsystem Steam + Steam Sockets (Create/Find/Join, invites). Keep session handling isolated (e.g. a `UGameInstanceSubsystem`) so Phase 1 gameplay code needs no changes.
   - Never key persistent player data on anything other than `UniqueNetId`; in Phase 1 the NULL subsystem IDs are used, Steam IDs replace them in Phase 2.
6. **Editor Testing Standard:**
   - All new features must be verified in PIE (Play In Editor) with **Number of Players = 2** and **Net Mode = Play As Listen Server** before considering a task complete.

---

## 5. Modular System Breakdown
Build every major mechanic as an isolated, replicated component or subsystem:

1. **`Inventory & Equipment Component` (`UInventoryComponent`):**
   - Server-authoritative Slot + Weight capacity, item stacking, durability, quick-slots, container looting (with server mutex/lock), and replicated world pickups.
   - All item definitions driven by `UPrimaryDataAsset` (`DA_Item_*`) + Gameplay Tags (`Item.Weapon.Melee`, `Item.Consumable.Medical`, etc.).
2. **`Survival Vitals & Status Component` (`USurvivalStatsComponent`):**
   - Replicated Health, Stamina (regen penalized by cold/wetness/hunger/over-encumbrance), Hunger, Thirst, Warmth, Wetness, and Injuries (bleeding, fracture, infection).
   - Broadcasts threshold delegates for local UI, replicated audio cues (heavy breathing, coughing), and local post-process effects.
3. **`Combat & Ballistics System`:**
   - Slow, tactile handling: ADS sway influenced by stamina/injuries, magazine-based reloading (bullets tracked per magazine), melee stamina cost, hit-stop, and replicated directional hit reactions.
   - Server-validated hit detection (line-trace / projectile) with lag compensation considerations.
   - Every shot, reload, or melee impact emits a server-side **Noise Event** (`UAISense_Hearing`) with radius and loudness tags.
4. **`AI & Faction System` (Zombies vs. Human Survivors):**
   - Runs **100% on the Server**; clients receive replicated movement, montages, and state tags.
   - **Zombies:** Driven by Behavior Trees / StateTrees + AI Perception (sight degraded by fog/darkness; hearing highly sensitive to sprinting, doors, and gunfire). States: Idle/Wander, Investigate Noise, Stalk, Aggro/Chase, Feeding.
   - **Survivors / NPCs:** Faction reputation tags (`Faction.Trader`, `Faction.Neutral`, `Faction.Bandit`), cover-seeking combat, morale/retreat thresholds, and dialogue/quest triggers.
5. **`Modular Base Building System` (`UBuildingComponent`):**
   - Socket/grid-based snapping (foundations, walls, doorways, roofs, barricades, shared storage crates, workbenches, campfires).
   - Client renders local ghost preview mesh; pressing build sends a `Server_PlaceBuildPiece` RPC that validates placement, collision, structural integrity, and resource cost before spawning the replicated actor.
   - Structural integrity rules (pieces require support; destroying support collapses dependent parts).
6. **`Trading & Quest Subsystem` (`UQuestSubsystem` / `UTradeComponent`):**
   - Barter/currency hybrid economy (dynamic supply/demand or item-value weights; server-validated transactions; no infinite trader gold).
   - Tag-driven quest objectives (`Quest.Objective.Fetch`, `Quest.Objective.Explore`, `Quest.Objective.Eliminate`, `Quest.Objective.Deliver`) synchronized via `AGameStateBase`.
7. **`Save/Load Architecture` (`USurvivalSaveGame`):**
   - Host-authoritative save system: serializes world state (time/weather, looted containers, shared quest states, all player-placed base structures and chest contents) alongside per-player profiles keyed by Steam/UniqueNetId (transform, vitals, inventory, equipment).

---

## 6. Visual Art, Materials & Low-Poly Pipeline Rules
Maintain strict visual consistency across all assets:

### Modeling & Topology ("Detailed Low Poly")
- **Silhouette First:** Strong, unmistakable silhouettes at medium and long distances.
- **Controlled Detail:** Use clean geometric details (planks, bolts, fabric folds, window frames, roof tiles, straps) rather than flat cubes, while keeping facet planes crisp and intentional.
- **Scale & Grid:** Strict metric scale (`1 UU = 1 cm`). Player eye height ~`165–170 cm`. Modular architecture pieces snapped to `100 cm` / `200 cm` / `400 cm` grid increments with consistent pivot points (bottom-center or bottom-corner).
- **Collision:** Custom simplified `UCX_` collision meshes on all assets — never use complex per-poly collision for gameplay meshes.

### AI-Generated Asset Import Checklist (Mandatory)
Most meshes are AI-generated. No generated asset enters `Content/` without passing these steps:
1. **Clean-up in Blender** (via Blender MCP where possible): remove floating/duplicate geometry, fix normals, merge by distance, reduce to a sensible low-poly budget, keep crisp facets matching the art style.
2. **Scale & pivot:** Real-world metric scale (`1 UU = 1 cm`), pivot bottom-center (props/characters) or bottom-corner (modular pieces), modular pieces snapped to the 100/200/400 cm grid.
3. **Collision:** Add simplified `UCX_` collision; never use complex-as-simple for gameplay meshes.
4. **Materials:** Strip the generator's baked materials/textures; assign `MI_*` from the Master Materials and map colors to `T_Palette_*` (UVs on palette swatches or vertex colors). No unique 4K texture sets.
5. **LODs:** Generate LODs (UE auto-LOD or Blender) for anything not tiny.
6. **glTF optimization with gltfpack** (`C:\Users\Otigo\Tools\meshoptimizer\bin\gltfpack.exe`):
   - Always use **`-noq`** (no quantization; UE's importer does not support `KHR_mesh_quantization`).
   - **Never use `-c` / `-cc`** (meshopt compression is not supported by UE's importer).
   - Example: `gltfpack -i in.glb -o out.glb -noq` (add `-si <ratio>` only for deliberate simplification).
7. **Naming:** `SM_` / `SK_` / `T_` / `MI_` prefixes, feature folder under `Content/Ashfall/...`.
8. **Verify in the test level** next to the scale reference (player capsule, 100 cm grid) before committing.
9. **Provenance:** Note the generator/tool used for each asset (for Steam's AI content disclosure).

### Textures & Materials (Performance + Clean Look)
- **Avoid Heavy 4K PBR Texture Sets:** Use **Color Palette Atlas Textures** (`256x256` or `512x512` `T_Palette_*`) paired with Vertex Colors or UV-mapped color swatches, plus lightweight procedural/shared detail masks (`Roughness`, `Metallic`, subtle `Edge Wear` / `Ambient Occlusion` in `512x512` or `1024x1024`).
- **Master Materials (`M_Master_*`):** Build 3–4 versatile Master Materials (`M_Master_Environment`, `M_Master_Prop`, `M_Master_Character`, `M_Master_Foliage`) and drive all variations via **Material Instances (`MI_*`)**.
- **World-Space Weather Effects:** Inject replicated global `MaterialParameterCollection` (`MPC_Weather`) parameters (`Wetness`, `PuddleAmount`, `WindStrength`, `FogTint`) driven by `GameState` so all clients see synchronized rain/wetness transitions without needing separate wet textures.

---

## 7. Lighting, Atmosphere & Open-World Performance
- **World Partition (Co-op Configured):**
  - Enable World Partition from day one with appropriate streaming grid cell sizes (`12800`–`25600` cm) and HLOD layers for distant buildings, trees, and terrain.
  - Ensure **every active `APlayerController` acts as a World Partition Streaming Source** (`bEnableStreamingSource = true`) so up to 4 players can explore separate regions of the map simultaneously without falling through unloaded terrain.
- **Overcast / Gloomy Lighting Setup:**
  - Use a soft, diffused `DirectionalLight` (low intensity, cool desaturated tint) paired with `SkyLight` (Real-Time Capture disabled or low-frequency updated), `ExponentialHeightFog` (Volumetric Fog tuned conservatively), and `VolumetricClouds` (heavy, layered overcast coverage).
  - Rely on `PostProcessVolume` for restrained color grading (muted midtones, deep cool shadows, subtle film grain/vignette, controlled Auto-Exposure min/max brightness so nights and interiors are dark but readable).
- **Light Budget Rules (Critical for 4-Player Co-op Performance):**
  - **Disable `Cast Shadows` by default** on small decorative lights, campfires, and distant lamps; enable shadows only on primary hero lights (sun/moon, player flashlights within draw distance, major base spotlights).
  - Enforce strict `Max Draw Distance` and `Max Distance Fade Range` on all point/spot lights (especially with up to 4 players carrying active flashlights).
- **Profiling & Optimization Discipline:**
  - Keep `Tick` disabled (`PrimaryActorTick.bCanEverTick = false`) on all static props, loot containers, and idle actors. Use Timers (`FTimerHandle`) or `OnRep` / event-driven updates instead.
  - Use **Object Pooling** for projectiles, shell casings, blood/dust decals, and zombie spawn managers.
  - Use **Instanced Static Meshes (`ISM` / `HISM`)** for foliage, rocks, debris, and repeated modular base pieces.
  - Target steady **60+ FPS** at 1440p on mid-range hardware even on the Listen-Server host with 4 active players (`stat unit`, `stat gpu`, `stat net`, `stat fps`).

---

## 8. AI Assistant Workflow & Rules (How Claude Should Build)
1. **Architecture & Replication Plan Before Code:** Before writing a new system, briefly outline: (a) class hierarchy & data structures, (b) server vs. client authority flow (`Server_`, `OnRep_`, `GameState` vs `PlayerState`), and (c) dependencies. Wait for confirmation on major architectural decisions.
2. **Never Write Singleplayer-Only Hacks:** Never use `UGameplayStatics::GetPlayerCharacter(GetWorld(), 0)` or `GetPlayerController(GetWorld(), 0)` inside shared gameplay logic. Always resolve the acting `APawn` / `APlayerController` / `APlayerState` explicitly.
3. **Small, Testable Increments:** Never dump monolithic 1,000-line classes. Build vertical slices: Core Data Asset -> Replicated C++ Component -> Minimal Blueprint Setup -> 2-Player Listen-Server PIE Test Steps.
4. **Zero Magic Numbers:** Expose all gameplay tuning values (damage, stamina drain, noise radius, hunger rate, build cost, network update frequencies) to `UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "...")` or `DataAssets`.
5. **Defensive & Null-Safe Code:** Always validate pointers (`if (!IsValid(Target)) return;`), guard authority checks (`if (!HasAuthority()) return;`), check `ensure()` / `check()` appropriately, and prevent client-side crashes when actors go out of network relevancy.
6. **Explain UE5 Editor Wiring:** Whenever creating C++ classes or components, always include concise step-by-step instructions on how to wire them in the UE5 Editor (Input Mapping Contexts, Collision Channels, Replication checkboxes, Data Assets, Blueprint child classes) and how to test them in 2-player Listen-Server PIE.
7. **Respect Scope & Performance:** Every proposed feature must stay faithful to the **slow-paced hardcore survival** tone, **2–4 player co-op replication rules**, and **low-poly performance budget**. Reject arcade shortcuts or unoptimized tick-heavy patterns.
8. **Read the Milestone First:** Every work session starts by reading Section 0 of this file, `docs/ROADMAP.md`, and the active file in `docs/milestones/`. If a request conflicts with them, point out the conflict to Orhan before writing code.
9. **Testable Hand-off:** Finish each increment with (a) what changed, (b) numbered editor wiring steps, (c) numbered 2-player Listen-Server PIE test steps with the expected result per step, written in German for Orhan.
10. **Git Discipline:** Small, focused commits with English messages. Never commit `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, or IDE folders. Binary assets (`.uasset`, `.umap`, meshes, textures, audio) go through Git LFS. The project must build from a fresh clone.

---

## 9. Tooling & Environment
- **Engine:** UE 5.8.4 on Windows. Build with the installed engine's UnrealBuildTool / Visual Studio toolchain.
- **Unreal Editor MCP:** Plugins **ModelContextProtocol** and **AllToolsets** are installed and must be enabled in the project. Use them to create/edit Blueprints, levels, materials, and assets inside the running editor instead of asking Orhan to click through the editor. After C++ changes, use Live Coding or a full rebuild as appropriate. Always state which steps were done via MCP and which still require Orhan.
- **Blender MCP:** Available for mesh clean-up, scale/pivot fixes, `UCX_` collision creation, LOD generation, and export to glTF/FBX (see the import checklist in Section 6).
- **meshoptimizer / gltfpack:** `C:\Users\Otigo\Tools\meshoptimizer\bin` — use `-noq`, never `-c`.
- **ACE-Step (music generation):** `F:\Tools\ACE-Step-1.5` — for AI-generated music/ambience drafts. Export to `.wav`, import into `Content/Ashfall/Audio/`, wire through MetaSounds / Sound Classes; record the prompt used for provenance.
- **Online Subsystem:** NULL subsystem during Phase 1 (Listen Server, no session); Online Subsystem Steam + Steam Sockets enabled from M1, used actively from the Steam-session step onward (test App ID `480`).
