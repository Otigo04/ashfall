# FOLDER_STRUCTURE.md - Ordnerstruktur für Ashfall

Verbindliche Ordnerstruktur für das ganze Projekt (von Orhan vorgegeben, 2026-12-09). Abgestimmt auf `CLAUDE.md` (Abschnitte 3, 5, 6, 9) und `docs/milestones/M1_Projekt-Setup.md`.
Sprache: Pfade und Bezeichner englisch, Kommentare deutsch. Legende: **[M1]** = in M1 sofort angelegt · **[M2+]** = erst anlegen, wenn das System gebaut wird (Ordner nie "auf Vorrat" mit Inhalt füllen). Anlegen per Skript: `Tools/Scripts/Create-FolderStructure.ps1`.

## 1. Grundprinzipien
- **Nach Feature, nicht nach Typ.** Alles zu "Zombie" liegt in `Content/Ashfall/Zombies/`. Typ-Unterordner (Meshes/Materials/...) nur innerhalb eines Features und nur, wenn es voll wird (Abschnitt 5).
- **Ein Content-Root:** `Content/Ashfall/`. Nichts anderes direkt unter `Content/` (Ausnahmen: von Unreal erzeugte Ordner, Abschnitt 4.3).
- **Ein C++-Modul `Ashfall`**, Unterordner pro System. `AshfallEditor` nur, wenn Editor-Tools es brauchen.
- **Quelldateien** (Blender, KI-Rohdaten) liegen außerhalb von `Content/` in `ExternalAssets/`. Nur bereinigte, importfertige Assets gehen nach `Content/`.
- Keine Leerzeichen, Umlaute oder Sonderzeichen in Pfaden/Dateinamen. PascalCase für Ordner.
- Ein Ordner = ein Zweck.

## 2. Repo-Root
```
ashfall/
├── Ashfall.uproject, CLAUDE.md, README.md, .gitignore, .gitattributes      [M1]
├── Config/        DefaultEngine / DefaultGame / DefaultInput / DefaultEditor / DefaultGameplayTags .ini   [M1]
├── Source/        C++ (Abschnitt 3)                                           [M1]
├── Content/       Unreal-Assets (Abschnitt 4)                                 [M1]
├── Plugins/       nur projekteigene Plugins; MCP-Plugins nur committen, wenn Lizenz erlaubt   [M1]
├── ExternalAssets/ Quelldateien außerhalb von Content (Abschnitt 6)            [M1]
├── Tools/         Skripte (Abschnitt 7)                                        [M1]
├── docs/          Dokumentation (Abschnitt 8)                                  [M1]
├── Build/         [M2+] nur projekteigenes Build-Material (Icons, Steam)
├── .github/       [später] CI/Templates
└── Binaries/ Intermediate/ Saved/ DerivedDataCache/ .vs/ *.sln    -> von Unreal erzeugt, NIE committen
```

## 3. Source/ (C++)
Flach pro Feature-Ordner, `.h` und `.cpp` nebeneinander, kein Public/Private-Split (ein Spielmodul; Split nur, falls ein zweites Modul Header braucht). Includes über die Modulwurzel: `#include "Core/AshfallLog.h"`.
```
Source/
├── Ashfall.Target.cs, AshfallEditor.Target.cs
└── Ashfall/
    ├── Ashfall.Build.cs, Ashfall.h/.cpp
    ├── Core/         [M1] LogAshfall, Native-Tags, Makros, gemeinsame Typen/Enums
    ├── Player/       [M1 leer, M2] PlayerController, Character, PlayerState, Input
    ├── Framework/    [M2+] GameMode, GameState, GameInstance, Subsystem-Basis
    ├── Survival/     [M3+] USurvivalStatsComponent, Vitals-Typen
    ├── Inventory/    [M4+] UInventoryComponent, FFastArray-Items, Container-Locks, UItemDefinition
    ├── Combat/       [M5+] Waffen, Ballistik, Schaden, Hit-Reaktionen, Noise-Emitter
    ├── AI/           [M6+] Zombie-Controller, Perception, StateTree/BT-Tasks, Fraktionen
    ├── Building/     [M7+] UBuildingComponent, Snapping, Strukturintegrität
    ├── Quest/        [später] UQuestSubsystem, UTradeComponent
    ├── Save/         [später] USurvivalSaveGame
    ├── Net/          [später] Session-Subsystem (Steam Create/Find/Join)
    ├── World/        [später] Zeit/Wetter, WP-Helfer, Spawn-Manager
    ├── Interaction/  [entfällt] Interact-Interface liegt in Player/AshfallInteractable.h
    ├── UI/           [M1 leer] nur ViewModels/Widget-Basisklassen, KEINE Gameplay-Logik
    └── _Dev/         [entfällt] temporäre Dev-Actors (M2-Testactor in M3 gelöscht)
```
Regeln: Neue Klasse in den Ordner des besitzenden Systems. Kein `Misc/`, `Utils/`, `Common/` (Kleines Gemeinsames -> `Core/`). Dateiname = Klassenname ohne Präfixbuchstabe (`UInventoryComponent` -> `InventoryComponent.h`); Structs/Enums eines Systems in `<System>Types.h`. `IInteractable` -> `Interaction/Interactable.h`. Keine Assets/Binärdateien in `Source/`. Leere Ordner erhalten `.gitkeep` (beim Füllen löschen).

## 4. Content/
### 4.1 Überblick
```
Content/Ashfall/
├── Common/        [M1] projektweit geteilt: Master-Materialien, Paletten, MPC, Interfaces
├── Core/          [M2] Framework-Blueprints, Input (IA_/IMC_)
├── Characters/    [M2+]   ├── Zombies/  [M6+]   ├── Survivors/ [später]
├── Items/         [M4+]   ├── Weapons/  [M5+]   ├── Building/  [M7+]
├── Environment/   [M2+]   ├── Interaction/ [M2+] ├── Survival/ [M3+]
├── UI/            [M1 leer] ├── VFX/ [M5+]      ├── Audio/ [M1 leer]
├── Lighting/      [M1 leer, Spur A]  ├── Maps/ [M1]  ├── Data/ [M1 leer]
└── _Dev/          [M1] temporäre/Test-Inhalte. Nie von Release-Inhalten referenzieren!
```
### 4.2 Detail je Feature-Ordner
```
Common/        Materials/ (M_Master_Environment|Prop|Character|Foliage; Instances/ = geteilte MI_*), Textures/ (T_Palette_*, Masken), MPC/ (MPC_Weather), Interfaces/ (BPI_*)
Core/          GameModes/ (BP_AshfallGameMode/-GameState/-PlayerState), Controllers/, Input/ (IA_*, IMC_*)
Characters/    Player/ (BP_PlayerCharacter, SK_, ABP_, AM_, CR_; Meshes/ Animations/ Materials/), Clothing/
Zombies/       Base/ (BP_Zombie_Base, ABP, AI-Controller, StateTree/BT), Walker/ Runner/ Brute/ (je Typ: BP_, SK_, MI_, DA_Zombie_*), Shared/
Survivors/     Trader/ Neutral/ Bandit/
Items/         Definitions/<Food|Drink|Medical|Materials|Tools|Clothing|Ammo>/ (DA_Item_*), Pickups/, Meshes/, Icons/ (T_Icon_Item_*), Recipes/ (DA_Recipe_*)
Weapons/       Melee/, Firearms/, Ammo/, Attachments/
Building/      Pieces/<Wood|Metal>/, Stations/, Data/ (DA_BuildPiece_*), Preview/
Environment/   Architecture/ (SM_Bld_*, Raster 100/200/400), Props/<Furniture|Vehicles|Clutter|Industrial>/, Foliage/, Terrain/, Decals/, Blueprints/
Interaction/   Doors/ Containers/ Switches/
Survival/      Config/ (DA_Vitals_Default, CV_*)
UI/            HUD/ Menus/ Inventory/ Common/ Fonts/ Icons/ Materials/
VFX/           Combat/ Weather/ Environment/ PostProcess/
Audio/         Music/ SFX/ Ambience/ MetaSounds/ Attenuation/ Classes/   (Provenance in docs/audio/PROVENANCE.md)
Lighting/      Presets/ (DA_Lighting_*), Weather/ (DA_Weather_*)
Maps/          L_Test_Framework, Dev/ (L_Test_Warehouse = Lagerhaus ohne Gegner, L_Warehouse_TestScene = Alpha-Original) (L_Dev_*, L_Test_*), Main/ (später L_Ashfall_Main), Menu/ (später), Interiors/ (später)
Data/          Tables/ (DT_*), Curves/ (CV_*), Tags/
_Dev/          Debug/, ThirdPerson/ (Basis von BP_IslandHero, fällt mit dem Alpha-Helden weg)
```
### 4.3 Von Unreal erzeugte Ordner (World Partition) - nicht anfassen, aber committen
`Content/__ExternalActors__/` und `Content/__ExternalObjects__/` (One-File-Per-Actor, LFS). Einzige erlaubte Abweichung von Grundprinzip 2. Karten nie per Dateisystem verschieben/umbenennen, sondern im Editor (danach "Fix Up Redirectors"). Änderungen an Karten klein und häufig committen.

## 5. Wohin gehört was?
| Frage | Antwort |
|---|---|
| Asset gehört genau einem Feature | In den Ordner dieses Features. |
| Asset nutzen >= 2 Features | `Common/` (nur Materialien, Paletten, MPC, Interfaces). Gemeinsame Meshes gehören dem "besitzenden" Feature. |
| Item-Definition vs. Welt-Actor | `DA_Item_*` -> `Items/Definitions/<Kategorie>/`; Pickup/Mesh -> `Items/Pickups`, `Items/Meshes`. `DA_Weapon_*` liegt bei der Waffe. |
| Material-Instanz | Beim Feature, das sie nutzt. Nur geteilte `MI_*` nach `Common/Materials/Instances`. Master nur in `Common/Materials`. |
| UI-Widget Inventar | `UI/Inventory/`; Logik bleibt in C++ `Inventory/`. |
| Input Actions/Contexts | `Core/Input/`. |
| Sounds | Immer `Audio/`, nach Kategorie, Unterordner nach Feature. |
| Niagara | `VFX/<Thema>/` (Ausnahme: nur zu einem Asset gehörend). |
| Test-/Wegwerf-Inhalt | `_Dev/` oder `Maps/Dev/`. Nie aus Release-Inhalten referenzieren. |
| Blueprint-Child einer C++-Klasse | Content-Ordner des Features; C++ unter `Source/Ashfall/<System>/`. |
| Third-Party/Fab | `Content/Ashfall/ThirdParty/<Anbieter_Name>/`, Lizenz in `docs/assets/LICENSES.md`. |

Typ-Unterordner nur anlegen, wenn dort > ~30 Assets liegen oder es ein ganzes Charakter-/Waffenpaket ist.

## 6. ExternalAssets/
```
ExternalAssets/
├── README.md
├── Blender/       .blend (LFS), je Feature ein Unterordner (Characters Weapons Items Environment Props Zombies Building). EINE .blend PRO ASSET, nie mehrere Assets in einer Datei
├── Export/        bereinigte Zwischenstände (.fbx/.glb nach gltfpack -noq), LFS; Quelle für UE-Import; je Feature ein Unterordner wie in Blender/ (Weapons, Props, ...)
├── AI_Raw/        KI-Rohdaten (Meshes, Concepts, Textures). NICHT im Git
├── Audio_Raw/     ACE-Step-Rohausgaben. NICHT im Git; bearbeitete .wav -> Content/Ashfall/Audio
├── Palettes/      Quell-Paletten der T_Palette_* (LFS)
└── Reference/     Referenzbilder/Moodboards (klein halten, LFS)
```
Pipeline je Mesh: AI_Raw -> Blender bereinigen (Checkliste CLAUDE.md §6) -> Blender/ -> `gltfpack -noq` (nie `-c`) -> Export/ -> UE-Import nach `Content/Ashfall/<Feature>/`. Provenance in `docs/assets/PROVENANCE.md` bzw. `docs/audio/PROVENANCE.md`. Dateinamen spiegeln den späteren Asset-Namen.

## 7. Tools/
```
Tools/Scripts/  Create-FolderStructure.ps1 · Build-Editor.ps1 · Run-ListenServer.ps1 · Optimize-Gltf.ps1 · Check-NoPlayerIndex0.ps1
Tools/Blender/  low_poly_lib.py (Helfer), build_m4.py · anim_m4.py · export_m4.py (M4-Set) und build_melee.py · anim_melee.py · export_melee.py (Nahkampf-Set) und build_ammo.py · export_ammo.py (5.56-Set) und build_items.py · preview_items.py · export_items.py (Loot-Items mit öffnenbaren Teilen), laufen in Blender per MCP; split_blends.py teilt die Szene am Ende in eine .blend pro Modell. [später] Batch-Cleanup, UCX_-Collision, Pivot/Scale-Fix
Tools/ACE-Step/ [später] Prompt-Listen/Batch-Skripte (Tool selbst liegt in F:\Tools)
```
Externe Tools (gltfpack, ACE-Step) werden nicht ins Repo kopiert; Pfade in `CLAUDE.md` §9 und `docs/SETUP.md`.

## 8. docs/
`ROADMAP.md`, `FOLDER_STRUCTURE.md`, `NAMING.md`, `SETUP.md`, `milestones/` (eine Datei je Meilenstein), `testing/PIE_Testprotokoll.md`, `architecture/` [M2+], `audio/PROVENANCE.md`, `assets/PROVENANCE.md`, `assets/LICENSES.md` [später], `decisions/` [später].

## 9. Benennung
Präfix-Tabelle und Schema: siehe `docs/NAMING.md`. Schema `<Präfix>_<Kategorie>_<Name>_<Variante>`, z. B. `SM_Prop_Crate_A`, `DA_Item_Food_CannedBeans`, `BP_Zombie_Walker`, `MI_Zombie_Walker_Skin01`, `W_SFX_Footstep_Gravel_03`. Varianten `_A/_B` oder `_01`. Asset-Namen projektweit eindeutig. Ordner: PascalCase, Englisch, Singular für Einzelobjekt-Kategorien (`Walker/`), Plural für Sammlungen (`Props/`, `Pieces/`). `_`-Präfix nur für Sonderordner (`_Dev`).

## 10. Git, LFS, .gitignore
Ignorieren: `Binaries/ Intermediate/ Saved/ DerivedDataCache/ Build/*/ Plugins/**/Binaries|Intermediate .vs/ .vscode/ .idea/ *.sln`, OS-Dateien, `ExternalAssets/AI_Raw/`, `ExternalAssets/Audio_Raw/`. Nicht ignorieren: `Config/ Source/ Content/` (inkl. `__ExternalActors__`, `__ExternalObjects__`).
LFS: `*.uasset *.umap *.fbx *.glb *.gltf *.bin *.obj *.blend *.png *.tga *.psd *.exr *.hdr *.wav *.mp3 *.ogg *.mp4` (später `*.ttf *.otf *.pdf`). `.gitattributes` vor dem ersten Asset-Commit. Leere Ordner -> `.gitkeep`. LFS-Kontingent (Free: 1 GB) im Blick behalten; `git lfs ls-files` gelegentlich prüfen. Marketplace-/Fab-/MCP-Plugins nur committen, wenn die Lizenz es erlaubt.

## 11. Do / Don't
- Neues Asset -> Feature-Ordner, richtiger Präfix, eindeutiger Name. Karten/Assets nur im Editor verschieben. Doku aktualisieren, wenn sich die Struktur ändert.
- Keine Ordner `Misc/ Temp/ New Folder/ Stuff/`. Keine Quell-/Rohdateien in `Content/`. Keine Referenzen von Release-Inhalten auf `_Dev/`. Keine 4K-Texturen, keine Leerzeichen/Umlaute in Namen.
