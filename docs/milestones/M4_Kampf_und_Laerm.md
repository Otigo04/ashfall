# M4 – Kampf, Lärm-Events, Downed/Revive

> **Status:** in Arbeit · Plan von Orhan freigegeben (2026-12-10, alle Vorschläge aus Abschnitt 9 übernommen) · M4a abgenommen · M4b-1 gebaut und gepusht · M4b-2 (Animation) und Waffenkiste als Code geschrieben, **noch nicht gebaut/getestet** · **Größe:** M–L · **Hängt ab von:** M3 (bis auf den 3–4-Spieler-Test erledigt) · **Nächster Meilenstein:** M5 – Zombie-KI
> **Quelle:** `docs/ROADMAP.md` (M4), Regeln aus `CLAUDE.md` (Abschnitt 4, 5.3, 8).
> Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare und Commit-Messages sind Englisch. Alle Texte im Spiel sind Englisch.

## 1. Ziel

Kämpfen im Koop fühlt sich langsam, schwer und gefährlich an. Jeder Schuss, jedes Nachladen und jeder Nahkampftreffer läuft über den Server, macht Lärm und kann Gegner anlocken. Ein Spieler, der auf 0 Gesundheit fällt, geht erst zu Boden (Downed) und kann von Mitspielern wiederbelebt werden, bevor er stirbt. Tod-Tasche und Loot aus M3 bleiben der Abschluss des Todes.

Nicht Teil von M4: Zombie-KI (M5), Basisbau, Handel. Als Gegner für Tests dienen Schießscheiben und ein einfacher Trainings-Dummy (Abschnitt 5, M4f).

## 2. Ausgangslage (aus dem Code, Stand `eae3a2b`)

| Baustein | Zustand | Folge für M4 |
|---|---|---|
| `UAshfallHealthComponent` | Server-autoritativ, `Health` repliziert (ohne OnRep), Team, Kopfschuss-Faktor, `OnDamaged`/`OnDeath`, hört auf Engine-Schaden (`ApplyPointDamage`). Hat einen Tick (Regen). | Bleibt die einzige Gesundheit (Vitals fragen sie ab). Bekommt OnRep für UI, Downed-Übergang, Friendly-Fire-Faktor. Tick nur wenn Regen aktiv. |
| `AAshfallPlayerState::LifeState` | `Alive / Downed / Dead` repliziert, nur per Debug-Befehl gesetzt. | Wird von der Gesundheit getrieben (M4e). |
| `AAshfallCharacter::HandleDeath` | Erzeugt Tod-Tasche (M3c). | Läuft künftig erst beim Übergang nach Dead, nicht bei Downed. |
| `UAshfallWeaponComponent` (Alpha, 1280 Zeilen) | Läuft nur lokal, Held-bezogen, tickt, Waffen aus `Loadout`, Munition aus altem Inventar, Schuss/Treffer/Effekte ohne Server. Gegner (Raider, Marksman) nutzen sie auch. | Nicht umbauen, sondern ersetzen: neue replizierte Komponente für den Framework-Character (M4b). Die Alpha-Komponente bleibt, bis M5 die Alpha-Gegner ablöst. |
| Lärm | Alpha: `UAISense_Hearing::ReportNoiseEvent` direkt aus dem Schuss, Reichweite aus `ShotNoiseRange`. Nur Alpha-Gegner hören. | Zentrale Lärm-API mit Tags und Daten-Asset (M4c). |
| Nahkampf | Nicht vorhanden. | Neu (M4d). |
| Gegner | Alpha-Raider/Marksman, nicht repliziert. | Für M4 nicht benutzt. |

## 3. Architektur und Replikation (Plan vor Code, CLAUDE.md 8.1)

### 3.1 Klassen

```
Combat/
  AshfallHealthComponent          (besteht)  + OnRep, Downed-Übergang, FriendlyFire
  AshfallFirearmComponent         (neu)  Schuss/Nachladen/Zielen, repliziert, am Framework-Character
  AshfallMeleeComponent           (neu)  Nahkampf-Schlag, Server-Sweep, Ausdauerkosten
  AshfallCombatSettings           (neu)  UDeveloperSettings: Friendly Fire, Downed-Zeit, Revive-Zeit, Lag-Toleranzen
  AshfallTrainingDummy            (neu, _Dev-artig)  Test-Gegner, schlägt auf Server-Timer zu
Core/
  AshfallNoise                    (neu)  freie Funktion/Subsystem `AshfallNoise::Report(...)`
  DA_NoiseProfile_*               (neu)  Daten-Asset: Tag -> Lautstärke, Reichweite
Player/
  AshfallCharacter                (ändern) Downed-Zustand, Aufhebe-Interaktion, Waffen-Anzeige
Inventory/
  AshfallItemDefinition           (ändern) Waffen-Eigenschaften (Waffentyp, Schaden, Magazin, Kaliber, Lärm-Tag)
```

Die Waffenwerte hängen am Item (`DA_Item_Pistol`, `DA_Item_SMG`), nicht an einem zweiten Asset. Die Kugeln im Magazin stehen schon im `FAshfallItemStack` (sie wandern beim Ablegen mit). Reserve-Munition sind lose Munitions-Items im Beutel.

### 3.2 Wer entscheidet was (Server-Autorität)

| Ablauf | Client (besitzender Spieler) | Server |
|---|---|---|
| Schießen | Eingabe, sofortiger Mündungsblitz/Ton/Rückstoß lokal (nur Kosmetik), `Server_Fire(Origin, Direction, Seed)` | Prüft: lebt, Waffe gezogen, nicht beim Nachladen, Feuerrate, Munition, `Origin` nah genug am Server-Pawn (Toleranz). Streuung mit `Seed` auf dem Server berechnet. Trace, `ApplyPointDamage`, Munition abziehen, Lärm melden |
| Treffer-Rückmeldung | Trefferkreuz, Blut | `Client_HitConfirm` an den Schützen, `Multicast_ImpactFX` (Einschlag, Blut) für alle, Aufruf unzuverlässig |
| Nachladen | Eingabe, Animation | `Server_Reload` startet einen Timer (kein Tick), danach Munition umbuchen; Abbruch bei Waffenwechsel, Sprint, Schaden |
| Zielen (ADS) | lokal | repliziertes Byte/Bool am Character (`OnRep`) für fremde Animationen |
| Waffe ziehen/wechseln | Eingabe | `Server_EquipWeapon`, Zustand repliziert (`OnRep_ActiveWeapon`) |
| Nahkampf | Eingabe, Animation | `Server_Melee`: Ausdauer prüfen und abziehen, Sweep auf dem Server, Schaden, Multicast für Treffer-FX |
| Schaden | – | nur Server (`UAshfallHealthComponent`) |

Lag-Ausgleich: Phase 1 ohne Rückspulen. Der Server nutzt die aktuellen Positionen der Ziele. Das ist für 2–4 Spieler im LAN/Steam mit Zombies (langsam) ausreichend und bleibt als Punkt in "Bekannte Grenzen".

### 3.3 Lärm

Eine API: `AshfallNoise::Report(World, Location, FGameplayTag Kind, AActor* Source, float LoudnessScale = 1)`. Sie schlägt `Kind` im `DA_NoiseProfile` nach (Reichweite in cm, Lautstärke), ruft `UAISense_Hearing::ReportNoiseEvent` und zeichnet im Debug-Modus einen Kreis. Nur der Server ruft sie auf. Quellen in M4:

| Tag | Quelle | Startwert Reichweite |
|---|---|---|
| `Noise.Gunshot.Pistol` / `.Smg` | Schuss (Waffen-Item legt den Tag fest) | 3000 / 4500 cm |
| `Noise.Reload` | Nachladen | 600 cm |
| `Noise.Melee` | Nahkampfschlag | 500 cm |
| `Noise.Footstep.Sprint` | Sprint, per Timer alle 0,4 s, nicht pro Tick | 900 cm |
| `Noise.Item.Drop` | Item fallen lassen (aus M3b) | 300 cm |

Zahlen sind Startwerte im Daten-Asset und werden im PIE abgestimmt. Zombies (M5) hören dieselben Events. In M4 sieht man den Lärm über den Debug-Kreis und über Alpha-Gegner, die `UAISense_Hearing` schon nutzen.

### 3.4 Gesundheit, Downed, Tod

```
Alive --(Health <= 0, Mitspieler lebt)--> Downed --(BleedOutSeconds um)--> Dead
Downed --(Revive fertig)--> Alive (ReviveHealth)
Alive --(Health <= 0, kein Mitspieler mehr frei)--> Dead
Dead --> Tod-Tasche (M3c), Zuschauer-Kamera
```

- Übergänge macht nur der Server, im `UAshfallHealthComponent`/`AAshfallPlayerState::SetLifeState`. `LifeState` ist schon repliziert.
- **Downed:** Kriechen mit stark reduziertem Tempo, keine Waffe, kein Inventar, Verblutungs-Timer (`BleedOutSeconds`, Server-Timer). Der Timer-Stand wird repliziert (Endzeit), damit alle Clients eine Anzeige zeichnen.
- **Revive:** Mitspieler hält `E` auf dem Gestürzten (Hold-Interaktion neu im Interact-Interface). Server prüft Abstand und Lebendigkeit beider, zählt `ReviveSeconds` per Timer, bricht ab bei Schaden/Abstand. Fertig: Alive mit `ReviveHealthShare` der Maximalgesundheit.
- **Verbrauch:** konfigurierbar, ob ein Verbandsitem aus dem Beutel des Helfers verbraucht wird (Standard: ja, `Item.Medical`-Tag). Entscheidung in Abschnitt 9.
- **Friendly Fire:** Faktor `FriendlyFireScale` (0 = aus, 1 = voll), Standard 0,5, in `UAshfallCombatSettings`. Das `Team`-Feld besteht bereits.

### 3.5 UI (nur Anzeige, keine Logik)

Munition (Magazin/Reserve) und Waffenname am unteren Rand, Trefferkreuz, Downed-Overlay mit Timer, Revive-Fortschrittsbalken für Helfer und Gestürzten, Namensschild "Downed" über dem Mitspieler. Alles aus Code gezeichnet wie der Inventar-Screen. Texte Englisch.

## 4. Abhängigkeiten und Reihenfolge

```
M4a Health-Umbau  ->  M4b Schusswaffen  ->  M4c Lärm
                  \->  M4e Downed/Revive      M4d Nahkampf (nach M4b)
M4f Test-Gegner (parallel ab M4b)   M4g Aufräumen/Doku am Schluss
```

## 5. Arbeitspakete (jedes für sich baubar und im 2-Spieler-PIE testbar)

- [x] **M4a – Gesundheit und Lebenszustand (gebaut, von Claude geprüft, von Orhan abgenommen 2026-12-10).** `Health` bekommt `OnRep` und `OnHealthChanged`; Tick nur bei aktivem Regen; `UAshfallCombatSettings`; Friendly-Fire-Faktor im `ApplyDamage`-Pfad; `LifeState` folgt der Gesundheit (nur Alive/Dead, Downed folgt in M4e). Tod-Tasche läuft beim Übergang nach Dead. Test: `Ashfall.DebugDamage <Spieler> <Menge> [Angreifer]` auf Host und Client, Gesundheit auf beiden Seiten gleich.
  **Gebaut:** `Health` mit `OnRep_Health` und `OnHealthChanged` (Server und Client); Tick nur während Regeneration (`SetRegen` weckt ihn); `GetTimeSinceDamage` stimmt jetzt auch auf Clients; `UAshfallCombatSettings` (Project Settings > Game > Ashfall Combat) mit `FriendlyFireScale` 0,5, wirkt nur bei Spielern (`bUsesFriendlyFireRules`), Alpha-Gegner behalten "Verbündete schaden sich nicht"; beim Tod setzt der Server `LifeState = Dead`, legt die Tod-Tasche ab, sperrt die Bewegung und schließt den Inventar-Screen des Toten (`Client_CloseInventoryScreen`). Das Debug-Overlay zeigt `hp` jedes Spielers. Der Tod-Ablauf (Respawn nach 60 s, Zuschauer, Downed) folgt in M4e.
- [~] **M4b – Replizierte Schusswaffen.** *M4b-1 gebaut und von Claude mit Host+Client geprüft (2026-12-11), M4b-2 (Halte-/Ziel-/Nachlade-Animation) offen.*
  **M4b-1 gebaut:** `UAshfallFirearmComponent` am Character (repliziert: gezogene Waffe, Zielen, Nachladen; Schuss, Nachladen und Ziehen laufen über Server-RPCs). Die Waffe ist das Item im Ausrüstungsslot, `UAshfallItemDefinition::Weapon` zeigt auf das bestehende `UAshfallWeaponDefinition` (Schaden, Magazin, Feuerrate, Streuung, Nachladezeit, Mesh, Sounds); Magazin-Kugeln stehen im Item-Stack (`Loaded`), Reserve sind lose Munitions-Items. Der Server prüft Lebendigkeit, Feuerrate, Magazin und den Schussursprung (`MaxShotOriginErrorCm`), würfelt die Streuung mit dem Seed des Clients, trifft per Trace (Level exakt, Körper gegen Physik-Shapes mit Knochen, Kopfschuss x2,5), wendet Schaden über `UAshfallHealthComponent` an (Friendly Fire aus M4a), sendet `Multicast_ShotFX` (Tracer und Einschlag für alle; Mündungsfeuer, Ton und Hülse sofort lokal beim Schützen) und `Client_HitConfirm` (Trefferkreuz, rot bei Kill). Tasten: `1` Pistole, `2` Langwaffe (Slot Back), `H` wegstecken, `R` nachladen, linke Maustaste schießen (Dauerfeuer bei Automatik), rechte Maustaste zielen (kleinere Streuung). HUD `UAshfallCombatHudWidget`: Fadenkreuz in Streuungsgröße, Trefferkreuz, Munition ("12 / 13", "Reloading", "Empty"). Globale Werte: Project Settings > Ashfall Combat (Reichweite, Ursprungstoleranz, Feuerraten-Toleranz, Tempo für volle Bewegungsstreuung). Beim Tod steckt der Server die Waffe weg.
  **M4b-2 (Stand 2026-12-11 nachts, lokal committed, NICHT gebaut, NICHT getestet):** Die Haltepose aus dem Alpha-Code (`UAshfallWeaponAnimInstance`: Haltepose, Zielpose, Nachlade-Handbewegung, Rückstoß-Feder) ist in `UAshfallFirearmComponent` eingebaut: beim Ziehen wechselt der Character auf diese Anim-Klasse, beim Wegstecken zurück zu `ABP_Unarmed`; die Komponente tickt nur, solange eine Waffe gezogen ist, und füllt den Pose-Zustand (Aimed/Raised, Nachladezeit, Zieh-Zeit, Kick, Tempo, Richtung, Zielwinkel aus `GetBaseAimRotation`). Offen/unsicher: Die neue Spielfigur (`BP_AshfallCharacter`) hat keine Hand-Meshes (`SM_PC_Hands_*`, die gibt es nur am alten modularen `BP_PlayerCharacter_Test`); die Hand-Knochen werden per IK trotzdem auf die Waffe gesetzt, ob das gut aussieht und ob dasselbe Skelett vorliegt, ist ungeprüft. Nicht portiert: sichtbares Magazin und Hand-Meshes, Kamera-Rückstoß, Einschuss-Decals, Tempo-Begrenzung beim Zielen. Lärm (`AshfallNoise`) kommt in M4c.
  **Waffenkiste (Orhans Wunsch):** `Tools/Scripts/Make-LootContainers.py` stellt zusätzlich "LootBox_Weapons" ("Weapon Crate", Raster 10x6) 220 cm vor den Spawn: 2 Pistolen und 2 MPs, voll geladen, plus 150 Schuss 9mm (über `Contents.StartItems`). **Das Skript wurde noch nicht ausgeführt**, die Kiste steht also noch nicht im Level.

  **Geparkt (Orhan, 2026-12-11):** Posen und Animationen (Halten, Zielen, Nachladen, Hand-IK/Hand-Meshes) werden erst nach dem Grundgerüst M4c–M4f angefasst. Die Waffen sind bis dahin spielbar, sehen aber nicht fertig aus.
  **Stand 2026-12-11 (Vormittag):** M4b-2 gebaut, Waffenkiste per Skript im Level. Orhan hat die Kiste getestet: Waffen nehmen klappt. Zwei Wuensche von ihm umgesetzt (gebaut, noch nicht getestet): (1) Waffe direkt von der Kiste in einen Ausruestungsslot ziehen (`Server_EquipFromContainer`), (2) Kiste als Ganzes anvisieren (Kugel-Sweep `InteractionAimRadius` als Rueckfall zum Strahl).

### Nächste Schritte (Übergabe, Stand 2026-12-11 nachts, ERLEDIGT: Build, Waffenkiste und PIE-Test liefen am 2026-12-11)

1. Orhans Unreal Editor muss zu sein (er lief 00:02, Builds und Level-Skript scheitern sonst). Nie killen, Orhan bitten.
2. `Tools\Scripts\Build-Editor.ps1` laufen lassen, Fehler in `AshfallFirearmComponent.cpp` beheben (neu, ungebaut).
3. `Make-LootContainers.py` per Commandlet laufen lassen (Befehl im Skript-Kopf), prüfen "weapon crate with 5 stacks" (2 Pistolen + 2 MPs + 1 Munitions-Stack).
4. PIE Host + Client: Waffenkiste öffnen, Take all, Pistole ausrüsten (`1`), SMG (`2`), Haltepose/Zielen/Nachladen auf beiden Fenstern ansehen. Gefundenes Aussehen beheben oder Hand-IK anpassen.
5. Ergebnis in Test-Protokoll (M4b-1-Tabelle) und diese Datei eintragen, dann M4c (Lärm, gebaut), M4d (Nahkampf), M4e (Downed/Revive), M4f (Test-Gegner), M4g (Aufräumen).
- [~] **M4c – Lärm (gebaut 2026-12-11, Sprint-Lärm im Spiel geprüft, Rest nur verdrahtet).** `AshfallNoise::Report(Welt, Ort, Tag, Quelle, Faktor)` (nur Server) schlägt den Tag im `DA_NoiseProfile` (`/Game/Ashfall/Data/`, Eintrag in Project Settings > Ashfall Combat, Skript `Tools/Scripts/Make-NoiseProfile.py`) nach und ruft `UAISense_Hearing::ReportNoiseEvent`. Ein Tag gilt auch für seine Unter-Tags ohne eigenen Eintrag. Ohne Eintrag: Warnung im Log und `FallbackNoiseRangeCm`. Quellen: Schuss (`NoiseTag` am `UAshfallWeaponDefinition`: Pistole 3000 cm, MP 4500 cm), Nachladen (600), Item fallen lassen (300), Sprint (900, Timer alle `SprintNoiseIntervalSeconds` = 0,4 s am Character, nur bei echtem Sprinttempo am Boden), Nahkampf (500, kommt mit M4d). Debug: `Ashfall.DebugNoise 1` zeichnet einen orangen Kreis auf dem Host und schreibt eine `LogAshfall`-Zeile je Event. Alpha-Gegner hören darüber (nur ihre Hearing-Sense). Die alte `RunNoiseRange` der Footstep-Komponente ist entfernt: sie hing nie am Spieler.
  **Geprüft:** Sprint (Host, Log mit Kreisen). **Nur verdrahtet, noch nicht gesehen:** Schuss, Nachladen, Item-Drop.
- [~] **M4d – Nahkampf (gebaut 2026-12-11, Host-Test bestanden, Client-Ansicht nicht gesehen).** `UAshfallMeleeComponent` am Character. Die Waffe ist ein Item im Slot **Primary** mit `Melee.bEnabled` (`FAshfallMeleeStats` am Item: Schaden, Reichweite, Dicke, Wind-up, Erholung, Ausdauer, Stagger, Rückstoß, Lärm-Tag). Linke Maustaste schlägt, solange **keine Schusswaffe gezogen** ist. Server: lebt, Waffe im Slot, Schlagpause (Toleranz `MeleeSwingToleranceSeconds`), Ausdauer (`UAshfallSurvivalStatsComponent::TrySpendStamina`, neu) -> Lärm `Noise.Melee` -> nach dem Wind-up Kugel-Sweep vor der Brust; das Erste, was blockiert und eine Gesundheit hat, bekommt den Schaden über denselben Pfad wie Kugeln (Friendly Fire gilt), Rückstoß per `LaunchCharacter`, Ragdoll-Impuls, und wenn das Ziel `IAshfallStaggerInterface` kann, `ApplyStagger` (Hook für M5/M4f). `OnMeleeHit` für spätere Systeme. Alle sehen die gehaltene Waffe (`HeldItem` repliziert) und einen Platzhalter-Schwung (Multicast, nur Optik). Erstes Item: `DA_Item_Crowbar` (`/Game/Ashfall/Items/Melee/`, Mesh aus dem Blender-Export, `Tools/Scripts/Make-Crowbar.py`), liegt in der Waffenkiste. Debug: `Ashfall.DebugGiveItem 0 Crowbar 1 equip`.
  **Geprüft (Host + 2. Spieler):** Ausrüsten, Schlag zieht 14 Ausdauer ab und erholt sich, `Noise.Melee`-Kreis 500 cm, Treffer auf Mitspieler: 40 x 0,5 Friendly Fire = 20 Schaden (80 von 100 HP). **Nicht geprüft:** was der Client vom Schwung sieht, Treffer auf Alpha-Gegner, Stagger (kein Ziel kann es bis M5). **Bekannt:** Das Brecheisen hängt in der Hand nach unten und der Schwung ist nur ein grober Platzhalter, das gehört zu den geparkten Posen. Haltung einstellbar an der Komponente (`HoldLocation/Forward/Up`). Keine Haltbarkeit (`bHasDurability` am Item wird noch nicht benutzt).
- [~] **M4e – Downed, Revive, Tod, Zuschauer (gebaut 2026-12-11, Downed -> Verbluten -> Tod -> Respawn mit Host + Client geprüft; Revive-Halten noch nicht im Spiel gesehen).**
  **Gebaut:** `UAshfallDownedComponent` am Character (Server-Timer, kein Tick). Ein tödlicher Treffer macht den Spieler **Downed**, solange ein Mitspieler **Alive** ist (`Health->CanGoDown`, `OnDowned`); allein oder wenn alle anderen schon Downed/Dead sind, stirbt er sofort. Downed: Gesundheit 1, nichts verletzt ihn mehr, Waffe und Nahkampf aus, Inventar zu und gesperrt, kein Springen, Hocke mit Kriechtempo `DownedMoveSpeed` (nur Bewegung, **keine Pose/Animation**, geparkt). Verblutungs-Timer `BleedOutSeconds` 60 s -> `Health->Kill()` -> normaler Tod (Tod-Tasche, M3c). Revive: Mitspieler hält **E** auf dem Gefallenen (Aim-Box nur während Downed, Prompt "Hold to revive"); `Server_BeginRevive/EndRevive` am Controller, der Server zählt `ReviveSeconds` 6 s, bricht ab bei Loslassen, Abstand > `ReviveMaxDistanceCm`, Helfer verletzt/tot, Ziel nicht mehr Downed; am Ende wird 1 Item mit Tag `Item.Consumable.Medical` aus dem Beutel des Helfers verbraucht (ohne: Hinweis "You need a bandage to revive"), Ziel steht mit `ReviveHealthShare` 30 % auf. Replizierte Endzeiten (Verbluten, Revive) -> jeder Client rechnet die Restzeit selbst. Alle Werte in `UAshfallCombatSettings` (`bAllowDowned`, `BleedOutSeconds`, `DownedHealth`, `DownedMoveSpeed`, `ReviveSeconds`, `ReviveHealthShare`, `bReviveConsumesMedical`, `ReviveMaxDistanceCm`, `RespawnSeconds`).
  **Tod und Respawn (GameMode):** Dead -> nach `RespawnSeconds` 60 s neuer Körper am PlayerStart **ohne Ausrüstung** (Tod-Tasche bleibt liegen, alter Körper bleibt `CorpseLifeSeconds` als Leiche); `bAllowRespawn` ist jetzt Standard an. Währenddessen schaut der Tote einem lebenden Mitspieler zu (Blick aus dessen Augen, Wechsel automatisch wenn der stirbt; **keine Taste zum Durchschalten, keine Schulterkamera** - Platzhalter). **Alle Spieler Downed/Dead** (`CheckGroupWipe`, auch bei Logout): Downed sterben, Respawns werden abgebrochen, `GameState::bGameOver`, HUD "GAME OVER", Host drückt **Enter** -> `ServerTravel ?restart` (gleiche Karte); Clients sehen "Waiting for the host to restart". Solo = Spieler stirbt -> sofort Game Over.
  **HUD** (`UAshfallCombatHudWidget`, nur Anzeige): "DOWNED" + Restzeit + Revive-Balken beim Gefallenen, roter Schleier; "Reviving..." + Balken beim Helfer; Namensschild "Name - DOWNED 42 s" über Gefallenen; "YOU DIED", "Respawn in N s", "Watching <Name>"; "GAME OVER" + Enter-Hinweis.
  **Debug:** `Ashfall.DebugDamage <Spieler> <Menge>` (Index oder Name) macht Downed/Tod, `Ashfall.DebugKill <Spieler>` beendet sofort, `Ashfall.DebugGiveItem 0 Bandage 2` gibt Verbände, `Ashfall.DebugRevive <Helfer> <Ziel> [Release]` setzt den Helfer neben das Ziel und startet den Revive wie bei gehaltener Taste. `DA_Item_Bandage` hatte keinen Tag `Item.Consumable.Medical` (die anderen Medizin-Items schon): per `Tools/Scripts/Set-BandageTag.py` nachgetragen.
  **Geprüft (Host + Client, Warehouse):** Debug-Schaden -> Downed (Namensschild mit Restzeit); Verbluten nach 60 s -> Dead; Tod-Overlay mit Countdown und "Watching Survivor1" auf dem Client; Respawn exakt nach 60 s, ohne Ausrüstung; `DebugRevive` -> 6 s, Verband 2 -> 1, Ziel Alive mit 30 hp; Gruppen-Wipe -> "GAME OVER" auf Host und Client, Enter am Host -> `?restart`, Client verbindet neu, alle Alive 100 hp. **Nicht im Spiel gesehen:** echtes E-Halten mit Zielen auf den Gefallenen (Aim-Box, Prompt "Hold to revive", Balken beim Helfer), Abbruch durch Wegbewegen/Treffer, Verblutungs-Anzeige auf dem Gefallenen selbst, Spieler-Logout, Solo-Tod (-> sofort Game Over, gleicher Pfad wie Wipe).
- [x] **M4f – Test-Gegner (gebaut und von Claude mit Host + Client geprüft 2026-12-12).** `AAshfallTrainingDummy` (`Source/Ashfall/Combat`): steht still, hat `UAshfallHealthComponent` (Team 1, 150 HP) und eine Kapsel, die Kugeln (Sichtbarkeits-Trace), Nahkampf-Sweep und Körper blockt. Server-Timer (0,2 s) sucht den nächsten lebenden Spieler (nicht Downed/Tot) in `AttackRangeCm` (220); dann Wind-up `WindupSeconds` (0,6 s), Lärm `Noise.Melee` beim Beginn, Schaden `Damage` (25) über `ApplyPointDamage` (Friendly-Fire-Regeln der Spieler gelten nicht, anderes Team), danach `AttackIntervalSeconds` (2,5 s) Pause. Wer sich im Wind-up wegbewegt (> 1,15 x Reichweite), wird verfehlt. `IAshfallStaggerInterface` ist umgesetzt: ein Stagger bricht den Schlag ab und pausiert den Dummy. Tod: liegt flach, keine Kollision, steht nach `RespawnSeconds` (8) mit voller Gesundheit wieder auf (`UAshfallHealthComponent::ResetToFull`, nur für Nicht-Spieler). Repliziert sind nur `bDead` und `SwingSerial` (Optik: Arm hebt sich und schlägt zu; Tick nur während der Animation). Alle Werte sind `EditAnywhere`; `bAttacks = false` macht daraus einen Sandsack. `Tools/Scripts/Make-TrainingDummies.py` stellt "Dummy_Striker" (schlägt zu) und "Dummy_Bag" (Sandsack) in `L_Test_Warehouse`, ca. 11 m vor den Spawn (Spieler schauen nach -X, Dummys stehen bei X=700, Y=550 und -150). Debug: `Ashfall.DebugDummyDamage <Menge>` (Server) verletzt alle Dummys, ab 150 stirbt er.
  **Geprüft (Host + Client):** Dummy trifft den Host (100 -> 75 HP, Lärmkreis 500 cm), Tod und Aufstehen nach 8 s auf beiden Seiten sichtbar, keine `Accessed None`/Warnungen. **Nicht gesehen:** Treffer mit Schusswaffe/Brecheisen per Maus auf den Dummy (Zielen per Maus-Injektion zu ungenau, der Schadenspfad ist derselbe wie bei Mitspielern), Stagger, Downed/Revive durch den Dummy.
- [x] **M4g – Aufräumen und Doku (2026-12-12).** Statt `Make-CombatTest.py` stellt `Make-TrainingDummies.py` die Dummys direkt in `L_Test_Warehouse` (ein eigenes Test-Level ist nicht nötig). Test-Protokoll `docs/testing/PIE_Testprotokoll.md` um "M4c-M4f" ergänzt, Roadmap und diese Datei aktualisiert, Eintrag in `FORGOTTENISLAND_IMPORT.md`. Alpha-`UAshfallWeaponComponent` und `AAshfallShootingTarget` bleiben, bis M5 die Alpha-Gegner ersetzt hat. Zusätzlich: Debug-Overlay (grüne/weiße Texte) ist standardmäßig aus, `F3` schaltet es um (`Ashfall.DebugOverlay`).

## 6. Editor-Verdrahtung (Entwurf, wird mit dem Bau genau)

1. Projekteinstellungen > Ashfall Combat: Friendly Fire, Verblutungszeit, Revive-Zeit, Lärm-Profil zuweisen.
2. `DA_Item_Pistol` / `DA_Item_SMG`: Waffenwerte prüfen (Schaden, Magazin, Kaliber, Lärm-Tag).
3. `BP_AshfallCharacter`: nichts nötig, Komponenten kommen aus dem C++-Konstruktor.
4. Test-Level `L_Test_Combat` entsteht per Skript, kein Handbau.

## 7. PIE-Abnahme (Entwurf für Orhan, 2 Spieler, Listen-Server)

| # | Schritt | Erwartet |
|---|---|---|
| 1 | Beide Spieler bekommen Pistole + Munition (`Ashfall.DebugGiveItem`) | Waffe im Beutel, Munition zählt |
| 2 | Spieler 1 zieht die Pistole, zielt, schießt auf eine Schießscheibe | Treffer auf beiden Bildschirmen, Trefferkreuz nur bei Spieler 1, Munition sinkt |
| 3 | Spieler 2 beobachtet Spieler 1 | sieht Waffe, Zielhaltung, Mündungsfeuer, Einschlag |
| 4 | Nachladen mit `R` | dauert, Munition wandert ins Magazin; Weglaufen im Sprint bricht ab |
| 5 | Schuss in der Nähe des Trainings-Dummys | Dummy dreht sich zur Lärmquelle (Debug-Kreis sichtbar) |
| 6 | Nahkampfschlag auf Dummy | Schaden, kostet Ausdauer |
| 7 | Dummy schlägt Spieler 1 auf 0 Gesundheit | Spieler 1 liegt Downed, Timer sichtbar bei beiden |
| 8 | Spieler 2 hält `E` auf Spieler 1 | Balken füllt sich, Spieler 1 steht mit wenig Gesundheit auf |
| 9 | Spieler 1 wieder Downed, niemand hilft | nach Ablauf tot, Tod-Tasche liegt da, Spieler 2 öffnet sie |
| 10 | Friendly Fire: Spieler 2 schießt Spieler 1 an | halber Schaden (Standard) |
| 11 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen |

3–4-Spieler-Test: Schritte 2, 7, 8 mit Host + 3 Clients.

## 8. Bekannte Grenzen (bewusst)

- Kein Lag-Ausgleich (Rückspulen) in Phase 1, nur Abstandsprüfung des Schussursprungs.
- Waffenmodelle, Animationen, Sounds kommen aus dem Alpha-Bestand; keine neue Kunst in M4.
- Kein Wetter-/Sicht-Einfluss auf Hören (M5/Track A).
- Keine Magazine als eigene Items (Kugeln stehen in der Waffe, Reserve als lose Munition).

## 9. Entscheidungen (Orhan, 2026-12-10: "alle Vorschläge ok")

1. **Tod und Wiedereinstieg:** Wenn ein Spieler endgültig stirbt, ist er Zuschauer bis die Gruppe tot ist, oder kommt er nach einer Zeit am Startpunkt zurück (ohne Ausrüstung, Tod-Tasche liegt dort)? *Vorschlag: Zuschauer, bis ein Mitspieler ihn an einem Lagerfeuer/Bett zurückholt (M6) – bis dahin Respawn nach 60 s am Start.*
2. **Downed:** Verblutungszeit (Vorschlag 60 s), Revive-Dauer (Vorschlag 6 s), verbraucht Revive ein Verband-Item (Vorschlag ja)?
3. **Downed bei Alleinspiel:** Allein gibt es keinen Helfer. Vorschlag: sofort Dead, wenn kein anderer Spieler lebt (kein Downed).
4. **Friendly Fire:** Standard 50 %? (Einstellbar, Vorschlag 0,5.)
5. **Nahkampfwaffe für den Anfang:** Brecheisen, Baseballschläger oder Messer? (Vorschlag Brecheisen, schwer und langsam, passt zum Ton.)
6. **Magazine:** Reicht für M4 "Kugeln in der Waffe + lose Munition"? Eigene Magazin-Items würden M4b etwa um die Hälfte vergrößern. *Vorschlag: nein, später.*
7. **Ziel-Perspektive:** Bleibt die Over-Shoulder-Kamera mit Mausrad (Alpha) für das Zielen, oder soll ADS in die Ego-Perspektive wechseln? *Vorschlag: Over-Shoulder bleibt.*

## 10. Definition of Done (gesamt M4)

- [x] M4a Gesundheit/Lebenszustand repliziert
- [x] M4b Schusswaffen server-autoritativ, Host und Client gleich (Posen/Animation geparkt)
- [x] M4c Lärm-API mit Daten-Asset und Debug-Kreisen (Orhan: "klappt", 2026-12-12)
- [x] M4d Nahkampf (Orhan: "klappt", 2026-12-12)
- [x] M4e Downed, Revive, Tod, Zuschauer (Orhan: "klappt", 2026-12-12)
- [x] M4f Test-Gegner (gebaut, Host + Client geprüft; Orhans Abnahme steht aus)
- [ ] 3–4-Spieler-PIE-Test und Orhans Abnahme von M4f (Testprotokoll und Roadmap sind aktualisiert); danach diese Datei auf "erledigt"
