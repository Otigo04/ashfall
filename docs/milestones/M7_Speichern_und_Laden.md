# M7 – Speichern und Laden

> **Status:** Plan von Orhan bestätigt (2026-12-15), M7a bis M7d gebaut, wartet auf Handabnahme · **Größe:** M · **Hängt ab von:** M3 (Inventar), M6 (Basisbau)
> **Quelle:** `docs/ROADMAP.md` (M7), `CLAUDE.md` Abschnitt 4.5 und 5.7.
> Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare, Commit-Messages und Texte im Spiel sind Englisch.

## 1. Ziel

Der Host speichert die Welt und jeden Spieler; beim nächsten Start geht es weiter, wo man aufgehört hat. Die Basis aus M6 überlebt einen Neustart.

## 2. Entscheidungen (Orhan, 2026-12-15)

- **Ein Slot** pro Host (`Ashfall_Main`), **Autosave und manuell**. Kein Mehrfach-Slot, kein Save-Scumming-Schutz über das hinaus.
- **Inhalt der Welt:** gebaute Teile mit Zustand und Kisteninhalt; Loot-Container (geplündert oder nicht, Inhalt) und Items am Boden (auch Todes-Beutel); lebende Zombies mit Ort und Zustand samt der Information, dass die Bevölkerung schon ausgewürfelt ist (kein Nachwuchs); Tageszeit und geteilter Quest-Stand.
- **Spielerprofile** über die `UniqueNetId` (Position, Lebenspunkte, Werte, Rucksack, Ausrüstung). **Kein Permadeath:** Ein Toter respawnt wie bisher am Start ohne Ausrüstung (der Beutel liegt an der Leiche); sein Profil bleibt erhalten.
- Nur der Host speichert und lädt. Clients schicken nichts.

## 3. Architektur

| Klasse | Aufgabe |
|---|---|
| `UAshfallSaveGame` (`USaveGame`) | Das Speicherabbild: Version, Zeitstempel, Karte, Spielerprofile (`FString` der NetId -> `FAshfallPlayerProfile`), Weltdaten. Nur Daten, keine Logik. |
| `UAshfallSaveSubsystem` (`UGameInstanceSubsystem`) | Server: schreibt und liest den Slot, Autosave-Timer, `SaveNow`, `LoadWorld`, Profile suchen und anwenden. Sammelt die Daten über die Schnittstelle unten. |
| `UAshfallSaveSettings` | Slot-Name, Autosave-Abstand, Schalter (Spielstand beim Gruppen-Tod löschen). |
| `IAshfallSaveable` | Was ein Actor der Welt über sich schreiben und lesen kann (`WriteSave`, `ReadSave`); Bauteile, Container, Items, Zombies setzen es um. |

- **Version im Abbild:** `FAshfallSaveVersion` Zahl; ein unbekannter oder älterer Stand wird laut gemeldet und nicht still halb geladen.
- **Verweise auf Assets** immer als Soft-Pfad (`FSoftObjectPath`), nie als Zeiger. Verweise von Actor zu Actor als Index in der gespeicherten Liste.
- **Ablauf Laden:** Beim Start der Karte (Host) lädt das Subsystem den Slot, falls vorhanden; die Welt wird nach dem Spawn der Level-Actors angewendet (Bauteile neu erzeugen, Container und Slots über den stabilen Actor-Namen im Level wiederfinden). Spieler bekommen ihr Profil beim Beitritt, sobald ihr Pawn steht.
- **Ablauf Speichern:** Alles auf dem Server in einem Tick zusammenstellen, dann `SaveGameToSlot` (kleine Datei, später asynchron falls nötig).

## 4. Arbeitspakete

- [x] **M7a – Gerüst und Spielerprofile (gebaut 2026-12-15, Konsole getestet, wartet auf Abnahme).** Save-Klasse, Subsystem, Einstellungen; Profile für Position, Lebenspunkte, Hunger/Durst/Ausdauer, Rucksack, Ausrüstung. Speichern: Autosave-Timer, Taste F5 (nur Host), beim Beenden des Hosts, beim Verlassen eines Spielers. Laden: Profil beim Beitritt. Debug: `Ashfall.Save`, `Ashfall.DeleteSave`, `Ashfall.DumpSave`.
  - **Gebaut:** `UAshfallSaveGame`, `UAshfallSaveSettings`, `UAshfallSaveSubsystem` (`Source/Ashfall/Save/`). Datei: `Saved/SaveGames/Ashfall_Main.sav`. Gespeichert wird: alle 5 Minuten (Einstellung), mit **F5** (nur Host, Meldung "Game saved"), wenn ein Spieler geht, und wenn die Welt des Hosts schließt. Ein Profil enthält: lebt oder tot, Ort, Blickrichtung, Lebenspunkte, Hunger, Durst, Ausdauer, Rucksack mit Platz und Drehung, Ausrüstung mit Magazinfüllung. Ein toter Spieler kommt ohne Ausrüstung am Start wieder. Beim Beitritt wartet der Server, bis der Körper Play begonnen hat (dann sind die Startsachen schon gegeben) und ersetzt dann Ort, Werte und Inhalt. Solange ein Profil noch nicht angewendet ist, überschreibt der frische Körper es nicht.
  - **Schutz:** Eine Datei mit unbekannter Version oder die nicht lesbar ist, wird nie überschrieben. Ein Stand von einer anderen Karte wird nicht benutzt. Ohne Spieler wird nicht geschrieben (Ladewelt).
  - **Spieler-Schlüssel (Einschränkung Phase 1):** Das NULL-Subsystem vergibt bei jedem Start neue zufällige IDs, darum taugt die `UniqueNetId` noch nicht. Bis zum Steam-Schritt gilt der Gastname (`Survivor1` = Host, danach in Beitrittsreihenfolge). Mit Steam wird automatisch die echte ID benutzt (`GetPlayerKey`).
  - **Geprüft (Konsole, Listen Server):** Zustand herstellen (Hammer, Bretter, Nägel, Pistole im Slot, Hunger 40, Durst 25, Gesundheit 70, Ort), speichern, Prozess beenden, neu starten: gleicher Ort, gleiche Werte, gleiche 5 Teile mit gleichen Plätzen, Pistole im Pistolen-Slot. **Nicht geprüft:** Taste F5 und die Meldung von Hand, mehrere Spieler (kommt mit M7d), Gruppen-Tod löscht den Stand (M7d).
  - **Debug:** `Ashfall.Save`, `Ashfall.DeleteSave`, `Ashfall.DumpSave` (was der geladene Stand enthält), `Ashfall.DumpPlayers` (was jetzt gespeichert würde).
- [x] **M7b – Bauteile, Container, Items.** Alle gebauten Teile (Definition, Transform, Lebenspunkte, Tür offen, Stützdaten), Verrammelungen (auch die im Level gesetzten), Kisteninhalt, Loot-Container, Items am Boden, Todes-Beutel. **(gebaut 2026-12-15, Konsole getestet, wartet auf Abnahme)**
  - **Gespeichert:** gebaute Teile (Definition, Ort, Drehung, Lebenspunkte, Tür offen, auf Boden, Stützen mit Überhang-Schritt, Kisteninhalt), Bretter in Öffnungen (von gebauten Teilen und im Level gesetzte), Kisten und Schränke im Level (Inhalt), Todes-Beutel, Items am Boden (abgeworfene und die im Level liegenden).
  - **Laden:** Eine Runde nach Welt-Start (vorher haben neue Teile noch kein BeginPlay, also keine Truhe und keine Öffnungen). Gebaute Teile werden ohne Stützprüfung gesetzt, dann alle verbunden, dann **eine** Prüfung für alle (`RecheckSupport`). Dinge aus dem Level werden über ihren Namen gefunden: was im Stand fehlt (aufgehoben, eingestürzt), wird entfernt; was drin ist, bekommt den gespeicherten Zustand. Container im Level werden mit dem Gespeicherten **ersetzt** (das Auswürfeln beim Start gilt nicht mehr).
  - **Geprüft (Konsole):** Boden, Truhe mit 4 Brettern, Fensterwand mit 1 Brettlage, 1 abgeworfener Nagel-Stapel, Level-Container und Level-Items; speichern, Prozess beenden, neu starten, `Ashfall.DumpWorld` vorher und nachher: gleich (Teile, Stützen, Truhe, Bretter, Items). **Nicht geprüft:** aufgehobenes Level-Item verschwindet nach dem Laden, Tür offen, Todes-Beutel, kaputtes Bauteil mit Lebenspunkten unter Maximum.
  - **Debug:** `Ashfall.DumpWorld`, `Ashfall.DebugDropItem <Spieler> <Item> [Anzahl]`.
- [x] **M7c – Zombies, Tageszeit, Quest.** Lebende Zombies, Bevölkerung als "bereits ausgewürfelt", Tageszeit, `SharedQuestStage`. **(gebaut 2026-12-15, Konsole getestet, wartet auf Abnahme)**
  - **Gespeichert:** pro Zombie-Bevölkerung (im Level, nach Name): ob schon ausgewürfelt und welche Plätze noch geplant sind (so wird **nicht neu gewürfelt**); alle lebenden Zombies (Art, Ort, Blickrichtung, Lebenspunkte); lebende Menschen-Gegner im Level (nach Name: Ort, Lebenspunkte, tote und fehlende werden entfernt); Tageszeit, Wetter, `SharedQuestStage`.
  - **Laden:** Die Zombies der neuen Welt werden entfernt und durch die gespeicherten ersetzt, die Planung der Bevölkerung wird mit den gespeicherten Plätzen überschrieben. Zombies starten wieder ruhig (Zustand Idle), schlafende werden vom Zombie-Subsystem wieder nach Abstand eingeschläfert. **Tote Zombies und Leichen kommen nicht zurück** (nur ihre fallengelassenen Items am Boden).
  - **Geprüft (Konsole):** 11 Zombies (10 ausgewürfelt + 1 im Level), 1 getötet, Uhr 20.5 h und Quest-Stand 3 gesetzt, gespeichert, Prozess beendet, neu gestartet: 10 Zombies, **kein** neues Auswürfeln (Log "live here this match" fehlt), Uhr läuft ab 20.5 h weiter, Quest-Stand 3. **Nicht geprüft:** Menschen-Gegner (die Testkarte `L_Test_Warehouse` hat keine), verletzter Zombie mit weniger Lebenspunkten.
  - **Debug:** `Ashfall.DebugSetWorld <Stunden> <QuestStand>`, `Ashfall.DebugKillAi <Zombie|Enemy> [Anzahl]`; `Ashfall.DumpWorld` zeigt jetzt auch Zombies, Gegner, Zeit.
- [x] **M7d – Abschluss.** Meldungen im Spiel ("Game saved"), Gruppen-Tod löscht den Stand (Schalter), Mehrspielertest (Host + 3 Clients speichern, alle beenden, neu starten, Clients treten wieder bei und bekommen ihr Profil), Doku und Abnahmeschritte für Orhan. **(gebaut 2026-12-15, Konsole getestet, wartet auf Abnahme)**
  - **Meldungen:** "Game saved" bei F5 (nur Host; ein Client sieht "Only the host can save") und bei jedem Autosave (alle Spieler).
  - **Gruppen-Tod:** Der Stand wird gelöscht (Schalter `bDeleteSaveOnGroupWipe` in Project Settings > Game > Ashfall Save, Standard an); danach schreibt diese Welt nichts mehr. Schalter aus: der Lauf startet vom letzten Stand neu.
  - **Geprüft (Konsole, Host + 1 Client, zwei Prozess-Läufe):** Host und Client bekommen Sachen, Hunger, Durst, speichern; beide Prozesse beendet; neu gestartet, Client tritt wieder bei (neue zufällige Netz-ID): bekommt als `Survivor2` seinen Rucksack (4+2 Bretter, 3 Nägel) und Hunger 55 zurück, Host seinen Hammer. Gruppen-Tod: Datei danach weg.
  - **Nicht geprüft:** 4 Spieler, Steam-IDs, Meldung auf dem Bildschirm von Hand.

### Neue Systeme speichern: `IAshfallSaveable` (gebaut 2026-12-15)

**Regel (Definition of Done jedes Meilensteins):** Hat ein neues System Zustand, der einen Neustart überleben muss, wird er angeschlossen. Sonst geht er beim Laden verloren.

So geht es für einen Actor (Beispiel: `AAshfallSaveProbe`):
1. Von `IAshfallSaveable` (`Save/AshfallSaveable.h`) erben.
2. Alles, was bleiben soll, als `UPROPERTY(SaveGame)` markieren. Mehr ist meist nicht nötig. Asset-Verweise (`DA_...`) kommen als derselbe Asset zurück.
3. Was keine Eigenschaft ist (Zustand einer Komponente): `SaveExtra` / `LoadExtra` überschreiben (gleiche Reihenfolge schreiben und lesen).
4. Visuals oder Timer neu aufbauen: `OnLoadedFromSave()` (läuft, wenn alles gelesen ist und der Actor Play begonnen hat; `BeginPlay` sieht für gespawnte Actors schon die geladenen Werte).
5. Ein im Level gesetzter Actor wird über seinen Namen gefunden. Soll er verschwinden, wenn er im Stand fehlt (aufgehoben, zerstört): `RemoveWhenMissingFromSave()` gibt `true` zurück.
6. Der Actor muss allein über seine Klasse spawnbar sein.

Prüfen: `Ashfall.DumpWorld` zeigt `saveable ...`-Zeilen; zwei Läufe (speichern, Prozess beenden, neu starten) wie bei M7b.

**Nicht über das Interface gelaufen** (eigener Code, weil mehr als Eigenschaften): Bauteile samt Stützen, Bretter, Container, Pickups, Zombies, Gegner, Uhr, Spielerprofile. Das bleibt so; neue Systeme sollen das Interface benutzen.

**Geprüft (Konsole):** `AAshfallSaveProbe` (zwei Stück, Zahl, Text, Asset-Verweis, `SaveExtra`-Wert, eine nicht markierte Eigenschaft): nach Neustart gleiche Werte, die nicht markierte Eigenschaft ist wieder 0, `OnLoadedFromSave` lief. Debug: `Ashfall.DebugProbe`.

### Abnahme für Orhan (im Editor, ein Spieler)

1. Im Editor mit `L_Test_Warehouse` spielen. Ein paar Bretter und Nägel aufheben, einen Boden und eine Truhe bauen, Bretter in die Truhe legen, ein Item fallen lassen.
2. **F5** drücken. Erwartet: Meldung "Game saved".
3. Spiel beenden (Stop) und wieder starten. Erwartet: Du stehst an derselben Stelle, hast dieselben Sachen und Werte, Boden und Truhe (mit Inhalt) stehen, das fallengelassene Item liegt da, schon eingesammelte Level-Items fehlen weiterhin.
4. Zombies: Einen töten, F5, Stop, Start. Erwartet: Er bleibt tot, die anderen stehen etwa dort, wo sie waren, es werden keine neuen ausgewürfelt.
5. Eine Weile warten (Autosave nach 5 Minuten). Erwartet: "Game saved".
6. Den Stand löschen: Konsole `Ashfall.DeleteSave`, Stop, Start. Erwartet: frische Welt.
7. Tod: Sterben (alle). Erwartet: Game Over; nach Neustart ist der Stand weg (Standard "Hardcore").

## 5. Grenzen (bewusst)

- Kein Mehrfach-Slot, keine Cloud, keine Steam-Cloud-Anbindung.
- Spielerprofile gelten pro Host-Welt. Mit dem Steam-Schritt kommen echte Steam-IDs an die Stelle der NULL-IDs; die Schlüssel bleiben Texte der `UniqueNetId`.
- Fahrzeuge, Strom und Fallen gibt es noch nicht und werden entsprechend später aufgenommen.
