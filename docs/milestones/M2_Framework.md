# M2 – Framework und Testlevel

> **Status:** erledigt (2026-12-10) · **Größe:** S (1–2 Wochen) · **Hängt ab von:** M1 (Definition of Done erfüllt) · **Nächster Meilenstein:** M3a – Vitalwerte
> **Quelle:** `docs/ROADMAP.md` (M2), Regeln aus `CLAUDE.md` (Abschnitt 0, 3, 4, 8, 9).
> **Für:** Claude Code (Umsetzung) · Orhan (Abnahme über die PIE-Testschritte unten)

Diese Datei ist eine selbsttragende Arbeitsanweisung. Lies vorher `CLAUDE.md` und `docs/milestones/M1_Projekt-Setup.md` (Status muss „erledigt“ sein). Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare und Commit-Messages sind Englisch.

---

## 1. Ziel

Die fünf Rollen des UE-Frameworks sind als eigene C++-Klassen sauber getrennt und repliziert, sodass alle späteren Systeme (Vitals, Inventar, Kampf, KI, Bau) dort andocken. Zwei Spieler laufen als **Listen Server ohne Session** in einem Testlevel herum, sehen sich, haben getrennte PlayerState-Daten, und ein repliziertes Zustandsbeispiel (Taschenlampe) beweist, dass `OnRep_` und Late Join funktionieren.

Klassen dieses Meilensteins:

| Klasse | Rolle (nach `CLAUDE.md` Abschnitt 4) |
|---|---|
| `AAshfallGameMode` | nur Server: Spawn, Respawn-Regeln |
| `AAshfallGameState` | an alle repliziert: Tageszeit, Wetter-Platzhalter, geteilter Quest-Stand (Platzhalter) |
| `AAshfallPlayerState` | an alle repliziert: Name, UniqueNetId, Downed/Alive |
| `AAshfallPlayerController` | Owning Client + Server: Input, UI-Wurzel, Server-RPC-Einstieg, Streaming-Source |
| `AAshfallCharacter` | an alle repliziert: Bewegung, Kamera, Taschenlampen-Zustand, Interaktions-Trace |

### Nicht in M2 (Scope-Grenze)
- Keine Vitals (Health/Stamina/Hunger/Durst) → **M3a**. Der Character bekommt nur Sprint-Geschwindigkeit ohne Stamina-Kosten.
- Kein Inventar, keine echten Items, keine Loot-Container → M3b/M3c. `IInteractable` ist nur ein **Stub** mit einem Test-Actor.
- Kein Kampf, keine KI, keine Animationen über das UE-Standard-Mannequin hinaus.
- Keine Session-/Steam-Logik (Phase 2). Weiterhin NULL-Subsystem, Listen Server via PIE bzw. `?listen`.
- Echte Tageszeit-/Wetter-Logik kommt später; in M2 nur replizierte Platzhalter-Werte.

---

## 2. Architektur-Plan vor Code (zuerst Orhan zeigen)

Bevor du Code schreibst, schick Orhan eine kurze Zusammenfassung (Deutsch, max. ~25 Zeilen) und warte auf sein OK (`CLAUDE.md` 8.1). Sie muss enthalten:

1. **Klassenhierarchie und Ordner:** alle fünf Klassen von der jeweiligen `...Base`-Klasse (`AGameModeBase`, `AGameStateBase`, `APlayerState`, `APlayerController`, `ACharacter`), Ablage in `Source/Ashfall/Core/` (GameMode, GameState) und `Source/Ashfall/Player/` (PlayerState, Controller, Character, Interaktions-Interface). Begründen, falls du von der Empfehlung abweichst.
2. **Autoritätsfluss je Klasse:** wer besitzt welchen Zustand, was ist `Replicated` / `ReplicatedUsing`, welche `Server_`-RPCs gibt es (siehe Abschnitt 3.6), was ist rein lokal (Kamera, Interaktions-Trace, UI).
3. **Replikations-Regeln für M2** (Abschnitt 4 dieser Datei) kurz bestätigen und sagen, welche Werte welchen Replikationsbedingungen unterliegen (z. B. `COND_SkipOwner` nur dort, wo bewusst gewählt, sonst keine).
4. **Input-Konzept:** Enhanced Input, ein Mapping Context, welche Actions; wo wird der Context hinzugefügt (Controller, `BeginPlay`/`OnPossess` nur lokal).
5. **Abhängigkeiten in `Ashfall.Build.cs`:** neu hinzukommen darf nur, was gebraucht wird (erwartet: `EnhancedInput`, `GameplayTags` sind schon da; `UMG` erst bei UI-Code).
6. **Aufräumplan:** Entfernen der M1-Platzhalter (`BP_GM_M1Test`, Third-Person-Inhalte, ggf. `Source/Ashfall/_Dev/`), siehe Schritt 9.
7. **Offene Punkte**, die Orhan entscheiden muss (z. B. Kamera Ego- oder Third-Person, siehe Schritt 4).

---

## 3. Schritte

Arbeite in kleinen, testbaren Commits (`CLAUDE.md` 8.3, 8.10). Nach jedem Schritt muss das Projekt kompilieren.

### Schritt 1 – Grundgerüst der Klassen
1. Fünf C++-Klassen anlegen (Namen und Eltern siehe Tabelle oben), alle mit `UCLASS()` und Abschnitt „Tuning“ für editierbare Werte. Kein Tick, solange er nicht gebraucht wird (`PrimaryActorTick.bCanEverTick = false`; der Character darf für Interaktions-Trace einen Timer nutzen, siehe Schritt 5).
2. `AAshfallGameMode`: setzt im Konstruktor `DefaultPawnClass`, `PlayerControllerClass`, `PlayerStateClass`, `GameStateClass` auf die eigenen Klassen (im Blueprint-Child überschreibbar).
3. Log-Ausgaben nur über `LogAshfall`; keine `GEngine->AddOnScreenDebugMessage` im Gameplay-Code außer im Debug-Overlay (Schritt 8).
4. Commit: `feat: add Ashfall framework class skeletons`.

### Schritt 2 – GameMode (nur Server)
1. Spawn über `ChoosePlayerStart`-Logik: bevorzugt einen **freien** PlayerStart (kein Overlap mit anderen Pawns), sonst Fallback auf den nächsten. Keine zwei Spieler am selben Start, wenn mehr Starts existieren.
2. Respawn-Regeln als Tuning-Properties: `bAllowRespawn` (Default `false`, hardcore), `RespawnDelaySeconds`. In M2 nur die Struktur, `RestartPlayer` wird bei Bedarf über den GameMode angestoßen. Die echte Tod/Downed-Logik folgt in M4.
3. `PostLogin` / `Logout`: loggen (`LogAshfall`, Verbosity `Log`) mit Spielername und `UniqueNetId` (im NULL-Subsystem nur eine lokale ID; nie etwas anderes als `UniqueNetId` als Schlüssel für Spielerdaten vorsehen, `CLAUDE.md` 4.5).
4. **Der GameMode wird nie auf dem Client referenziert.** Kein Gameplay-Code auf Clients darf `GetAuthGameMode` nutzen; Zugriff immer mit `HasAuthority()`-Guard.
5. Commit: `feat: implement AshfallGameMode spawn and login logging`.

### Schritt 3 – GameState und PlayerState (repliziert)
1. `AAshfallGameState`:
   - `float TimeOfDayHours` (0–24) mit `ReplicatedUsing = OnRep_TimeOfDay`, der Server erhöht ihn über einen **Timer** (nicht Tick), Rate als Tuning-Property (`TimeOfDayHoursPerRealMinute`), Update-Intervall z. B. 1 s (Replikation nur bei Änderung; kein Per-Frame-Spam).
   - `FGameplayTag WeatherState` (Platzhalter, Default z. B. `Weather.Overcast`; Tag in `DefaultGameplayTags.ini` ergänzen) mit `ReplicatedUsing = OnRep_WeatherState`.
   - `int32 SharedQuestStage` (Platzhalter, `ReplicatedUsing`), damit M8 später daran andocken kann.
   - Alle drei Werte lösen nur einen lokalen Delegate aus (`OnTimeOfDayChanged` usw.), keine Logik in Widgets.
2. `AAshfallPlayerState`:
   - Name und `UniqueNetId` kommen aus der Basisklasse. Nicht doppelt speichern.
   - `bool bIsDowned` und `bool bIsAlive` bzw. besser ein `enum class EAshfallLifeState : uint8 { Alive, Downed, Dead }` mit `ReplicatedUsing = OnRep_LifeState`. Setzen nur auf dem Server (`SetLifeState` mit `HasAuthority()`-Guard). In M2 nur über einen Debug-Konsolenbefehl (`Ashfall.DebugSetLifeState`, nur Server) änderbar, damit der Test zeigt, dass es repliziert.
   - `NetUpdateFrequency` bewusst niedrig lassen (PlayerState-Default reicht).
3. Commit: `feat: add replicated GameState (time, weather placeholder) and PlayerState (life state)`.

### Schritt 4 – PlayerController, Enhanced Input und Streaming-Source
1. `AAshfallPlayerController`:
   - Setzt im Konstruktor ausdrücklich `bEnableStreamingSource = true` (World-Partition-Streaming pro Spieler, `CLAUDE.md` 7). Optional `StreamingSourcePriority` / Shape-Tuning als Property.
   - Fügt in `OnPossess`/`BeginPlay` **nur lokal** (`IsLocalController()`) den `UInputMappingContext` `IMC_Default` über das `UEnhancedInputLocalPlayerSubsystem` hinzu. Der Context wird als `TSoftObjectPtr`/`TObjectPtr` Property gesetzt (kein Hardcode von Pfaden).
   - Hält die **UI-Wurzel** als Stub: `UPROPERTY() TSubclassOf<UUserWidget> HUDWidgetClass` (in M2 leer oder ein Platzhalter-Debug-Widget), Erzeugung nur lokal. Keine Gameplay-Logik im Widget.
   - Ist der **Server-RPC-Einstieg**: `Server_`-RPCs für Aktionen, die der Controller entgegennimmt (in M2: `Server_Interact(AActor* Target)`). Der Server validiert immer (siehe Abschnitt 4).
2. **Kamera-Entscheidung (Orhan fragen, im Architektur-Plan aufführen):** Ego-Perspektive (Standard für Hardcore-Survival, bessere Lärm-/Sicht-Spannung) oder Third-Person. Empfehlung: **Ego-Perspektive** mit sichtbarem Körper für andere Spieler. Die Wahl nur als Property/Setup kapseln, damit ein späterer Wechsel billig bleibt.
3. Enhanced-Input-Assets (per Editor-MCP anlegen, falls möglich): `IA_Move` (Axis2D), `IA_Look` (Axis2D), `IA_Jump` (Bool), `IA_Sprint` (Bool, gehalten), `IA_Interact` (Bool), `IA_Flashlight` (Bool) und `IMC_Default` mit Standardbelegung (WASD, Maus, Leertaste, Shift, E, F). Ablage `Content/Ashfall/Characters/Input/`.
4. Commit: `feat: add AshfallPlayerController with enhanced input and streaming source`.

### Schritt 5 – Character: Bewegung, Kamera, Interaktions-Trace
1. `AAshfallCharacter` von `ACharacter`:
   - `UCameraComponent` (an Kopfhöhe, ca. 165–170 cm Augenhöhe, `CLAUDE.md` 6) mit `bUsePawnControlRotation = true`.
   - Bewegung über `CharacterMovement` (Standard repliziert und client-predicted). **Keine eigene Bewegungsreplikation schreiben.** Tuning-Properties: `WalkSpeed`, `SprintSpeed`, `JumpZVelocity` (langsam und wuchtig, z. B. Walk ~250, Sprint ~450 cm/s, als Startwerte).
   - Sprint: `bWantsToSprint` lokal setzen **und** per `Server_SetSprinting(bool)` an den Server melden (Server setzt `MaxWalkSpeed`). Für saubere Prediction ist ein eigener `UCharacterMovementComponent`-Subtyp mit Saved-Move-Flag die richtige Lösung; in M2 genügt die einfache Variante (Client setzt lokal sofort, Server per RPC), solange der PIE-Test ohne Rubberbanding bei normalem Ping besteht. Notiere die Grenze im Architektur-Plan; eine saubere Lösung kann in M3a (Stamina) nachgezogen werden.
2. **Taschenlampe (erstes repliziertes Zustandsbeispiel):**
   - `UPROPERTY(ReplicatedUsing = OnRep_FlashlightOn) bool bFlashlightOn;`
   - Eingabe lokal → `Server_SetFlashlight(bool bOn)` → Server setzt `bFlashlightOn` → `OnRep_FlashlightOn` (auf Clients) bzw. direkter Aufruf auf dem Host (`ApplyFlashlightState()`) schaltet das `USpotLightComponent` ein/aus.
   - **Kein Multicast.** Late-Join-Clients erhalten den Zustand über die Replikation.
   - Light-Budget (`CLAUDE.md` 7): `CastShadows = false` als Default (Property), `MaxDrawDistance` und `MaxDistanceFadeRange` gesetzt, Intensität/Kegel/Reichweite als Tuning-Properties, warmes Licht (kalte Umgebung, warme Lichtquelle).
3. **Interaktions-Trace (lokal):**
   - Läuft nur auf dem **lokal kontrollierten** Pawn (`IsLocallyControlled()`), per Timer (z. B. 10 Hz, Property), `LineTraceSingleByChannel` mit dem Collision-Channel `Interact` aus M1, Reichweite als Property (Start 250 cm).
   - Erkennt Actors, die `IInteractable` implementieren, und hält `FocusedInteractable` (nur lokal, nicht repliziert). Delegate `OnFocusedInteractableChanged` für spätere UI.
   - `IA_Interact` → `Server_Interact(FocusedActor)` am Controller. Der **Server prüft**: Actor gültig, implementiert `IInteractable`, Abstand ≤ `InteractionMaxDistance` (+ kleine Toleranz), Pawn lebt (`LifeState == Alive`) und `CanInteract` des Ziels. Erst dann `Execute`.
4. **`IInteractable`-Stub** (`Source/Ashfall/Player/Interactable.h`): `UINTERFACE(BlueprintType, MinimalAPI)` mit `GetInteractionPrompt()` (`FText`), `CanInteract(const APawn*)` und `Interact(APawn* Instigator)`, plus `FGameplayTag GetInteractionTag()`. Genau ein Test-Actor `AInteractableTestActor` (oder Blueprint-Child) in `_Dev/`, der bei `Interact` ein repliziertes `bool bToggled` (`ReplicatedUsing`) umschaltet und sichtbar macht (z. B. Materialfarbe). Der Actor ist ein klar markierter **Platzhalter für M3c** und wird dort ersetzt.
5. Replikationsdetails: `bReplicates = true`, `SetReplicateMovement(true)` (Standard bei `ACharacter`), `NetUpdateFrequency` nicht künstlich hochsetzen. Rotation für andere Spieler: Blickrichtung (Pitch) über `GetBaseAimRotation()` nutzbar, nicht doppelt replizieren.
6. Commit: `feat: add AshfallCharacter with movement, camera, flashlight and interaction trace`.

### Schritt 6 – Replikations-Regeln prüfen (Code-Review am eigenen Code)
Gehe die Regeln aus Abschnitt 4 dieser Datei einmal als Checkliste durch und korrigiere Verstöße, bevor du die Editor-Setups baust. Führe diese Code-Suchen aus und trage das Ergebnis in den Status ein:
- `GetPlayerCharacter(` / `GetPlayerController(` / `GetPlayerPawn(` im Projekt-Code → **0 Treffer**.
- `NetMulticast` → nur für transiente Effekte; in M2 erwartet: **0 Treffer** (Taschenlampe nutzt OnRep).
- `Tick` in M2-Klassen → **kein Tick** aktiviert.

### Schritt 7 – Blueprint-Children und Editor-Wiring (per Editor-MCP, soweit möglich)
Siehe Abschnitt 5. Zusammenfassung: `BP_AshfallGameMode`, `BP_AshfallCharacter`, `BP_AshfallPlayerController` (je Daten-only-Child der C++-Klassen), Input-Assets, Maps & Modes.

### Schritt 8 – Testlevel `L_Test_Framework` und Debug-Overlay
1. `L_Test_M1` duplizieren zu `Content/Ashfall/Maps/L_Test_Framework` (World Partition bleibt aktiv, Zellgröße unverändert) und erweitern um: **Rampen** (verschiedene Neigungen, eine zu steile als Test der Walkable-Slope), eine **Treppe** und eine **Kante** (Sprungtest), **2 bis 4 Kisten-Platzhalter** (einfache Würfel, nur als Maßstab, kein Loot), **mehrere Lichtquellen** (dunkle Zonen, damit die Taschenlampe sichtbar etwas bewirkt), den `AInteractableTestActor`, mindestens **4 PlayerStarts** (Koop bis 4 Spieler, auseinanderliegend), die weit entfernten Orientierungspunkte A/B aus M1 bleiben.
2. GameMode-Override der Karte = `BP_AshfallGameMode`. Karte als Editor Startup Map und Game Default Map setzen (ersetzt `L_Test_M1`).
3. **Debug-Overlay** (nur in nicht-Shipping-Builds, per Konsolenvariable `Ashfall.DebugOverlay 0/1` schaltbar, Default an in PIE): zeigt pro Pawn über dem Kopf (Debug-String im Weltraum, Aktualisierung per Timer, nicht pro Frame): **Spielername**, **Rolle** (`Authority`/`AutonomousProxy`/`SimulatedProxy`), **Net-Mode** (`Standalone`/`ListenServer`/`Client`), `LifeState` und `Flashlight an/aus`. Dazu der Exec-Befehl `Ashfall.DebugPrintGameMode`, der lokal ausgibt, ob GameMode/GameState gültig sind (Test 8). Zusätzlich oben links lokal: aktueller Net-Mode, Anzahl Spieler (`GameState->PlayerArray.Num()`), Tageszeit.
4. Commit: `feat: add L_Test_Framework level and debug overlay`.

### Schritt 9 – Aufräumen der M1-Platzhalter
1. Third-Person-Feature-Pack-Inhalte, `BP_GM_M1Test` und ggf. `Source/Ashfall/_Dev/`-Platzhalter-Character entfernen. **Vorher** per Referenz-Check (Editor: *Reference Viewer* / `Find References`) sicherstellen, dass nichts Aktives daran hängt. Vor dem Löschen in Git LFS-Dateien: Löschen genügt; die Historie bleibt.
2. `L_Test_M1` bleibt erhalten (als M1-Referenz) oder wird gelöscht; Entscheidung kurz an Orhan melden (Empfehlung: löschen, wenn `L_Test_Framework` seine Aufgaben vollständig abdeckt).
3. `docs/ROADMAP.md`, Status in dieser Datei und `docs/testing/PIE_Testprotokoll.md` aktualisieren.
4. Commit: `chore: remove M1 placeholder pawn and test GameMode`.

### Schritt 10 – Frischer-Clone-Check
Wie bei M1: Repo frisch klonen, `git lfs pull`, bauen, Editor öffnen, `L_Test_Framework` per PIE (2 Spieler) starten. Keine Fehler, keine fehlenden Assets, keine generierten Ordner im Index.

---

## 4. Replikations-Regeln für M2 (verbindlich)

Diese Regeln gelten ab jetzt für **alle** späteren Meilensteine und werden hier erstmals konkret angewendet (`CLAUDE.md` Abschnitt 4):

1. **Server-Autorität:** Zustand ändert nur der Server. Clients fragen per `Server_`-RPC an; der Server validiert **jede** Anfrage (Zeiger gültig, Abstand, Lebenszustand, Cooldown, erlaubte Werte) und lehnt sonst ab (Log-Warnung mit Spielername, kein Crash, kein Zustandswechsel).
2. **Persistenter Zustand = `ReplicatedUsing = OnRep_...`**, nie `NetMulticast` (Taschenlampe, Test-Actor-Toggle, LifeState, Tageszeit). Multicast nur für kurze Effekte (in M2 keine).
3. **Jede replizierte Property** wird in `GetLifetimeReplicatedProps` mit `DOREPLIFETIME` (oder `_CONDITION`) registriert; Replikationsbedingungen nur mit Begründung im Kommentar.
4. **`OnRep_` und Server-Setter machen dasselbe:** Eine gemeinsame `Apply...`-Funktion, die vom `OnRep_` (Clients) und vom Setter (Server/Listen-Server-Host) aufgerufen wird, sonst sieht der Host seinen eigenen Zustand nicht korrekt.
5. **Kein `GetPlayerCharacter(0)` / `GetPlayerController(0)` / `GetPlayerPawn(0)`.** Der handelnde Pawn/Controller/PlayerState wird immer explizit aufgelöst (z. B. `GetOwner()`, `GetInstigator()`, RPC-Kontext).
6. **Authority-Guards:** `if (!HasAuthority()) return;` bei allem, was Zustand ändert; `IsLocallyControlled()` für Input, Kamera, UI, Interaktions-Trace.
7. **GameMode nur Server:** Auf Clients existiert er nicht. Gemeinsame Werte gehören in den `GameState`, Per-Spieler-Werte in den `PlayerState`.
8. **Pointer-Sicherheit:** Gültigkeit mit `IsValid()` prüfen, bei Relevancy-Verlust können Actors auf Clients verschwinden (`FocusedInteractable` nach jedem Trace neu validieren).
9. **Bandbreite:** Kein Tick-basierter Replikations-Spam; Update-Raten bei Defaults lassen; `stat net` im Leerlauf nahezu ohne Traffic.
10. **Kein Tick auf statischen Actors** (`bCanEverTick = false`), Timer oder `OnRep` statt Tick.
11. **Zero Magic Numbers:** Alle Zahlen (Geschwindigkeiten, Reichweiten, Raten, Intervalle) als `UPROPERTY(EditAnywhere, ...)` mit `Category`.
12. **Persistente Spielerdaten nur per `UniqueNetId`** (siehe `CLAUDE.md` 4.5), nie per Spielerindex.

---

## 5. Editor-Wiring (Zusammenfassung für Orhan)

Was du per Editor-MCP erledigen kannst, erledigst du selbst und meldest es. Was Orhan klicken muss, gibst du ihm als nummerierte Liste. Erwartete Einstellungen nach M2:

1. **Input-Assets** in `Content/Ashfall/Characters/Input/`: `IA_Move`, `IA_Look`, `IA_Jump`, `IA_Sprint`, `IA_Interact`, `IA_Flashlight`, `IMC_Default` mit Belegung WASD / Maus / Leertaste / Shift / E / F.
2. **Blueprint-Children** (Daten-only) in `Content/Ashfall/Characters/` bzw. `Content/Ashfall/Core/`: `BP_AshfallGameMode` (Pawn, Controller, PlayerState, GameState gesetzt), `BP_AshfallCharacter` (Mesh = UE-Mannequin, Kamera-Position, Taschenlampe-Werte), `BP_AshfallPlayerController` (Input-Mapping-Context = `IMC_Default`, Input Actions zugewiesen).
3. *Project Settings → Maps & Modes*: Default GameMode = `BP_AshfallGameMode`; Editor Startup Map und Game Default Map = `L_Test_Framework`.
4. *World Settings* von `L_Test_Framework`: World Partition aktiv, GameMode Override = `BP_AshfallGameMode`.
5. *Project Settings → Engine → Input*: Default Input Component Class = `EnhancedInputComponent`, Default Player Input Class = `EnhancedPlayerInput` (in 5.x Standard, nur prüfen).
6. `BP_AshfallCharacter`, Klassendefaults: *Replication* → `Replicates` an, *Replicate Movement* an (sollte durch C++ schon so sein, nur prüfen).
7. *Level Editor → Play*: **Number of Players = 2**, **Net Mode = Play As Listen Server**. Für den Late-Join-Test zusätzlich die zweite Variante mit „Run Under One Process“ aus (siehe Test 5).
8. Collision: `Interact`-Channel auf dem Test-Actor/Kisten auf **Block** setzen, auf dem Boden/Wänden **Ignore** oder Block je nach Wunsch (nur interaktive Dinge sollen den Trace stoppen).

---

## 6. PIE-Testschritte (Abnahme durch Orhan)

Vorbereitung: Editor mit `L_Test_Framework` öffnen, Play-Einstellungen wie Punkt 5.7, **Play (New Editor Window)**; Debug-Overlay ist an. Ergebnis jedes Schritts ins Testprotokoll eintragen.

| # | Schritt | Erwartetes Ergebnis |
|---|---|---|
| 1 | PIE mit 2 Spielern starten | Zwei Fenster („Server“ und „Client 1“). Beide Spieler spawnen an **verschiedenen** PlayerStarts. Über jedem Kopf stehen Name, Rolle und Net-Mode (Host: `ListenServer`/`Authority`, Client: `Client`/`SimulatedProxy` auf dem Host-Pawn und `AutonomousProxy` auf dem eigenen). |
| 2 | Namen prüfen | Host und Client haben **unterschiedliche** Spielernamen, in beiden Fenstern korrekt über den jeweiligen Pawns. |
| 3 | Beide laufen, springen, sprinten (Shift) | Bewegung in beiden Fenstern flüssig sichtbar, Sprint ist spürbar schneller, kein Rubberbanding bei normalem Ping. |
| 4 | Host schaltet Taschenlampe mit `F` | Lampe geht im Host- **und** im Client-Fenster an; `F` erneut: aus. Gleiches mit vertauschten Rollen (Client schaltet). |
| 5 | **Late Join:** Host schaltet Lampe an. Client-Fenster: Konsole `disconnect`, dann `open 127.0.0.1`. | Der Client spawnt neu und sieht die Lampe des Hosts **sofort an**, ohne dass der Host erneut schaltet. Auch Tageszeit-Anzeige stimmt mit dem Host überein. |
| 6 | Interaktion: auf den Test-Actor zielen (Fokus-Hinweis erscheint), `E` drücken, erst als Host, dann als Client | Test-Actor wechselt den Zustand (Farbe) in **beiden** Fenstern. Aus mehr als der erlaubten Entfernung passiert nichts (Server lehnt ab, Log-Warnung auf dem Host). |
| 7 | Debug-Konsolenbefehl auf dem Host: `Ashfall.DebugSetLifeState <Spielername> Downed` | Der LifeState wechselt in **beiden** Fenstern über dem Kopf des betroffenen Spielers. Auf dem Client ausgeführt: keine Wirkung (nur Server). |
| 8 | GameMode-Check: im Client-Fenster `Ashfall.DebugPrintGameMode` | Auf dem Client ist der GameMode **null** (Log bestätigt), auf dem Host gültig. Der GameState ist auf beiden gültig. |
| 9 | Beide Spieler laufen zu weit entfernten Punkten A und B | Gelände ist für beide geladen (`wp.Runtime.ToggleDrawRuntimeHash2D`), niemand fällt durch den Boden. |
| 10 | In beiden Fenstern 30 Sekunden stehen, dann `stat net` | Im Leerlauf (Lampe aus, niemand bewegt sich) nahezu kein Traffic; Werte als Referenz ins Testprotokoll. |
| 11 | Mit 3 und 4 Spielern wiederholen (Number of Players = 4), Schritte 1–4 | 4 Spieler auf 4 verschiedenen Starts, alle Namen/Lampen synchron. |
| 12 | PIE beenden, **Output Log** nach `Error`, `Accessed None`, `Ensure` durchsuchen | Keine Fehler aus Projekt-Code. |
| 13 | Code-Suche (Claude Code führt sie aus und zeigt Orhan die Treffer) | `GetPlayerCharacter(`, `GetPlayerController(`, `GetPlayerPawn(`: **0 Treffer**; `NetMulticast`: 0 Treffer oder begründet. |
| 14 | Frischer Clone (Schritt 10) | Kompiliert und öffnet fehlerfrei, PIE-Schritte 1–4 laufen. |

---

## 7. Definition of Done

M2 ist erst fertig, wenn **alle** Punkte erfüllt sind:

- [x] `AAshfallGameMode`, `AAshfallGameState`, `AAshfallPlayerState`, `AAshfallPlayerController`, `AAshfallCharacter` und `IInteractable` existieren, kompilieren warnungsfrei und liegen in den vereinbarten Ordnern.
- [x] Enhanced Input (`IMC_Default`, `IA_Move/Look/Jump/Sprint/Interact/Flashlight`) funktioniert; Mapping-Context wird nur lokal hinzugefügt.
- [x] Der PlayerController setzt `bEnableStreamingSource = true`; Streaming für beide Spieler in Test 9 bestätigt.
- [x] Taschenlampe repliziert über `OnRep_` ohne Multicast; Late Join zeigt den korrekten Zustand; Light-Budget-Regeln (kein Schatten per Default, Max Draw Distance) gesetzt.
- [x] Interaktions-Trace läuft nur lokal, `Server_Interact` validiert serverseitig (Test 6 inkl. Ablehnung bei zu großer Entfernung).
- [x] PlayerState-Daten (Name, LifeState) sind pro Spieler getrennt und synchron; GameState-Platzhalter (Tageszeit, Wetter-Tag, Quest-Stufe) repliziert.
- [x] Der GameMode ist auf dem Client nicht erreichbar (Test 8).
- [x] Debug-Overlay zeigt Rolle, Net-Mode, Spielername pro Pawn.
- [x] Code-Suche: kein `GetPlayerCharacter(0)` / `GetPlayerController(0)` / `GetPlayerPawn(0)`; kein Tick auf statischen Actors; alle Tuning-Werte als `UPROPERTY`.
- [x] `L_Test_Framework` existiert (World Partition, Rampen, Treppe, Kisten, Lichtquellen, ≥ 4 PlayerStarts) und ist Startup-/Default-Map.
- [x] M1-Platzhalter (`BP_GM_M1Test`, `L_Test_M1`, `AshfallDevCharacter`) sind entfernt, keine kaputten Referenzen. Ausnahme (dokumentiert): `_Dev/ThirdPerson` bleibt, weil `BP_IslandHero` davon erbt.
- [x] Alle PIE-Testschritte 1–14 sind im Testprotokoll mit ✓ eingetragen (1–8, 13 von Orhan; 9–12 und 14 im Auftrag von Orhan von Claude per simulierter Eingabe ausgeführt; Test 11 mit 4 Spielern).
- [x] `docs/ROADMAP.md` und der Status unten sind aktualisiert; das Projekt kompiliert aus einem frischen Clone.

---

## 8. Hand-off-Format (nach jedem Schritt, `CLAUDE.md` 8.9)

Schließe jeden Zwischenstand gegenüber Orhan (Deutsch) mit drei Teilen ab: (a) was sich geändert hat, (b) nummerierte Editor-Schritte, die Orhan klicken muss (und welche du per MCP schon erledigt hast), (c) nummerierte 2-Spieler-PIE-Schritte mit erwartetem Ergebnis je Schritt.

---

## 9. Status

- **Stand 2026-12-10 (Abschluss): M2 erledigt.** Cleanup (Schritt 9) in `0c03cdd`: `L_Test_M1`, `BP_GM_M1Test`, `AshfallDevCharacter` entfernt (Referenz-Check vorher: nur gegenseitige Referenzen); `_Dev/ThirdPerson` bleibt bewusst (Basis von `BP_IslandHero`). Tests 9–12 und 14 bestanden (Details in `docs/testing/PIE_Testprotokoll.md`). Frischer Clone (`b798284`): `git lfs pull` ohne Pointer-Reste, Build grün, `L_Test_Framework` startet, 2 Spieler, Lampe synchron.
  - Bekannte Restpunkte: Host streamt serverseitig nicht (`Server Streaming Disabled`), siehe Entscheidungen; HLOD-Warnung `/Script/WorldPartitionHLODUtilities` im `-game`-Modus ist harmlos (Editor-Modul).
- **Zwischenstand davor (2026-12-10, Feierabend der Vorsitzung):**: C++-Framework, Blueprints, Input-Assets und `L_Test_Framework` gebaut und gepusht (`1e0d55a`). Orhan hat Tests 1–8 und 13 abgenommen. **Offen:** Tests 9 (WP-Streaming), 10 (`stat net`), 11 (3–4 Spieler), 12 (Log), 14 (frischer Clone), danach Cleanup (Schritt 9: `L_Test_M1`, `BP_GM_M1Test`, `AshfallDevCharacter` löschen; HLOD-Asset behalten/umbenennen) und DoD-Haken.
  - Gelerntes: `IMC.mappings` ist deprecated, `default_key_mappings.mappings` setzen; PlayerController muss ticken.
- **Entscheidungen / Abweichungen:**
  - **Kamera:** Schulterkamera (Third Person), Entscheidung Orhan. Kopf dreht zur Blickrichtung (`neck_01`/`head`, max. Yaw 80°, Pitch 45°); Körper dreht nach, sobald der Blickwinkel `BodyTurnThresholdDegrees` (Default 90°) überschreitet (Drehen auf der Stelle) bzw. beim Laufen sofort (Strafe-Stil). Alles als `UPROPERTY` einstellbar.
  - **Interface-Name:** `IAshfallInteractable` / `UAshfallInteractable` statt `IInteractable` (Projekt-Präfix, vermeidet Kollisionen).
  - **Sprint:** einfache Variante (lokal anwenden + `Server_SetSprinting`). Saubere Client-Prediction kommt mit der Ausdauer in M3a (bekannte Grenze: bei hohem Ping leichtes Korrigieren möglich).
  - **Steam:** `bUseSteamNetworking=false` in `[OnlineSubsystemSteam]`, sonst scheitert der Listen-Socket; wird beim Steam-Session-Schritt neu bewertet.
  - **World Partition:** Host listet „Server Streaming Disabled“ und lädt die ganze Karte; für die große Karte später `wp.Runtime.EnableServerStreaming=1`.
  - **`_Dev/ThirdPerson`** bleibt vorerst, weil `BP_IslandHero` (Alpha-Held) davon erbt; fällt mit dem Ersatz des Alpha-Helden weg.
  - `L_Test_Framework` ist eine Kopie von `L_Test_M1` (inkl. A/B-Marker, 141 externe Actors) plus Rampen 10/25/40/55° (55° ist zu steil), Treppe (8 Stufen), Absatz, Kisten, dunkler Raum mit 2 warmen Lichtern (ohne Schatten, Max Draw Distance), Interaktions-Testschalter, 4 PlayerStarts. Der HLOD-Layer-Asset heißt noch `L_Test_M1_HLOD0_Instancing` (wird beim Löschen von `L_Test_M1` behalten).
- **Code-Suchen (2026-12-10):** `GetPlayerCharacter(`/`GetPlayerController(`/`GetPlayerPawn(` = 0 Treffer; `NetMulticast` = 0 Treffer; Tick: GameMode, GameState, PlayerState, PlayerController, Character, Test-Actor haben `bCanEverTick=false`. Tickende Alt-Komponenten (Alpha-Code, nicht M2): `AshfallFootstepComponent`, `AshfallGaitComponent`, `AshfallShoulderViewComponent`.
- **Log-Prüfung Host/Client:** keine Fehler aus Projekt-Code (nur bekannte Editor-Python-/GameFeature-Meldungen und HLOD-Plugin-Warnung der Alt-Karte).
