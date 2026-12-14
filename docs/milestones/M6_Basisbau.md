# M6 – Basisbau

> **Status:** Plan von Orhan bestätigt (2026-12-14); M6a von Orhan abgenommen (2026-12-14); M6b von Orhan abgenommen (2026-12-15); nächster Schritt M6c · **Größe:** L · **Hängt ab von:** M3 (Inventar, Container), M5 (Zombies)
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
- [ ] **M6c – Zombies greifen an.** Bauteile haben Lebenspunkte; versperrt eines den Weg, schlagen Zombies es kaputt.
- [ ] **M6d – Freies Bauen.** Boden, Wand, Türrahmen, Tür, Dach mit Einrastpunkten; ohne Stütze stürzt es ein.
- [ ] **M6e – Basis nutzen.** Gemeinsame Lagerkiste, Werkbank als Objekt, Doku, 3–4-Spieler-Test.

### Zurückgestellt (Orhan, 2026-12-14: "wann anders")
- Nacharbeit am Baumodus und kleinere Fehler. Einzelheiten noch nicht benannt: vor der Arbeit daran bei Orhan erfragen.

## 5. Grenzen (bewusst)

- **Speichern kommt erst mit M7.** Bis dahin ist die Basis nach einem Neustart weg.
- Kein Skilltree, keine Baupläne, kein Strom, keine Fallen (später).
- Vorhandene Gebäude "übernehmen" (Zustand, Strom, Anbau) über das Verrammeln hinaus: eigener späterer Schritt.
