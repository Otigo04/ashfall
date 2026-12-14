# M6 – Basisbau

> **Status:** Plan von Orhan bestätigt (2026-12-14); M6a von Orhan abgenommen (2026-12-14); als Nächstes M6b · **Größe:** L · **Hängt ab von:** M3 (Inventar, Container), M5 (Zombies)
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
- [ ] **M6b – Verrammeln.** Testhaus mit Türen und Fenstern; Bretter davor nageln, mehrere Lagen, wieder abreißen; Bauzeit und Lärm beim Hämmern.
- [ ] **M6c – Zombies greifen an.** Bauteile haben Lebenspunkte; versperrt eines den Weg, schlagen Zombies es kaputt.
- [ ] **M6d – Freies Bauen.** Boden, Wand, Türrahmen, Tür, Dach mit Einrastpunkten; ohne Stütze stürzt es ein.
- [ ] **M6e – Basis nutzen.** Gemeinsame Lagerkiste, Werkbank als Objekt, Doku, 3–4-Spieler-Test.

### Zurückgestellt (Orhan, 2026-12-14: "wann anders")
- Nacharbeit am Baumodus und kleinere Fehler. Einzelheiten noch nicht benannt: vor der Arbeit daran bei Orhan erfragen.

## 5. Grenzen (bewusst)

- **Speichern kommt erst mit M7.** Bis dahin ist die Basis nach einem Neustart weg.
- Kein Skilltree, keine Baupläne, kein Strom, keine Fallen (später).
- Vorhandene Gebäude "übernehmen" (Zustand, Strom, Anbau) über das Verrammeln hinaus: eigener späterer Schritt.
