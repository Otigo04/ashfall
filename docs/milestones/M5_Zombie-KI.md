# M5 – Zombie-KI

> **Status:** M5a-M5c von Orhan abgenommen (2026-12-13); M5d (Zombie-Bevölkerung, Schlafen) und M5e gebaut und von Claude geprüft (2026-12-14), Abnahme und 3–4-Spieler-Test stehen aus · **Größe:** L · **Hängt ab von:** M4 (Lärm-API, Gesundheit, Nahkampf, Stagger-Interface, Test-Gegner)
> **Quelle:** `docs/ROADMAP.md` (M5), `CLAUDE.md` Abschnitt 4 und 5.4, `docs/LORE_AND_GDD.md` Abschnitt 5 (Infizierte).
> Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare und Commit-Messages sind Englisch.

## 1. Ziel

Zombies, die **hören, sehen und jagen**, komplett auf dem Server: Lärm lockt sie an (Schüsse, Sprint, Nachladen, Nahkampf aus M4c), Sichtkontakt löst die Jagd aus, sie greifen im Nahkampf an, können betäubt und getötet werden und lassen Spieler Downed gehen (M4e). Der Test-Gegner `AAshfallTrainingDummy` aus M4f wird dadurch ersetzt (bleibt als Testwerkzeug im Dev-Level).

Passt zu den Säulen: *Sensory Tension* (Lärm ist Spielmechanik), *Risk-Reward*, langsames, gefährliches Tempo.

## 2. Ausgangslage (aus dem Code, Stand `4e0ec09`)

- **Lärm:** `AshfallNoise::Report(Welt, Ort, Tag, Quelle, Faktor)` ruft `UAISense_Hearing::ReportNoiseEvent`. Zombies brauchen nur eine Hearing-Sense am Controller, keine neue Lärm-Quelle.
- **Gesundheit/Schaden:** `UAshfallHealthComponent` (Team, Kopfschuss x2,5, `OnDeath`, `ResetToFull`). Kugeln und Nahkampf treffen jeden Actor mit dieser Komponente und einem Sichtbarkeits-Trace-Körper.
- **Stagger:** `IAshfallStaggerInterface::ApplyStagger` wird vom Nahkampf bereits gerufen.
- **Alpha-KI (`Source/Ashfall/AI`, ca. 3300 Zeilen):** bewaffnete Menschen (Raider, Marksman) mit Deckung, Flankieren, Squad-Subsystem, Barks. Nicht für Zombies geeignet (Schusswaffen-Taktik), bleibt bis M8 (Menschen-NPCs) als Steinbruch. Wiederverwendbar: Wahrnehmungs-Aufbau (`AshfallEnemyController.cpp`), Debug-Interface/-Widget, Ragdoll-, Blut-Komponente.
- **Offen im GDD** (`LORE_AND_GDD.md` Abschnitt 5): Zahl der Typen, Entwicklungsstufen, Reaktion auf Wärme (Köder: Wärme und Lärm). Darum startet M5 mit **einem** Grundtyp und datengetriebenen Werten.

## 3. Architektur und Replikation (Plan vor Code, CLAUDE.md 8.1)

### 3.1 Klassen

| Klasse | Aufgabe |
|---|---|
| `UAshfallZombieDefinition` (DataAsset `DA_Zombie_*`) | alle Werte: Gesundheit, Geh-/Jagd-/Sprint-Tempo, Sichtweite und -winkel, Hörempfindlichkeit, Angriffsreichweite, Schaden, Angriffspause, Wind-up, Stagger-Widerstand, Aufgabe-Zeit (Verlust der Spur) |
| `AAshfallZombieCharacter` (`ACharacter`) | Körper: Health (Team 1), Ragdoll, Blut, repliziert Bewegung und `EAshfallZombieState`; implementiert `IAshfallStaggerInterface`; Treffer-Kapsel wie beim Dummy |
| `AAshfallZombieController` (`AAIController`) | nur Server: `UAIPerceptionComponent` (Sicht + Gehör), Zustandsmaschine, Navigation |
| `AAshfallZombiePopulation` (M5d) | die Zombies eines Gebiets, pro Partie einmal ausgewürfelt; kein Nachschub; kein globaler Director in M5 |

Alle Zahlen kommen aus dem Data Asset (CLAUDE.md 8.4), keine Magic Numbers im Code.

### 3.2 Zustände (Server, `EAshfallZombieState`, repliziert für Optik/Sound)

`Idle` (steht/wankt) -> `Wander` (kurze Wege um den Spawn) -> **`Investigate`** (Lärm gehört: geht zum Ort, bleibt dort kurz stehen) -> **`Chase`** (Spieler gesehen oder laut genug gehört) -> **`Attack`** (Wind-up, Schlag, Pause) -> `Stagger` -> `Search` (Spur verloren: läuft zur letzten bekannten Position, sucht, gibt nach `GiveUpSeconds` auf) -> zurück zu `Wander`. `Dead` ist ein Endzustand.

Regeln:
- **Ziel** = der Spieler mit der höchsten Wahrnehmungs-Priorität (nah und sichtbar vor laut und fern); nie Downed/Dead (außer Zustand `Feeding`, siehe Offene Punkte).
- **Lärm:** `Loudness` der Hearing-Stimuli wird mit `HearingSensitivity` des Zombies verglichen; zu leise Geräusche werden ignoriert. Ein lauter Schuss weckt auch Zombies im Zustand `Wander`, Sprint nur nahe Zombies.
- **Anruf-Kette:** Ein Zombie, der jagt, weckt Nachbarn im `AlertRadius` mit `Investigate` am Ort des Ziels (einfache Horde, kein Squad-System).
- Kein Tick-Schwerlast: Wahrnehmung läuft über AIPerception-Events, Zustandsprüfung per Timer (0,2–0,5 s) statt Tick; Bewegung über `MoveTo`.

### 3.3 Wer entscheidet was (Server-Autorität)

- KI, Schaden, Zustandswechsel, Spawn: **Server**. Clients bekommen Bewegung (CMC), `ZombieState` (`ReplicatedUsing`) und `SwingSerial` (Optik wie beim Dummy), Tod als repliziertes Flag/Ragdoll.
- Der Nahkampf-Schaden an Spielern geht über `ApplyPointDamage` (Downed/Friendly-Fire-Regeln bleiben wie in M4).
- **Relevanz/Performance:** Zombies außerhalb von `SleepDistance` zu jedem Spieler schlafen (kein Controller-Tick, Wahrnehmung aus, Bewegung eingefroren); nur in geladenen World-Partition-Zellen aktiv. Ziel: 30 aktive Zombies bei 4 Spielern ohne Frame-Einbruch (`stat unit`, `stat ai`).

### 3.4 Navigation

`RecastNavMesh` ist im Dev-Level vorhanden (Alpha: `RuntimeGeneration=Dynamic`). Für die offene Welt (World Partition) braucht es später navmesh-streaming; M5 testet im Warehouse-Level. Notiz für M6: Basisbau verändert das Navmesh zur Laufzeit.

## 4. Arbeitspakete (jedes baubar und im 2-Spieler-PIE testbar)

- [x] **M5a – Körper (gebaut und von Claude mit Host + Client geprüft 2026-12-12).** `UAshfallZombieDefinition` (`Source/Ashfall/Zombie`, Asset `DA_Zombie_Shambler`: Körperteile vom Raider, graues Material `MI_Zombie_Skin`, 100 HP, Tempo 90/220, Stagger-Widerstand, Leichen-Lebensdauer), `AAshfallZombieCharacter` (Health Team 1, Blut, Ragdoll, `EAshfallZombieState`, `Definition` einmalig repliziert). Tod: Server setzt `bDead` + `DeathDirection`, jede Maschine lässt den Ragdoll selbst fallen (`UAshfallRagdollComponent::StartRagdoll`, das Tod-Ereignis gibt es nur auf dem Server); der Server entfernt die Leiche nach `CorpseLifeSeconds`. Stagger (`IAshfallStaggerInterface`): stoppt für die Dauer abzüglich Widerstand. `Tools/Scripts/Make-Zombies.py` legt Definition und Material an und stellt drei Zombies (`Zombie_1..3`) 14 m vor den Spawn. Debug: `Ashfall.DebugZombieDamage <Menge> [Head|Body] [Sekunden Verzögerung]`. **Geprüft:** drei stehende Zombies auf Host und Client, Körpertreffer 40 und Kopftreffer 200 töten sie, Client zeigt die Leichen, keine `Accessed None`. **Nicht gesehen:** Kugeln und Brecheisen per Maus, Stagger. Noch kein Controller (stehen still).
- [x] **M5b – Hören, Sehen, Jagen (gebaut und von Claude mit Host + Client geprüft 2026-12-12).** `AAshfallZombieController` (`Source/Ashfall/Zombie`, nur Server, Timer 0,25 s statt Tick): **Gehör** über AIPerception-Hearing und die Lärm-API aus M4c (`HearingMinLoudness` aus der Definition), **Sicht** als eigene Prüfung (Kegel `SightHalfAngleDeg` 45 Grad, `SightRangeCm` 1500, Sichtlinie per `LineOfSightTo`, plus `NoticeRadiusCm` 250 ohne Sicht, auch von hinten), damit Nebel/Dunkelheit sie später skalieren können. Zustände: Idle/Wander (zufällige Punkte im `WanderRadiusCm` um den Startpunkt, Pause `WanderPauseSeconds`) -> **Investigate** (Lärm: hingehen, `InvestigateWaitSeconds` warten) -> **Chase** (Spieler gesehen; Ziel nie Downed/Tot) -> **Search** (`LoseTargetSeconds` ohne Sicht: letzte Position, `SearchSeconds` suchen) -> Wander. Ein Lärm unterbricht keine Jagd. Tempo je Zustand aus der Definition (`WalkSpeed` 90, `InvestigateSpeed` 150, `ChaseSpeed` 220). Debug: `Ashfall.DebugZombieAI 1` (Zustand über dem Kopf, Linie zum Ziel/Lärmort), `Ashfall.DebugMakeNoise [Gunshot|Reload|Melee|Sprint|Drop] [Sekunden]` (erster Spieler macht den Lärm), `Ashfall.DebugNavProbe [Sekunden] [Rebuild]` (Navmesh-Zustand an Zombies und Spielern). `Run-ListenServer.ps1 -HostExecCmds 'Befehl,Befehl'` startet Befehle beim Host. **Geprüft (Host + Client, Zombies 22 m entfernt, außerhalb der Sicht):** Schuss -> alle drei wechseln von Idle auf Chase, laufen um die Hindernisse herum zu den Spielern und bleiben in 90 cm stehen; im Ruhezustand wandern sie. **Falle gefunden:** Die Level-Skripte (`Make-*.py`) speicherten durch den Kommandozeilen-Lauf eine LEERE `RecastNavMesh` in die Map; alle KI stand dann still (`no path to ...` im Log). Die Skripte entfernen sie jetzt vor dem Speichern, das Spiel baut das Navmesh beim Start selbst. **Nicht gesehen:** Search/Aufgeben, Sichtkegel mit Wand dazwischen, Stagger-Folgeverhalten.
- [x] **M5c – Angriff, Gruppen, Zombie-Animation (gebaut und von Claude mit Host + Client geprüft 2026-12-13).**
  - **Angriff:** Zustand `Attack`. In `AttackRangeCm` (140) bleibt der Zombie stehen, dreht sich hin und holt aus (`AttackWindupSeconds` 0,7). Der Treffer zählt nur, wenn das Opfer dann noch in `AttackHitRangeCm` (175), im Winkel `AttackHalfAngleDeg` (60 Grad je Seite) und in Sichtlinie ist: Zurückweichen und zur Seite treten hilft. Während des Ausholens dreht er nur mit `AttackTurnRateDeg` (90 Grad/s) nach. Schaden `AttackDamage` (15) über `ApplyPointDamage`, danach Erholung (1,0 s) und Pause (0,3 s). Der Angriff erzeugt `Noise.Melee`.
  - **Gruppen:** Wer jagt, lockt nach `AlertDelaySeconds` (0,6) alle Zombies in `AlertRadiusCm` (900) zum Ort des Ziels (`Investigate`), danach alle `AlertIntervalSeconds` (4) erneut. Alarmierte geben den Alarm erst weiter, wenn sie selbst jagen.
  - **Downed/Tot:** Gefallene werden in Ruhe gelassen; der Zombie wendet sich dem nächsten lebenden Spieler mit freier Sichtlinie zu (auch hinter ihm), sonst zurück zum Wandern. Bei zwei sichtbaren Spielern wechselt er erst, wenn der andere 150 cm näher ist.
  - **Schaden von hinten:** Ein getroffener Zombie jagt den Angreifer, auch ohne ihn gesehen zu haben.
  - **Stagger:** bricht den Angriff ab, Rückstoß der Waffe wirkt jetzt auch beim Zombie. Danach `StaggerImmunitySeconds` (1,5) kein neuer Stagger (sonst hält das Brecheisen ihn dauerhaft fest).
  - **Animation:** `UAshfallZombieAnimInstance` (C++, kein Animation-Blueprint): Idle/Walk/Jog nach Geschwindigkeit, gebeugte Haltung, ausgestreckte Arme beim Jagen, Ausholen/Schlag, Stagger. Gemeinsame Pose-Helfer in `Combat/AshfallPoseMath.h`.
  - **Behobener Fehler (von Orhan gemeldet):** Beim Host hatten Zombies keine Laufanimation. Ursache: `ABP_Unarmed` braucht Beschleunigung, KI-Pfadbewegung setzt auf dem Server keine; Clients leiten sie aus der Geschwindigkeit ab. Die neue AnimInstance liest die Geschwindigkeit.
  - **Debug:** `Ashfall.DebugZombieStagger <Sekunden> [Verzögerung]`, `Ashfall.DebugZombiePlace <Index> <X> <Y> <Yaw> [Verzögerung]`, `Ashfall.DebugShots <Verzögerung> <Anzahl> <Abstand> <Pfad>` (Screenshots ohne Eingabe, mit `-RenderOffscreen`), `Ashfall.DebugZombieAI 1` loggt jetzt Zustandswechsel.
  - **Geprüft:** Angriff, Downed, Zielwechsel, Tod/Game Over, Stagger-Abbruch und Immunität, Gruppen-Alarm, Animation auf Host und Client. **Nicht geprüft:** Ausweichen durch Zurückgehen/Seitschritt, Brecheisen und Kugeln per Maus, Search/Aufgeben, Wand dazwischen, 3–4 Spieler.
- [x] **M5d – Zombie-Bevölkerung und Sleep/Wake (gebaut und von Claude geprüft 2026-12-14).**
  - **Vorgabe (Orhan, 2026-12-14):** wie in Project Zomboid. Zufällig, weit weg, außer Sicht, dort, wo noch niemand war. Keine Wellen: Wer durch ist, kann in Ruhe looten. Ersetzt den ersten Entwurf mit Spawn-Punkt (`AAshfallZombieSpawner`, entfernt).
  - **Bevölkerung** `AAshfallZombiePopulation` (ein Actor je Gebiet, nur Server): würfelt beim Start einmal `MinZombies`..`MaxZombies`, stellt sie allein oder in Gruppen (`MaxGroupSize` 3) auf zufällige, zu Fuß erreichbare Navmesh-Punkte im Gebiet, mindestens `MinPlayerDistanceCm` (2500) von Spielern und PlayerStarts, bevorzugt außer Sicht. Bis ein Spieler auf `MaterializeDistanceCm` (12000) herankommt, ist ein Zombie nur ein geplanter Ort. Später entstehende erscheinen nur ungesehen (Augen **und** Kamera, unabhängig von der Blickrichtung). Kein Nachschub; war ein Spieler vorher am geplanten Ort, bleibt er leer.
  - **Schlafen:** `UAshfallZombieSubsystem` (ein Timer, 0,5 s) legt Zombies schlafen, die weiter als `SleepDistanceCm` (7000) von allen Spielern weg sind und nichts vorhaben (Idle/Wander), und weckt sie ab `WakeDistanceCm` (6000). Schlafend: keine KI, kein Gehör, keine Bewegung/Animation, Netz-Dormancy. Schaden weckt sie. Tote Spieler zählen nicht, Downed zählen.
  - **Einstellungen:** Gebiet im Level (Details: Population, Distance); Project Settings -> Game -> Ashfall Zombies (`SleepDistanceCm`, `WakeDistanceCm`, `UpdateIntervalSeconds`, `MaxAliveZombies` 60).
  - **Level:** `Tools/Scripts/Make-ZombiePopulation.py` stellt `ZombiePopulation_Hall` (6–12 Zombies) über die ganze Halle von `L_Test_Warehouse` und entfernt die festen Test-Zombies.
  - **Debug:** `Ashfall.DebugZombieStats` (mit Positionen und Zahl der geplanten), `Ashfall.DebugZombieSleepDistance <Schlaf> <Weck>`, `Ashfall.DebugSpawnZombies <Anzahl> [Abstand]`, `Ashfall.DebugPlayerPlace <X> <Y> [Spieler]`, `Ashfall.DebugInvulnerable`, `Ashfall.DebugAfter <Sekunden> <Befehl>`.
  - **Lasttest (4 Spieler, 30 wache Zombies, Host rendert 1080p, 3 Clients ohne Grafik auf demselben PC):** Frame 10,8 ms (p95 11,7), Game Thread 7,5 ms (p95 9,4); mit 3 ruhenden Zombies 8,1 / 2,5 ms. Keine Optimierung nötig. Die drei Ausreißer im Profil waren die Test-Screenshots.
  - **Geprüft:** drei Partien mit verschiedener Anzahl und Orten (nächster Zombie 28 m vom Start), vom Start aus keiner zu sehen, nachträgliches Erscheinen ungesehen (in der Testkopie mit kleinen Distanzen), Schlafen/Aufwachen, Schaden und Tod im Schlaf (auf dem Client sichtbar). **Nicht geprüft:** große Gebiete, mehrere Gebiete, World-Partition-Zellen.
- [x] **M5e – Aufräumen und Doku (2026-12-14).** Testprotokoll, Status, Roadmap und `FORGOTTENISLAND_IMPORT.md` nachgezogen. Raider/Marksman: im Testlevel `L_Test_Warehouse` steht keiner; Code und Assets bleiben bis M8 (Menschen-NPCs; die Zombie-Körperteile stammen aus `DA_Enemy_Raider`).

### Später (nicht M5)
- **Mehr Tiefe bei Zombie-KI und Animation** (Orhan, 2026-12-14: eigener Schritt).
- **Große Karte:** Weit entfernte Zombies wieder zu geplanten Orten zurückstufen, sonst belegen die ersten `MaxAliveZombies` das Budget. Ein Gebiet je Ort/Viertel.

## 5. Editor-Verdrahtung (Entwurf)

| Was | Wo |
|---|---|
| `DA_Zombie_Shambler` | `Content/Ashfall/Zombies/Data/`, erzeugt per Skript `Tools/Scripts/Make-ZombieDefinitions.py` |
| `BP_Zombie_Shambler` | Blueprint-Kind von `AAshfallZombieCharacter`, setzt Definition und Mesh |
| Controller-Klasse | im Character-Konstruktor gesetzt (`AIControllerClass`), kein Editor-Schritt |
| Navmesh | `NavMeshBoundsVolume` im Test-Level (existiert im Warehouse) |
| Zombies im Level | ein `AAshfallZombiePopulation` je Gebiet (M5d) |

## 6. PIE-Abnahme (Entwurf für Orhan, 2 Spieler, Listen-Server)

| # | Schritt | Erwartet |
|---|---|---|
| 1 | Zombie steht im Level, Spieler 1 schießt ihn an | Gesundheit sinkt, Kopfschuss tötet schneller, beide Fenster gleich |
| 2 | Spieler 1 schießt in der Ferne (Zombie sieht ihn nicht) | Zombie dreht sich und geht zum Schussort (Debug-Kreis sichtbar) |
| 3 | Spieler 1 sprintet nahe am Zombie vorbei | Zombie wird aufmerksam, nur wenn nah genug |
| 4 | Zombie sieht Spieler 1 | läuft los, Spieler 2 sieht die Jagd |
| 5 | Spieler 1 versteckt sich hinter einer Wand | Zombie geht zur letzten Position, sucht, gibt nach einer Weile auf |
| 6 | Zombie erreicht Spieler 1 | Wind-up, Schlag, Schaden, Pause |
| 7 | Brecheisen-Schlag auf Zombie | Stagger: kurz betäubt |
| 8 | Zombie macht Spieler 1 Downed | Spieler 2 kann revive, Zombie wechselt auf Spieler 2 |
| 9 | 3 Zombies, 1 Schuss | Gruppe wird angelockt, Nachbarn alarmiert |
| 10 | Logs | kein `Accessed None`, keine `LogAshfall`-Warnungen |

3–4-Spieler-Test: Schritte 4, 6, 8, 9 mit Host + 3 Clients.

## 7. Bekannte Grenzen (bewusst)

- Nur ein Zombie-Typ (Shambler); Läufer, Spezialtypen, Entwicklungsstufen und Wärme-Sinn kommen nach den offenen GDD-Fragen.
- Platzhalter-Optik und -Animation (Posen sind geparkt); kein neuer Sound.
- Kein globaler Spawn-Director und kein Tag/Nacht- oder Wetter-Einfluss auf Sicht/Gehör (Track A/M5+).
- Navmesh-Streaming für die offene Welt kommt mit dem echten Level.

## 8. Entscheidungen (Orhan, 2026-12-12: alle Vorschläge bestätigt)

1. **Tempo:** Schlurfer: gehen 90 cm/s, jagen 220 cm/s (Spieler geht 250). Läufer kommen später als eigener Typ.
2. **KI-Technik:** C++-Zustandsmaschine wie die Alpha-KI (kein StateTree/Behavior Tree in M5).
3. **Downed-Spieler:** Zombies ignorieren Downed-Spieler und gehen zum nächsten lebenden; kein Zustand `Feeding` in M5.
4. **Sicht:** Startwert Sichtkegel 90 Grad, 1500 cm; Werte stehen im Data Asset und sind änderbar.
5. **Reihenfolge:** M5a läuft parallel zur M4f-Abnahme und zum 3–4-Spieler-Test (M5a ändert den Test-Gegner nicht).
