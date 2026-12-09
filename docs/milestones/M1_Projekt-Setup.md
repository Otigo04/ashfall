# M1 – Projekt-Setup

> **Status:** offen · **Größe:** S (1–2 Wochen) · **Hängt ab von:** nichts · **Nächster Meilenstein:** M2 – Framework und Testlevel
> **Quelle:** `docs/ROADMAP.md` (Roadmap-Doc vom 2026-12-09), Regeln aus `CLAUDE.md`.
> **Für:** Claude Code (Umsetzung) · Orhan (Abnahme über die PIE-Testschritte unten)

Diese Datei ist eine selbsttragende Arbeitsanweisung. Lies vorher `CLAUDE.md` (besonders Abschnitt 0, 4, 8, 9). Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare und Commit-Messages sind Englisch.

---

## 1. Ziel

Ein leeres, aber netzwerkfähiges **UE-5.8.4-C++-Projekt „Ashfall“** im Repo `Otigo04/ashfall`, das:

- aus einem frischen Clone sauber kompiliert,
- Git + Git LFS korrekt für Unreal nutzt,
- die Ordner-, Modul- und Namensstruktur für alle späteren Meilensteine vorgibt,
- die Plugins **ModelContextProtocol**, **AllToolsets**, **Online Subsystem Steam** und **Steam Sockets** aktiviert hat,
- eine **World-Partition-Testkarte** hat, auf der **zwei Spieler als Listen Server** (ohne Session) gemeinsam herumlaufen, und jeder Spieler als Streaming-Source dient.

### Abweichung von der Roadmap (bewusst)
Die Roadmap nennt für M1 noch Create/Find/Join Session über Steam. **Entscheidung vom 2026-12-09:** Start als Listen Server **ohne Session**, Steam-Sessions kommen später in einem eigenen Arbeitsschritt. In M1 werden die Steam-Plugins und die Config nur **vorbereitet** (aktiviert, App-ID 480 eingetragen, aber nicht als Default-Subsystem erzwungen). Passe `docs/ROADMAP.md` entsprechend an, wenn du M1 abschließt.

### Nicht in M1 (Scope-Grenze)
- Keine eigenen Framework-Klassen (GameMode, GameState, PlayerState, PlayerController, Character) → das ist **M2**.
- Keine Session-Logik, kein Steam-Overlay-Test, kein Steam-Lobby-Code.
- Keine Gameplay-Systeme (Vitals, Inventar usw.).
- Der Test-Pawn in M1 ist ein **temporärer Platzhalter** (siehe Schritt 7) und wird in M2 ersetzt.

---

## 2. Architektur-Plan vor Code (zuerst Orhan zeigen)

Bevor du Dateien anlegst, schreib Orhan eine kurze Zusammenfassung (Deutsch, max. ~20 Zeilen) und warte auf sein OK. Sie muss enthalten:

1. **Projektstruktur:** ein Runtime-Modul `Ashfall` (Primary Game Module). Weitere Module erst, wenn ein System sie braucht (z. B. `AshfallEditor` für Editor-Tools). Unterordner statt vieler Module, um Build-Zeiten und Abhängigkeiten klein zu halten.
2. **Quellcode-Ordner:** `Source/Ashfall/{Core,Player,Survival,Inventory,Combat,AI,Building,Save,UI}` jeweils mit `Public/` und `Private/` oder flach mit `.h/.cpp` nebeneinander (Empfehlung: flach pro Feature-Ordner, Public-Header nur, wenn ein zweites Modul sie braucht). Entscheidung kurz begründen.
3. **Content-Ordner:** `Content/Ashfall/{Characters,Items,Environment,UI,Maps,Audio,Materials,Data,_Dev}`.
4. **Netzwerk-Grundsatz für M1:** Listen Server, NULL-Online-Subsystem aktiv, Steam vorbereitet. Kein Code darf `GetPlayerCharacter(0)` / `GetPlayerController(0)` nutzen.
5. **Abhängigkeiten in `Ashfall.Build.cs`:** `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, `GameplayTags`, `NetCore`; `OnlineSubsystem`/`OnlineSubsystemUtils` erst, wenn Session-Code kommt.
6. **Offene Punkte**, die Orhan entscheiden muss (falls welche auftauchen).

---

## 3. Schritte

### Schritt 1 – Repo prüfen und vorbereiten
1. Repo klonen bzw. lokalen Clone öffnen, Branch-Stand prüfen (`git status`, `git log`). Das Repo ist neu; vorhandene Dateien (README, CLAUDE.md, docs/) nicht überschreiben.
2. Prüfen, dass Git LFS installiert ist: `git lfs version`. Falls nicht: Orhan bitten, Git LFS zu installieren, dann `git lfs install`.

### Schritt 2 – `.gitignore` und `.gitattributes` (vor dem ersten Asset-Commit!)
1. `.gitignore` für Unreal anlegen, mindestens:
   ```gitignore
   # Unreal generated
   Binaries/
   Intermediate/
   Saved/
   DerivedDataCache/
   Build/*/
   !Build/*.ini
   Plugins/**/Binaries/
   Plugins/**/Intermediate/
   # IDE
   .vs/
   .vscode/
   .idea/
   *.sln
   *.suo
   *.opensdf
   *.sdf
   *.VC.db
   *.VC.opendb
   # OS
   Thumbs.db
   .DS_Store
   ```
   Wichtig: `Config/` und `Source/` **nicht** ignorieren. `Build/` nur ignorieren, falls kein projekt-eigenes Build-Material (Icons) darin liegt; sonst gezielt Unterordner ignorieren.
2. `.gitattributes` für Git LFS:
   ```gitattributes
   # Unreal assets
   *.uasset filter=lfs diff=lfs merge=lfs -text
   *.umap   filter=lfs diff=lfs merge=lfs -text
   # Source art / meshes
   *.fbx  filter=lfs diff=lfs merge=lfs -text
   *.glb  filter=lfs diff=lfs merge=lfs -text
   *.gltf filter=lfs diff=lfs merge=lfs -text
   *.obj  filter=lfs diff=lfs merge=lfs -text
   *.blend filter=lfs diff=lfs merge=lfs -text
   # Textures / images
   *.png filter=lfs diff=lfs merge=lfs -text
   *.tga filter=lfs diff=lfs merge=lfs -text
   *.psd filter=lfs diff=lfs merge=lfs -text
   *.exr filter=lfs diff=lfs merge=lfs -text
   *.hdr filter=lfs diff=lfs merge=lfs -text
   # Audio / video
   *.wav filter=lfs diff=lfs merge=lfs -text
   *.mp3 filter=lfs diff=lfs merge=lfs -text
   *.ogg filter=lfs diff=lfs merge=lfs -text
   *.mp4 filter=lfs diff=lfs merge=lfs -text
   # Text stays text
   *.cpp text eol=crlf
   *.h   text eol=crlf
   *.cs  text eol=crlf
   *.ini text eol=crlf
   *.uproject text eol=crlf
   *.md  text
   ```
   Hinweis: Wenn ein `.gltf` externe `.bin`-Dateien nutzt, `*.bin` ebenfalls auf LFS legen.
3. Commit: `chore: add Unreal .gitignore and Git LFS attributes`.

### Schritt 3 – UE-5.8.4-C++-Projekt im Repo-Root anlegen
Ziel-Layout im Repo-Root: `Ashfall.uproject`, `Source/`, `Config/`, `Content/`, `docs/`, `CLAUDE.md`.

**Variante A (bevorzugt, vollständig aus dem Terminal):**
1. `Ashfall.uproject` schreiben (`EngineAssociation` = `"5.8"`, Modul `Ashfall`, Type `Runtime`, LoadingPhase `Default`, Plugins siehe Schritt 5).
2. `Source/Ashfall.Target.cs` (Game) und `Source/AshfallEditor.Target.cs` (Editor) mit `DefaultBuildSettings = BuildSettingsVersion.Latest` und `IncludeOrderVersion = EngineIncludeOrderVersion.Latest`.
3. `Source/Ashfall/Ashfall.Build.cs`, `Ashfall.h/.cpp` (`IMPLEMENT_PRIMARY_GAME_MODULE`), plus `Core/AshfallLog.h/.cpp` mit `DECLARE_LOG_CATEGORY_EXTERN(LogAshfall, Log, All);`.
4. Leere Feature-Ordner aus dem Architektur-Plan anlegen (je eine `.gitkeep`, bis echte Dateien kommen).
5. Projektdateien erzeugen und bauen, z. B.:
   - `"<UE_ROOT>\Engine\Build\BatchFiles\Build.bat" AshfallEditor Win64 Development -Project="<Repo>\Ashfall.uproject" -WaitMutex`
   - Den Engine-Pfad (`<UE_ROOT>`) bei Orhan erfragen oder aus der Registry/Launcher-Installation ermitteln (typisch `C:\Program Files\Epic Games\UE_5.8`).
6. Editor einmal öffnen lassen (Orhan oder per Kommandozeile), damit Config und DDC erzeugt werden.

**Variante B (Fallback, falls A scheitert):** Orhan legt im Projekt-Browser *Games → Blank → C++* mit Namen `Ashfall` direkt im Repo-Ordner an (Starter Content aus). Danach übernimmst du wieder.

Commit: `feat: create Ashfall UE 5.8 C++ project skeleton`.

### Schritt 4 – Content-Struktur und Namenskonventionen
1. Ordner in `Content/Ashfall/` aus dem Architektur-Plan anlegen (per Editor-MCP oder Editor; leere Ordner werden von Git nicht erfasst, deshalb erst mit dem ersten Asset committen oder ein Platzhalter-Asset in `_Dev` nutzen).
2. `docs/NAMING.md` anlegen: kurze Tabelle der Präfixe aus `CLAUDE.md` Abschnitt 3 (BP_, WBP_, ABP_, SM_, SK_, M_, MI_, T_, DA_, DT_, IA_, IMC_, L_ für Levels, MPC_, NS_) plus Ordner-Regeln.
3. **Gameplay-Tag-Grundgerüst** in `Config/DefaultGameplayTags.ini` (oder Tag-Tabelle): `Item.*`, `Faction.Trader`, `Faction.Neutral`, `Faction.Bandit`, `Quest.Objective.*`, `Noise.*` – jeweils nur die Wurzeln und 1–2 Beispiel-Tags.
4. **Collision-Channels** in `Config/DefaultEngine.ini`: Trace-Channels `Interact`, `Weapon`, Object-Channel `BuildPiece` (oder `Build`). Defaults dokumentieren.

### Schritt 5 – Plugins aktivieren
In `Ashfall.uproject` (und im Editor unter *Edit → Plugins* gegenprüfen):

| Plugin | Zweck | Hinweis |
|---|---|---|
| **ModelContextProtocol** | Editor-MCP-Server für Claude | bei Orhan bereits installiert |
| **AllToolsets** | Toolsets für den MCP-Server | bei Orhan bereits installiert |
| **OnlineSubsystemSteam** | Steam-Anbindung (später Sessions) | nur vorbereitet |
| **SteamSockets** | Steam-Netzwerktransport | nur vorbereitet |
| **EnhancedInput** | Input (ab M2) | in 5.x meist Standard |

1. **Exakte Plugin-Namen** aus den jeweiligen `.uplugin`-Dateien übernehmen (Engine-Plugins unter `<UE_ROOT>\Engine\Plugins\...`, Marketplace/Fab-Plugins unter `<UE_ROOT>\Engine\Plugins\Marketplace\...` oder im Projekt unter `Plugins/`). Nicht raten.
2. Wenn MCP-Plugins projekt-lokal unter `Plugins/` liegen müssen: klären, ob sie ins Repo gehören (Lizenz!) oder nur lokal installiert sind. Im Zweifel nicht committen und in `docs/SETUP.md` dokumentieren.
3. **Steam-Config vorbereiten** in `Config/DefaultEngine.ini`, aber noch **nicht** als `DefaultPlatformService` erzwingen:
   ```ini
   [OnlineSubsystem]
   DefaultPlatformService=NULL

   [OnlineSubsystemSteam]
   bEnabled=true
   SteamDevAppId=480
   ; Steam-Session-Setup (DefaultPlatformService=Steam, NetDriver SteamSockets) folgt im Steam-Session-Schritt
   ```
   Grund: PIE mit Listen Server soll ohne laufenden Steam-Client funktionieren.
4. Editor starten, prüfen, dass alle Plugins ohne Fehler laden, und dass der MCP-Server erreichbar ist (eine einfache Abfrage, z. B. aktuelle Level-Infos, über das MCP-Tool).

Commit: `feat: enable MCP, Steam, and Steam Sockets plugins (Steam prepared, NULL OSS active)`.

### Schritt 6 – World-Partition-Testkarte
1. Karte `Content/Ashfall/Maps/L_Test_M1` anlegen, **World Partition aktiv** (Vorlage *Open World* oder leere Karte + World Partition).
2. Runtime-Grid-Zellgröße **12800–25600 cm** (Start: 12800), Loading Range so, dass ein Abstand von ca. 2–3 Zellen zwischen zwei Spielern getestet werden kann.
3. Mindestens 2 km × 2 km begehbarer Boden (Landscape oder große Bodenplatten, verteilt über mehrere Zellen), zwei auffällige Orientierungspunkte an weit entfernten Stellen (z. B. großer Würfel „A“ und „B“).
4. Mindestens **2 PlayerStarts** (nebeneinander, damit sich die Spieler sofort sehen).
5. Licht: einfache Platzhalter-Beleuchtung (Directional Light, Sky Light, Fog). Der eigentliche Overcast-Look ist Spur A.
6. **Streaming-Source pro Spieler:** In UE5 ist `APlayerController::bEnableStreamingSource` standardmäßig `true`. Prüfen, dass es für den verwendeten Controller aktiv ist (Details-Panel oder Code-Check) und im Testprotokoll vermerken. In M2 setzt der eigene `AAshfallPlayerController` das explizit.
7. Karte als *Editor Startup Map* und *Game Default Map* in den Projekteinstellungen setzen.

### Schritt 7 – Temporärer Test-Pawn (wird in M2 ersetzt)
Damit in M1 zwei Spieler sichtbar herumlaufen können:
1. Das **Third-Person-Feature-Pack** hinzufügen (*Content Browser → Add → Add Feature or Content Pack → Third Person*), es bringt einen replizierten Character mit Bewegung.
2. Einen temporären GameMode-Blueprint `Content/Ashfall/_Dev/BP_GM_M1Test` (Parent: `GameModeBase`) mit `Default Pawn Class = BP_ThirdPersonCharacter`; als GameMode-Override in `L_Test_M1` setzen.
3. In `docs/milestones/M1_Projekt-Setup.md` unter „Status“ vermerken, dass Third-Person-Inhalte und `BP_GM_M1Test` in M2 entfernt werden.

Alternativ, falls das Feature-Pack in 5.8 Probleme macht: minimaler C++-Platzhalter-Character in `Source/Ashfall/_Dev/` (nur `ACharacter` + Kamera + Bewegung), klar als temporär markiert.

### Schritt 8 – Test-Hilfen
1. `docs/testing/PIE_Testprotokoll.md` als Vorlage: Datum, Build/Commit, Net Mode, Spieleranzahl, Testschritt, erwartetes Ergebnis, Ergebnis (✓/✗), Notizen, Output-Log-Auffälligkeiten.
2. Liste der Stats-Befehle in der Vorlage: `stat fps`, `stat unit`, `stat gpu`, `stat net`, `wp.Runtime.ToggleDrawRuntimeHash2D` (World-Partition-Zellen anzeigen), `net.ListActorChannels` nach Bedarf.
3. Leistungs-Richtwert festhalten: Host-FPS in `L_Test_M1` mit 2 Spielern (wird Referenz für spätere Meilensteine, Ziel 60+ FPS auf 1440p).

### Schritt 9 – Frischer-Clone-Check und Abschluss
1. Repo in einen neuen Ordner klonen, `git lfs pull`, Projekt bauen (Schritt 3.5), Editor öffnen: kein Fehler, keine fehlenden Assets.
2. `git status` im Arbeitsordner: keine `Binaries/`, `Intermediate/`, `Saved/` usw. im Index.
3. `docs/ROADMAP.md` aktualisieren (M1 erledigt, Session-Abweichung vermerkt), Status in dieser Datei auf „erledigt“ setzen.

---

## 4. Editor-Wiring (Zusammenfassung für Orhan)

Was du per Editor-MCP erledigen kannst, erledigst du selbst und meldest es. Was Orhan klicken muss, gibst du ihm als nummerierte Liste. Erwartete Einstellungen nach M1:

1. *Edit → Plugins*: ModelContextProtocol, AllToolsets, Online Subsystem Steam, Steam Sockets aktiv; Editor-Neustart erfolgt.
2. *Project Settings → Maps & Modes*: Editor Startup Map und Game Default Map = `L_Test_M1`.
3. *World Settings* von `L_Test_M1`: World Partition aktiv, Runtime-Grid-Zellgröße 12800 (oder gewählter Wert), GameMode Override = `BP_GM_M1Test`.
4. *Project Settings → Collision*: Channels `Interact`, `Weapon`, `BuildPiece` vorhanden.
5. *Project Settings → GameplayTags*: Wurzel-Tags `Item`, `Faction`, `Quest`, `Noise` vorhanden.
6. *Play-Dropdown → Advanced Settings (Level Editor → Play)*: **Number of Players = 2**, **Net Mode = Play As Listen Server**, „Run Under One Process“ an (Standard).

---

## 5. PIE-Testschritte (Abnahme durch Orhan)

Vorbereitung: Editor mit `L_Test_M1` öffnen, Play-Einstellungen wie unter Punkt 4.6, dann **Play (New Editor Window)**. Für jeden Schritt Ergebnis ins Testprotokoll eintragen.

| # | Schritt | Erwartetes Ergebnis |
|---|---|---|
| 1 | PIE mit 2 Spielern, Listen Server starten | Zwei Fenster öffnen sich: „Server“ (Host) und „Client 1“. Beide Spieler spawnen an den PlayerStarts. |
| 2 | Im Host-Fenster laufen und springen | Die Bewegung ist im Client-Fenster flüssig sichtbar. |
| 3 | Im Client-Fenster laufen und springen | Die Bewegung ist im Host-Fenster flüssig sichtbar. |
| 4 | Host läuft zu Punkt „A“, Client zu Punkt „B“ (mehrere Zellen auseinander), in beiden Fenstern `wp.Runtime.ToggleDrawRuntimeHash2D` | Um **beide** Spieler herum sind Zellen geladen. Keiner fällt durch den Boden, keiner sieht ungeladenes Gelände direkt vor sich. |
| 5 | Im Client-Fenster Konsole: `disconnect`, danach `open 127.0.0.1` | Der Client verlässt das Spiel ohne Crash und tritt wieder bei; er spawnt erneut und sieht den Host. |
| 6 | In beiden Fenstern `stat fps` und `stat net` | FPS-Wert und Netzwerk-Traffic im Leerlauf notieren (Referenzwert). |
| 7 | PIE beenden, **Output Log** nach `Error`, `Accessed None`, `Ensure` durchsuchen | Keine Fehler aus Projekt-Code; Warnungen aus dem Third-Person-Platzhalter oder Steam (kein Steam-Client nötig) notieren, aber kein Abbruch. |
| 8 | Standalone-Test: zwei Instanzen starten (z. B. per Rechtsklick auf `Ashfall.uproject` → *Launch Game* zweimal, oder Kommandozeile `UnrealEditor.exe Ashfall.uproject L_Test_M1?listen -game` und `UnrealEditor.exe Ashfall.uproject 127.0.0.1 -game`) | Die zweite Instanz verbindet sich direkt mit der ersten; beide sehen sich bewegen. (Steam-Session-Beitritt ist **nicht** Teil von M1.) |
| 9 | Frischer Clone (Schritt 9) | Kompiliert und öffnet ohne Fehler. |

Claude Code liefert die genauen Kommandozeilen für Schritt 8 passend zu Orhans Engine-Pfad.

---

## 6. Definition of Done

M1 ist erst fertig, wenn **alle** Punkte erfüllt sind:

- [ ] `Ashfall.uproject` (UE 5.8.4) mit Modul `Ashfall` liegt im Repo-Root; `Source/Ashfall/{Core,Player,Survival,Inventory,Combat,AI,Building,Save,UI}` existiert; `LogAshfall` ist definiert.
- [ ] `.gitignore` und `.gitattributes` (Git LFS) sind committet; keine generierten Ordner im Repo; alle `.uasset`/`.umap` liegen in LFS (`git lfs ls-files` prüfen).
- [ ] Plugins ModelContextProtocol, AllToolsets, OnlineSubsystemSteam, SteamSockets sind aktiv und laden fehlerfrei; der Editor-MCP-Server antwortet.
- [ ] Steam-Config ist vorbereitet (App-ID 480), aktives Subsystem ist NULL; PIE läuft ohne Steam-Client.
- [ ] Gameplay-Tag-Grundgerüst und Collision-Channels sind angelegt.
- [ ] `L_Test_M1` ist eine World-Partition-Karte (Zellgröße 12800–25600 cm) mit 2 PlayerStarts und weit entfernten Testpunkten; Streaming-Source pro PlayerController ist bestätigt.
- [ ] Alle PIE-Testschritte 1–9 aus Abschnitt 5 sind von Orhan mit ✓ abgenommen und im Testprotokoll eingetragen.
- [ ] Kein Projekt-Code nutzt `GetPlayerCharacter(0)` / `GetPlayerController(0)` (Code-Suche).
- [ ] Temporäre Inhalte (Third-Person-Pack, `BP_GM_M1Test`) sind als „wird in M2 entfernt“ dokumentiert.
- [ ] `docs/NAMING.md`, `docs/testing/PIE_Testprotokoll.md` existieren; `docs/ROADMAP.md` und der Status unten sind aktualisiert.
- [ ] Das Projekt kompiliert aus einem frischen Clone.

---

## 7. Status

- **Stand:** in Arbeit (angelegt 2026-12-09, Umsetzung begonnen 2026-12-09)
- **Erledigt (durch Claude):**
  - Repo geklont, `.gitignore` + `.gitattributes` (LFS), Projektskelett (`Ashfall.uproject`, Targets, Modul, `LogAshfall`) - kompiliert (`AshfallEditor Win64 Development`).
  - Ordnerstruktur nach `docs/FOLDER_STRUCTURE.md`, Skripte unter `Tools/Scripts/`, Docs (`NAMING`, `SETUP`, `ROADMAP`, Testprotokoll-Vorlage, Provenance-Vorlagen).
  - Plugins aktiv und ladefehlerfrei: ModelContextProtocol, EditorToolset, AllToolsets, OnlineSubsystemSteam, SteamSockets, OnlineSubsystemNull, EnhancedInput. MCP-Server antwortet (`bAutoStartServer=True`).
  - Config: Collision-Channels (`Interact`, `Weapon`, `BuildPiece`), Gameplay-Tag-Wurzeln, OSS = NULL aktiv, Steam vorbereitet (App-ID 480), Editor-Play-Defaults (2 Spieler, Listen Server).
  - Karte `L_Test_M1`: World Partition (aus Open-World-Template), RuntimePartitionLHGrid `MainGrid` CellSize **12800**, LoadingRange **38400** (3 Zellen), Landschaft ca. 2 km x 2 km, 2 PlayerStarts, Marker "A" bei X=+500 m und "B" bei X=-500 m (je > 1 Loading Range vom Start entfernt), Editor-Startup-/Game-Default-Map gesetzt.
  - Streaming-Source: `APlayerController::bEnableStreamingSource = true` (Engine-Default, `PlayerController.cpp:226`), wird in M2 vom eigenen Controller explizit gesetzt.
  - Rauchtest PIE (2 Spieler, Listen Server): beide Pawns spawnen an den PlayerStarts, Client sieht beide (Role Autonomous/Simulated), keine Fehler aus Projekt-Code im Log.
  - Code-Check `Check-NoPlayerIndex0.ps1`: kein `GetPlayerX(0)`.
- **Abweichungen (Stand nach Korrektur):**
  - Test-Pawn ist der im Plan erlaubte C++-Fallback `Source/Ashfall/_Dev/AshfallDevCharacter` statt Third-Person-Pack. Grund: Das Pack bringt hunderte MB Mannequin-Assets, die in M2 wieder gelöscht werden und das LFS-Kontingent (Free: 1 GB) unnötig belasten. Der GameMode ist wie geplant `Content/Ashfall/_Dev/BP_GM_M1Test` (Parent `GameModeBase`, Default Pawn = `AshfallDevCharacter`) und als Override in den World Settings von `L_Test_M1` gesetzt. **In M2 entfernen:** `Source/Ashfall/_Dev/`, `Content/Ashfall/_Dev/BP_GM_M1Test`, Override in der Karte.
  - Steam-Sessions bewusst nicht in M1 (Entscheidung 2026-12-09).
- **PIE-Abnahme (2026-12-09):** Testschritte 1-9 durchgelaufen und bestanden, Details in `docs/testing/PIE_Testprotokoll.md`. Steam-Networking-Default musste für den Listen Server abgeschaltet werden (`bUseSteamNetworking=false`). WP-Server-Streaming ist auf `L_Test_M1` aus; für die große Karte `wp.Runtime.EnableServerStreaming=1` einplanen.
- **Entscheidung Art-Stil (2026-12-09):** Der gesamte Look orientiert sich an der Warehouse-Szene aus ForgottenIsland: Low Poly, aber detailliert (deckt sich mit `CLAUDE.md` Abschnitt 6).
- **Freigabe Asset-Übernahme (2026-12-09):** Aus ForgottenIsland dürfen Assets übernommen werden: Warehouse-Szene samt zugehörigen Funktionen, Kamera-Steuerung per Mausrad, Zeitsteuerung per Taste "T". Nicht Teil von M1 (keine Gameplay-Systeme); Übernahme als eigener Schritt, Code replikationsfähig neu aufsetzen (kein `GetPlayerCharacter(0)`), Import-Checkliste `CLAUDE.md` Abschnitt 6 beachten.
- **Übernahme erledigt (2026-12-09):** ForgottenIsland-Prototyp importiert (Warehouse-Map `Maps/Dev/L_Warehouse_TestScene`, Inventar, Loot, Kampf, KI, Audio). Alpha, Singleplayer, NICHT repliziert, wird in M3/M4 umgebaut. Details: `docs/assets/FORGOTTENISLAND_IMPORT.md`.
