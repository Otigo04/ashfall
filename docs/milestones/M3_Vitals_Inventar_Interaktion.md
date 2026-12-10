# M3 – Items, Vitals, Inventar, Interaktion

> **Status:** in Arbeit · M3.0 (Item-Datenmodell) gebaut, M3a–M3c offen · **Größe:** L · **Hängt ab von:** M2 (erledigt) · **Nächster Meilenstein:** M4 – Kampf und Lärm-Events
> **Quelle:** `docs/ROADMAP.md` (M3), Regeln aus `CLAUDE.md` (Abschnitt 0, 3, 4, 5, 8).
> Mit Orhan wird Deutsch gesprochen; Code, Bezeichner, Kommentare und Commit-Messages sind Englisch.

## 1. Ziel

Eine Survival-Schleife im Koop: Der Spieler hat Vitalwerte, trägt Items in einem Inventar, nimmt sie aus der Welt und aus Loot-Containern (mit Server-Lock) und benutzt sie. Alles server-autoritativ und repliziert.

## 2. Verbindliche Entscheidungen (Orhan, 2026-12-10)

- **Anzeige wie Project Zomboid:** Der Spieler sieht **keine Prozentwerte**, nur **Moodles** (Symbole mit Stufen, z. B. „Hungrig“ ab etwa 60 % Sättigung). Schwellen sind Tuning-Werte (Data Asset), keine Magic Numbers.
- **Intern** laufen Hunger und Durst als **Bedürfnis-Skala**: 0 = alles gut, 100 = am schlimmsten. Essen und Trinken haben **negative** Beträge (Bohnendose = Hunger −30).
- **Item-Effekte** im Datenmodell: nur **Gesundheit, Hunger, Durst, Ausdauer**. Wärme, Nässe, Blutung und Infektion kommen später als Erweiterung der Effekt-Liste.
- Reihenfolge: erst Item-Daten (M3.0), dann Vitals (M3a), Inventar (M3b), Interaktion und Loot-Container (M3c). Die Namen M3a–c bleiben wie in `M2_Framework.md` referenziert.

## 3. M3.0 – Item-Datenmodell (gebaut)

**Ein DataAsset pro Item:** `UAshfallItemDefinition`, Ablage `Content/Ashfall/Items/<Kategorie>/DA_Item_<Kategorie>_<Name>`. Ein neues Item braucht keinen Code.

| Feld | Bedeutung |
|---|---|
| `DisplayName`, `ShortName`, `Description`, `Icon` | Anzeige |
| `ItemTags` | Gameplay-Tags: `Item.Consumable.Food/Drink/Medical`, `Item.Material`, `Item.Tool`, `Item.Ammo`, `Item.Weapon.*` |
| `Weight` | kg pro Stück (Tragelast, M3b) |
| `Size`, `MaxStack` | Raster-Zellen (ca. 10 cm pro Zelle) und Stapelgröße |
| `BaseValue` | Tauschwert für Handel (M8), 0 = unverkäuflich |
| `bConsumable`, `UseTimeSeconds`, `Effects` | Verbrauch: Liste aus (Wert, Betrag), z. B. `Hunger −30`, `Gesundheit +60` |
| `bHasDurability`, `MaxDurability` | Verschleiß (Werkzeug, Waffen) |
| `WorldMesh`, `WorldParts` | Mesh am Boden, plus Deckel/Kappen mit Pivot in cm (`FAshfallItemPart`) |
| `WorldScale` | Größe in der Welt (Start: 2,5-fach, echte Maße wirken neben dem Charakter zu klein) |
| `Weapon`, `Caliber` | nur Waffen und Munition |

`HealAmount` (Alpha) ist veraltet und wird beim Laden automatisch zu einem `Health`-Effekt. Hilfsfunktion `GetEffectAmount(Stat)`.

**17 Loot-Items** sind importiert (Meshes, Materialien, DataAssets): Essen (Bohnen, Fisch, Energieriegel), Trinken (Wasserflasche, Feldflasche), Medizin (Verbandkasten, Schmerzmittel, Antibiotika), Material (Seil, Schrott, Nägel, Brett, Klebeband), Werkzeug (Taschenlampe, Feuerzeug, Batterie), Munition (5.56). Alle Zahlen stehen in einer Tabelle in `Tools/Scripts/Import-LootItems.py` (Skript erneut ausführbar, ersetzt statt zu duplizieren).

**Schaufenster:** `Maps/Dev/L_Dev_ItemShowcase` zeigt alle Items mit Beschriftung (erzeugt von `Tools/Scripts/Make-ItemShowcase.py`).

**Bekannte offene Punkte M3.0:**
- Icons (`T_Icon_Item_*`) fehlen noch für die 17 Items (kommen mit dem Inventar-UI in M3b).
- Die `UCX_`-Kollisionsboxen aus den FBX werden vom Import nicht übernommen, die Meshes haben keine einfache Kollision. Wird in M3b nötig (Items fallen lassen), Lösung dann per Box aus den Bounds.
- Das Öffnen von Deckeln (Animation aus den `.blend`-Daten) ist noch nicht gebaut, die Daten liegen im Item.
- Die Zahlen (Gewicht, Effekte, Werte) sind Startwerte zum Balancing.

## 4. M3a – Vitals (offen)

`USurvivalStatsComponent` am PlayerState oder Character (Entscheidung im Plan), repliziert: Health, Stamina, Hunger, Durst. Server verändert, Clients lesen per `OnRep`. Moodle-Schwellen als Data Asset, lokale UI zeigt nur Moodles. Items mit `Effects` wirken hier (Server-Funktion `ApplyItemEffects`). Stamina-Kosten für Sprint (aus M2 offene Grenze: saubere Prediction).

## 5. M3b – Inventar (offen)

Server-autoritatives Rasterinventar (Alpha-Code als Vorlage, nicht replizierbar), Tragelast aus `Weight`, Laufzeit-Item als repliziertes Paket (Item, Anzahl, Haltbarkeit) über `FFastArraySerializer`. Icons und Inventar-UI.

## 6. M3c – Interaktion und Loot-Container (offen)

`IAshfallInteractable` (aus M2) für Pickups und Container. Loot-Container mit **Server-Lock** (immer nur ein Spieler gleichzeitig), Loot-Tabellen nach `ItemTags`. Ersetzt den Test-Schalter aus M2.

## 7. PIE-Abnahme M3.0 (für Orhan)

1. Editor öffnen, `L_Dev_ItemShowcase` laden, Play im Editor (1 Spieler). Erwartet: 17 Items liegen in Reihen auf dem Boden, jedes mit Namensschild, Dosen und Flaschen haben Deckel/Kappen oben drauf.
2. Im Content Browser `Items/Food/DA_Item_Food_CannedBeans` öffnen. Erwartet: Name, Gewicht 0,4, Stack 4, Effekt „Hunger −30“, Tag `Item.Consumable.Food`.
3. Dort Hunger auf −40 ändern, speichern. Erwartet: lässt sich ändern ohne Compile.
4. `Maps/Dev/L_Test_Warehouse` laden, Play. Erwartet: Lagerhaus ohne Gegner, Spieler spawnt, Lampe mit `F` geht an.

## 8. Definition of Done (gesamt M3)

- [x] M3.0: Datenmodell, 17 Items importiert, Schaufenster-Level
- [ ] M3a: Vitals repliziert, Moodles, Item-Effekte wirken serverseitig
- [ ] M3b: Inventar repliziert, Tragelast, UI
- [ ] M3c: Loot-Container mit Server-Lock, Pickups repliziert
- [ ] 2-Spieler- und 3–4-Spieler-PIE-Test, Testprotokoll aktualisiert
