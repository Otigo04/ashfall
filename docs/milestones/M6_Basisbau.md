# M6 – Basisbau

> **Status:** Plan von Orhan bestätigt (2026-12-14); M6a von Orhan abgenommen (2026-12-14); M6b von Orhan abgenommen (2026-12-15); M6c von Orhan abgenommen (2026-12-15); als Nächstes M6d · **Größe:** L · **Hängt ab von:** M3 (Inventar, Container), M5 (Zombies)
> **Quelle:** `docs/ROADMAP.md` (M6), `CLAUDE.md` Abschnitt 4 und 5.5, `docs/LORE_AND_GDD.md` Abschnitt 9.3.
> Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare, Commit-Messages und Texte im Spiel sind Englisch.

## 1. Ziel

Wie in Project Zomboid: erst ein **vorhandenes Haus verrammeln**, dann **frei bauen**. Material kostet, Hämmern macht Lärm, Zombies reißen ein, was im Weg steht. Alles serverautoritativ und für 2–4 Spieler.

## 2. Entscheidungen (Orhan, 2026-12-14)

1. Reihenfolge: Verrammeln vor freiem Bauen.
2. Ein **Hammer** ist Pflicht-Werkzeug (bei sich tragen, Rucksack oder Hand).
3. In M6 ist alles baubar, sobald Material da ist; Freischalten per Skilltree später.

## 3. Architektur und Replikation

| Klasse | Aufgabe |
|---|---|
| `UAshfallBuildPieceDefinition` (`DA_BuildPiece_*`) | Name, Mesh, Kosten, Werkzeug-Tag, Einrastpunkte. Neues Teil = neues Asset, kein Code |
| `AAshfallBuildPiece` | ein gesetztes Teil; repliziert nur seine Definition, danach Netz-Dormancy |
| `UAshfallBuildingComponent` (am Spieler) | lokal: Baumodus und Vorschau; Server: `Server_Place` prüft alles neu |
| `UAshfallBuildSettings` | Liste der baubaren Teile, Reichweite, Drehschritt, Einrastabstand |

- **Client:** zeigt die Vorschau (grün/rot) mit denselben Regeln, die der Server anwendet. Er ändert nichts.
- **Server:** prüft Teil erlaubt, Spieler lebt, Werkzeug, Material, Abstand, Boden, Platz, Sichtlinie; zieht Material ab und erzeugt das Teil.
- **Ein Actor je Teil** (mit Dormancy) statt der in `CLAUDE.md` 4.3 genannten Sammelliste: einfacher und für einige hundert Teile ausreichend. Sammelliste/ISM erst, wenn Messungen es verlangen.

## 4. Arbeitspakete

- [x] **M6a – Bauen an sich (gebaut 2026-12-14).** Baumodus (`B`), Vorschau grün/rot, drehen (`R`), setzen (linke Maustaste), verlassen (`B` / rechte Maustaste). Ein Teil: `DA_BuildPiece_WoodFence` (2,0 × 1,2 m) kostet 3 Bretter + 1 Nägel, Hammer (`DA_Item_Tools_Hammer`) nötig. Zäune rasten Ende an Ende ein. Hammer, Bretter und Nägel liegen am Start von `L_Test_Warehouse`. Modelle: `Tools/Scripts/Make-BuildMeshes.py` (Blender), Assets: `Tools/Scripts/Make-BuildPieces.py`.
  - **Debug:** `Ashfall.DebugBuild <Spieler> <X> <Y> <Yaw>`, `Ashfall.DebugBuildMode`, `Ashfall.DebugBuildPlace`, `Ashfall.DebugBuildCount` (mit `log LogAshfall Verbose`: Kollision, Navmesh, Blockierer).
  - **Geprüft:** Bauen auf Host und Client, Material wird abgezogen, spät beigetretener Client sieht die Zäune, bündig und über Eck, Ablehnung (zu weit, Platz belegt, kein Material), Navmesh unter dem Zaun unterbrochen. **Nicht geprüft:** echte Tasten `B`/`R`/Maus (Tests liefen über Konsolenbefehle), Zombies um Zäune herum, 3–4 Spieler.
  - **Bekannt:** Zombies können bis M6c über den Zaun hinweg zuschlagen und ihn nicht zerstören.
- [x] **M6b – Verrammeln (gebaut 2026-12-14, von Orhan abgenommen 2026-12-15).** Türen und Fenster eines Hauses lassen sich in bis zu 3 Lagen mit Brettern verrammeln und wieder aufmachen.
  - **Bedienung:** auf die Öffnung zielen, `E` = eine Lage Bretter davor nageln (4 s), `G` = eine Lage abreißen (2,5 s). Erneut `E` oder Weggehen bricht ab (kein Materialverlust). Die Eingabeaufforderung zeigt Lagen und Fortschritt. Hammer nötig; eine Lage kostet 2 Bretter + 1 Nägel, beim Abreißen kommt die Hälfte (abgerundet) zurück. Hämmern macht alle 1,2 s `Noise.Hammer` (1500 cm).
  - **Technik:** `AAshfallBarricadeSlot` (`Source/Ashfall/Building/`) ist die Öffnung, im Level von Hand gesetzt. `UAshfallBarricadeDefinition` (`DA_Barricade_Door`, `DA_Barricade_Window`) legt Lagen-Meshes, Kosten, Werkzeug, Zeiten, Lärm und Lebenspunkte pro Lage fest. `AshfallBuildSupplies` ist die gemeinsame Material- und Werkzeugprüfung. Server-autoritativ: der Server prüft Werkzeug, Material, Lebenszustand und Abstand, zählt die Zeit, nimmt das Material erst am Ende und setzt `LayerCount` (repliziert mit `OnRep`, Netz-Dormancy, späte Beitreter sehen den Stand). Pro Öffnung arbeitet nur ein Spieler. Jede Lage sperrt Kollision, Kugeln und das Navmesh.
  - **Testkarte:** `L_Test_Warehouse`. Das Rolltor ist hochgefahren, dahinter liegt ein kleines Gelände (Boden, Weg, Hügel, Bäume, Steine) mit dem Testhaus (2 Türen, 3 Fenster), 30 m vom Tor. Dort liegen Hammer, 24 Bretter und 20 Nägel bereit (zusätzlich zum Material am Start). Skripte: `Tools/Scripts/Make-BarricadeMeshes.py` (Blender) und `Tools/Scripts/Make-Barricades.py` (Unreal, über das Python-Werkzeug des Editor-MCP).
  - **Geprüft (Konsole, PIE als Listen Server):** Lage bauen (Bretter 12→10, Nägel 6→5), abreißen (+1 Brett), Abbruch beim Weggehen ohne Verlust, Replikation auf einen Client (beide sehen 2 Lagen), Navmesh (offene Tür begehbar, eine Lage sperrt, der Weg führt dann durch die andere Tür). **Nicht geprüft:** echte Tasten `E`/`G` und die Anzeige der Eingabeaufforderung, Ablehnungsmeldungen (kein Hammer / zu wenig Material), 3–4 Spieler, Hammerlärm mit `Noise.Hammer` (Tag wird erst nach Neustart des Editors geladen), Zombies am Haus.
  - **Debug:** `Ashfall.DebugBarricade [Lagen]` (listet die Öffnungen, mit Zahl: setzt alle), `Ashfall.DebugBoard <Up|Down> [Spieler]` (die nächste Öffnung bearbeiten), `Ashfall.DebugBarricadePath <X1> <Y1> <X2> <Y2>` (Navmesh-Weg prüfen).
  - **Bekannt:** Türöffnungen brauchen mindestens 1,2 m Breite, sonst kommt kein Zombie durch das Navmesh (bei 1,0 m wurde die Tür vom Navmesh gesperrt). Die Lagen sind im Editor alle sichtbar (damit man die Passform sieht), im Spiel nur die gebauten. Bretter sitzen auf der +X-Seite des Slots (im Haus innen). Keine Fenster- und Türflügel, kein Glas. Zombies zerstören die Bretter erst mit M6c; `HealthPerLayer` ist dafür schon da.
- [x] **M6c – Zombies greifen an (gebaut und von Orhan abgenommen 2026-12-15, Feinschliff später).** Bauteile haben Lebenspunkte; versperrt eines den Weg zu einem Spieler, schlagen Zombies es kaputt.
  - **Ablauf:** Der Zombie jagt (oder sucht, oder geht einem Geräusch nach) und der Navmesh-Weg zum Ziel ist nur teilweise begehbar oder fehlt. Dann sucht er das zerstörbare Teil im Umkreis von 7 m, das ihn den kleinsten Umweg kostet, geht zu einem Standpunkt davor (auf seiner Seite) und schlägt zu (gleiche Animation und gleicher Takt wie ein Angriff auf Spieler, ca. 2 s pro Schlag). Fällt das Teil, fragt er den Weg neu und läuft hindurch. Ist ein anderer Weg offen (zweite Tür), nimmt er den. Mehrere Zombies am selben Teil addieren ihren Schaden.
  - **Zahlen (alles in Data Assets):** Zombie `StructureDamage` 15 pro Schlag (`DA_Zombie_*`, Kategorie `Zombie|Breach`, 0 = zerstört nichts). Lage einer Verrammelung `HealthPerLayer` 150 = 10 Schläge, ca. 21 s je Lage, ca. 67 s für 3 Lagen mit einem Zombie. Zaun `MaxHealth` 200 (`DA_BuildPiece_WoodFence`), ca. 28 s. Die äußere Lage geht zuerst; eine neue oder übrig gebliebene Lage hat danach wieder volle Lebenspunkte (Reparatur durch Teilschaden bleibt M6e).
  - **Maximale Stufe hält (Orhan, 2026-12-15):** Sind alle 3 Lagen einer Öffnung gebaut, können Zombies sie nicht mehr zerstören (`IsBreakable` ist dann falsch, sie suchen sich kein Ziel dort); nur ein Spieler reißt sie ab. Mit 1 oder 2 Lagen brechen sie weiter durch. Schalter im Data Asset: `bFullBarricadeHoldsAgainstZombies` (Standard an, Kategorie `Barricade|Durability`). Zäune haben nur eine Stufe und bleiben zerstörbar. Headless geprüft: 2 Lagen, ein Zombie bricht 2 Lagen in ca. 45 s und geht zur nächsten Öffnung; 3 Lagen, in 130 s kein einziger Schlag.
  - **Technik:** `IAshfallBreakable` (`Source/Ashfall/Building/AshfallBreakable.h`): `IsBreakable`, `GetBreakStandPoint`, `GetBreakContactPoint`, `ApplyStructureDamage`. Umgesetzt von `AAshfallBarricadeSlot` und `AAshfallBuildPiece`; der Zombie kennt nur das Interface. `UAshfallBreakableRegistry` (World-Subsystem) hält die zerstörbaren Teile, damit nicht alle Actors durchsucht werden. Zombie-Hirn: `ThinkBreach` in `AshfallZombieController.cpp` (`GoTo` merkt sich über einen Teilpfad, dass der Weg gesperrt ist). Lebenspunkte nur auf dem Server. Jeder Schlag sendet ein flüchtiges, unzuverlässiges Multicast (`Multicast_Hit`) für Splitter und Ton; der Stand (`LayerCount`, Zaun weg) repliziert wie in M6a/M6b. Der Zaun wird beim letzten Schlag überall ausgeschaltet und 1,5 s später entfernt.
  - **Splitter und Ton:** `AAshfallDebrisFX` (Splitter als kleine Streifen, fliegen, prallen auf dem Boden ab, schrumpfen, Tick nur solange welche da sind, höchstens 160). Töne `SW_Wood_Hit_01..03`, `SW_Wood_Break_01..02` (`Content/Ashfall/Audio/SFX/Building/`) sind selbst erzeugte Platzhalter (`Tools/Scripts/Make-WoodSounds.py`, numpy, keine Aufnahmen, kein KI-Audio; Quellen in `SourceArt/Building/Sounds/`). Eingetragen über `Tools/Scripts/Make-BreakFeedback.py` in das Feld `Break` von `DA_Barricade_Door`, `DA_Barricade_Window`, `DA_BuildPiece_WoodFence`. Echte Aufnahmen und sichtbare Schäden am Brett (Risse) kommen in der Politur.
  - **Geprüft (Konsole, PIE als Listen Server):** Zombie vor 1 Lage (10 Schläge, Lage fällt, Zombie läuft durch); 3 Lagen (ca. 67 s, danach Treffer auf den Spieler im Haus); Zaun-Gehege mit Spieler darin (Zaun fällt nach ca. 28 s, Zombie geht hindurch); Zaun per `Ashfall.DebugBreak` (fällt, Navmesh offen); 2 Spieler: Client sieht den Lagenverlust, der Multicast kommt beim Client an. **Nicht geprüft:** Ton und Splitter mit eigenen Augen und Ohren, 3–4 Spieler, mehrere Zombies am selben Teil, Zombie im Haus gegen Spieler draußen.
  - **Debug:** `Ashfall.DebugBreak [Schaden] [Spieler]` (listet die zerstörbaren Teile; mit Zahl bekommt das nächste einen Schlag), `log LogAshfall Verbose` zeigt den Weg des Zombies zum Standpunkt.
  - **Bekannt:** Kann der Zombie den Spieler über den Zaun hinweg treffen, schlägt er den Spieler und nicht den Zaun. Jedes Teil im Umkreis von 7 m, das den Umweg verkürzt, kann gewählt werden (auch ein Zaun, wenn der Spieler auf einer unerreichbaren Klippe steht). Beim Aufbrettern durch einen Spieler und gleichzeitigem Zerstören gewinnt die Reihenfolge der Server-Ticks (keine Sonderbehandlung). Die Testkarte hat einen festen Test-Zombie `M6c_TestZombie` bei 4500 / -700 vor dem Haus; weitere holt man mit `Ashfall.DebugZombiePlace <Index> <X> <Y> <Yaw>`.
- [ ] **M6d – Freies Bauen (Plan von Orhan bestätigt 2026-12-15).** Boden, Wand, Türrahmen, Fensterwand, Dach mit Einrastpunkten; ohne Stütze stürzt es ein. Teile 200 cm breit, Wände 300 cm hoch (Raster 100/200/400); alle Werte in `DA_BuildPiece_*`. Entscheidungen: Dach erst flach; kein Türflügel in M6d (Öffnungen werden verrammelt, Türflügel später mit M6e); Abreißen mit Hammer gibt die Hälfte des Materials zurück (abgerundet); Stütze = einfache Verbindungsregel (ein Pfad zurück zu einem Boden auf dem Gelände hält, kein Gewichtssystem wie in Valheim; die Struktur lässt das später zu).
  - [x] **M6d-1 – Einrast-Arten, Boden, Wand (gebaut 2026-12-15, wartet auf Abnahme).**
    - **Technik:** `FAshfallBuildSocket` (Art, Ort, Winkel) in `UAshfallBuildPieceDefinition`: `Offers` (hier kann etwas andocken) und `Attaches` (damit dockt das Teil an). Arten: `FloorEdge`, `WallTop` (für das Dach, M6d-3). Zwei Sockel passen, wenn sie einander ansehen: Gierwinkel des neuen Teils + Anlegewinkel = Angebotswinkel + 180. `bMustAttach` (Wand): nur an einem Partner baubar, sonst "It has to join a floor or a wall". Ohne `bMustAttach` (Boden) darf das Teil auch frei auf dem Gelände stehen (`GroundPointsCm`, `GroundToleranceCm`). `UAshfallBuildingComponent::FindSocketSnap` zieht die Vorschau auf den besten Sockel (Einstellung `SocketSnapDistanceCm` 130); der Server prüft dieselbe Regel neu (`AttachToleranceCm` 8 cm, `AttachYawToleranceDegrees` 4°). Zäune rasten weiter über `SnapPointsCm` ein.
    - **Teile:** `DA_BuildPiece_WoodFloor` (200 × 200 × 20, 6 Bretter + 3 Nägel, 300 Lebenspunkte), `DA_BuildPiece_WoodWall` (200 × 20 × 300, 4 Bretter + 2 Nägel, 400 Lebenspunkte; beide Seiten wählbar, je nach Blickrichtung). Reihenfolge der Taste Q: Zaun, Boden, Wand (`Config/DefaultGame.ini`). Modelle: `Make-BuildMeshes.py` (Blender), Assets und Material am Start der Testkarte: `Make-BuildKit.py` (headless, nach einem C++-Build; 48 Bretter und 20 Nägel zusätzlich).
    - **Geprüft (Konsole, Listen Server):** Wand ohne Boden abgelehnt; Boden frei auf dem Gelände; Wand rastet auf der Kante ein (Gierwinkel 90°, Fuß genau auf der Oberseite des Bodens); zweiter Boden rastet an der Kante des ersten ein; Wände an allen vier Kantenarten; doppelte Wand am selben Platz und Boden in einer Kiste abgelehnt ("Something is in the way"). **Nicht geprüft:** Vorschau und Tasten von Hand, Optik, Client-Ansicht der neuen Teile, 3–4 Spieler.
    - **Debug:** `Ashfall.DebugBuild <Spieler> <X> <Y> <Yaw> [Teil-Nr.] [Z-Zugabe] [snap]` (Teil-Nr. 0 Zaun, 1 Boden, 2 Wand; mit `snap` wie die Vorschau).
  - [ ] **M6d-2 – Türrahmen und Fensterwand** mit automatischem Verrammeln (`AAshfallBarricadeSlot` wird mit dem Teil gesetzt).
  - [ ] **M6d-3 – Dach, Stützprüfung, Einsturz.**
  - [ ] **M6d-4 – Abreißen (`G`), Doku, Test mit 2 Spielern.**
- [ ] **M6e – Basis nutzen.** Gemeinsame Lagerkiste, Werkbank als Objekt, Doku, 3–4-Spieler-Test.

### Zurückgestellt (Orhan, 2026-12-14: "wann anders")
- Nacharbeit am Baumodus und kleinere Fehler. Einzelheiten noch nicht benannt: vor der Arbeit daran bei Orhan erfragen.

## 5. Grenzen (bewusst)

- **Speichern kommt erst mit M7.** Bis dahin ist die Basis nach einem Neustart weg.
- Kein Skilltree, keine Baupläne, kein Strom, keine Fallen (später).
- Vorhandene Gebäude "übernehmen" (Zustand, Strom, Anbau) über das Verrammeln hinaus: eigener späterer Schritt.
