# M3 – Items, Vitals, Inventar, Interaktion

> **Status:** in Arbeit · M3.0 (Item-Datenmodell) und M3a (Vitals), M3b (Inventar) und M3c (Container, Tod-Tasche) gebaut und von Orhan abgenommen (2026-12-10); Alpha-Code entfernt · **Größe:** L · **Hängt ab von:** M2 (erledigt) · **Nächster Meilenstein:** M4 – Kampf und Lärm-Events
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
| `WorldScale` | Größe in der Welt (Start: 2,0-fach, echte Maße wirken neben dem Charakter zu klein) |
| `Weapon`, `Caliber` | nur Waffen und Munition |

`HealAmount` (Alpha) ist veraltet und wird beim Laden automatisch zu einem `Health`-Effekt. Hilfsfunktion `GetEffectAmount(Stat)`.

**17 Loot-Items** sind importiert (Meshes, Materialien, DataAssets): Essen (Bohnen, Fisch, Energieriegel), Trinken (Wasserflasche, Feldflasche), Medizin (Verbandkasten, Schmerzmittel, Antibiotika), Material (Seil, Schrott, Nägel, Brett, Klebeband), Werkzeug (Taschenlampe, Feuerzeug, Batterie), Munition (5.56). Alle Zahlen stehen in einer Tabelle in `Tools/Scripts/Import-LootItems.py` (Skript erneut ausführbar, ersetzt statt zu duplizieren).

**Schaufenster:** `Maps/Dev/L_Dev_ItemShowcase` zeigt alle Items mit Beschriftung (erzeugt von `Tools/Scripts/Make-ItemShowcase.py`).

**Bekannte offene Punkte M3.0:**
- Icons (`T_Icon_Item_*`) fehlen noch für die 17 Items (kommen mit dem Inventar-UI in M3b).
- Die `UCX_`-Kollisionsboxen aus den FBX werden vom Import nicht übernommen, die Meshes haben keine einfache Kollision. Wird in M3b nötig (Items fallen lassen), Lösung dann per Box aus den Bounds.
- Das Öffnen von Deckeln (Animation aus den `.blend`-Daten) ist noch nicht gebaut, die Daten liegen im Item.
- Die Zahlen (Gewicht, Effekte, Werte) sind Startwerte zum Balancing.

## 4. M3a – Vitals (erledigt 2026-12-10)

**Umsetzung (2026-12-10):**
- `UAshfallSurvivalStatsComponent` (`Source/Ashfall/Survival/`) am Character: Hunger, Durst, Ausdauer. Gesundheit bleibt in `UAshfallHealthComponent` (jetzt ebenfalls am Character). Namensabweichung zu `USurvivalStatsComponent` in CLAUDE.md ist gewollt (Projekt-Präfix).
- Nur der Server ändert Werte, per Timer (`VitalsTickSeconds`, kein Tick). Replikation nur an den Besitzer (`COND_OwnerOnly`), `OnRep_Vitals` / `OnRep_Exhausted`.
- Hunger/Durst steigen mit der Zeit (Standard: Hunger 120 min, Durst 75 min bis 100). Bei 100 gibt es Schaden pro Sekunde. Ab Schweregrad 0,6 regeneriert Ausdauer langsamer.
- Ausdauer: Sprint kostet nur bei Bewegung. Leer = erschöpft, erst ab 25 % wieder Sprint. Der Server entscheidet, der Client folgt per Replikation.
- Alle Zahlen und die Moodle-Stufen stehen in `UAshfallVitalsSettings` (Projekteinstellungen > Game > Ashfall Vitals, Defaults im Konstruktor, Config in `DefaultGame.ini`). Welt-Rate: `AAshfallGameState::SurvivalRateMultiplier` (Standard 1, später aus dem Schwierigkeitsgrad).
- HUD: `UAshfallMoodleWidget` unten links, nur Text-Kacheln mit farbigem Streifen, **keine Zahlen**. Icons (`Icon` in der Stufe) sind vorbereitet, aber noch nicht gezeichnet.
- `ApplyItemEffects(Item)` (Server) setzt die `Effects` der Items um.
- Debug (nur Server, nicht Shipping): `Ashfall.DebugSetVital <Name|Index> <Health|Hunger|Thirst|Stamina> <Wert>`, `Ashfall.DebugUseItem <Name|Index> <Itemname>`. Das Debug-Overlay (`Ashfall.DebugOverlay`) zeigt dem Besitzer die Rohwerte über dem Kopf.

**Bekannte Grenzen:**
- Sprint-Prediction: Läuft die Ausdauer leer, sprintet der Client noch bis der Server-Zustand ankommt (ca. ein Ping) und wird dann korrigiert. Sauber löst das ein Saved-Move-Flag im Movement-Component (später, falls es stört).
- Gesundheit 0 hat noch keine Folge (Tod/Downed/Respawn kommen in M4).
- Wärme, Nässe, Verletzungen sind nicht in M3a (siehe `LORE_AND_GDD.md`), das Modell ist erweiterbar (`EAshfallItemStat`, Moodle-Stufen pro Wert).

## 5. M3b – Inventar (in Arbeit, B1 gebaut)

Das Alpha-Inventar (`UAshfallInventoryComponent`, Interaktion, Widget) wird zu einem server-autoritativen, replizierten Inventar umgebaut, nicht neu geschrieben.

**Entscheidungen (Orhan, 2026-12-10):**
- Layout: links Ausrüstung, Mitte eigenes Inventar, rechts Loot (nur sichtbar bei offenem Container oder Tasche).
- Ausrüstungsslots: Rücken (Langwaffe), Pistole, Primär, Sekundär. Erlaubte Slots stehen als Daten im `DA_Item_*`.
- **Taschenlampe wird ein Item.** Sie muss in einer Hand gehalten werden (z. B. Sekundär links, Primär rechts eine Brechstange). Die heutige Taschenlampe am Character (`F`) entfällt dann.
- **Rechtsklick auf ein Item öffnet ein Kontextmenü** mit den möglichen Aktionen (Essen/Trinken, Benutzen, Ausrüsten, Wegwerfen, ...).
- Tasten: `E` aufheben/durchsuchen, `Tab` Inventar.
- Beim Tod entsteht eine Tasche mit dem ganzen Loot (Container, M3c).

**Schritte:**
- [x] B1: Replikation (`FFastArraySerializer`, nur an den Besitzer), `Server_MoveItem`, `Server_UseItem`, Inventar am Character, Debug `Ashfall.DebugGiveItem`, Konsole `AshfallInvMove` / `AshfallInvUse`, Overlay zeigt den Beutel. Von Claude mit Host und Client geprüft.
- [x] B2: Ausrüstungsslots (`EAshfallEquipSlot`: Rücken, Pistole, Primär, Sekundär; `AllowedSlots` im `DA_Item_*`), `Equip` / `Unequip` mit Server-RPCs, Konsole `AshfallInvEquip <Id> <Slot 0-3>` / `AshfallInvUnequip <Slot>`. Taschenlampe ist ein Item (Tag `Item.Tool.Flashlight`, Slot Sekundär): `F` schaltet nur mit der Lampe in der Hand, Ablegen schaltet sie aus. Daten per `Tools/Scripts/Set-ItemEquipSlots.py`. Von Claude mit Host und Client geprüft. Noch offen: Haltbarkeit/Batterie der Lampe, Lampe an der linken Hand statt an der Kapsel.
- [x] B3: Inventar-Fenster `UAshfallInventoryScreen` (nur in Code gezeichnet): links Ausrüstung, Mitte Beutel. `Tab` öffnet/schließt (auch `Esc`), währenddessen steht der Charakter. Ziehen mit der Maus, `R` dreht beim Ziehen, Doppelklick (Essen / Ausrüsten / Ablegen), Rechtsklick-Menü (Essen/Trinken/Anwenden/Benutzen, Ausrüsten: <Slot>, Ablegen, Drehen), Tooltip mit Gewicht und Effekten (z. B. "Hunger -30"). Alles läuft über Server-RPCs. Neu: `Server_UnequipItemTo` (Ausrüstung direkt auf eine Zelle ziehen). Von Claude mit Host und Client per Maus geprüft. **Bewusst noch nicht drin:** "Wegwerfen" im Menü (kommt mit B4, braucht replizierte Pickups) und das Loot-Panel rechts (M3c, Container). Die Alpha-Teile (`UAshfallInventoryWidget`, `UAshfallInteractionComponent`) hängen nicht am Framework-Character und werden am Ende von M3 entfernt.
- [x] B4: Tragelast und Wegwerfen/Aufheben. **Tragelast:** 25 kg ohne Nachteil (`CarryCapacityKg`, Projekteinstellungen > Ashfall Vitals > Carrying), bis +15 kg darüber (`OverloadRangeKg`) sinkt das Tempo linear auf 55 % und die Stamina-Regeneration auf 40 %, bei vollem Überladen kein Sprint. Moodle "Schwer beladen" / "Überladen" / "Völlig überladen". Die Kapazität hat einen replizierten Bonus (`SetCarryCapacityBonus`), den später Kraft/Verletzungen setzen. **Pickups:** `AAshfallItemPickup` ist jetzt repliziert, hat eine Zielbox (Interact-Kanal) und `IAshfallInteractable`; `E` hebt auf (Server prüft Entfernung, Reste bleiben liegen), unter dem Fadenkreuz steht "[E] <Item> aufheben" (`UAshfallAimPromptWidget`). **Wegwerfen:** Rechtsklick-Menü "Wegwerfen" / "Eins wegwerfen" / "Alle wegwerfen" (`Server_DropItem`), das Item landet 140 cm vor der Kamera am Boden. Debug: `Ashfall.DebugSetCarryBonus <Spieler> <kg>` (negativ = weniger Kapazität), `AshfallInvDrop <Id> <Anzahl>`, Overlay zeigt `focus:` und `speed:`. Von Claude mit Host und Client geprüft. **Offen:** Rückmeldung "Beutel voll" beim Aufheben (nur Log), Wegwerfen per Ziehen aus dem Fenster, Item-Meshes ohne eigene Kollision (liegen statisch auf dem Boden, fallen nicht).

**Hinweis B1:** Der alte Alpha-Code der Interaktionskomponente (`F`, Kniebeuge, Bodenliste) hängt nicht am Framework-Character und läuft auf Clients noch mit lokalem Verschieben. Das wird in B3 auf Server-RPCs umgestellt. Die Bodenliste ist bis dahin ein lokales Anzeige-Raster (`bLocalView`).

## 6. M3c – Interaktion und Loot-Container (gebaut, von Orhan abgenommen)

`IAshfallInteractable` (aus M2) für Pickups und Container. Loot-Container mit **Server-Lock** (immer nur ein Spieler gleichzeitig), Loot-Tabellen, Tod-Tasche.

**Gebaut:**
- `AAshfallLootContainer` (Actor, repliziert, kein Tick): Kiste/Spind/Tasche. `E` sperrt den Container serverseitig für den Spieler (`LockedBy`, repliziert, damit alle "wird gerade durchsucht" sehen) und öffnet bei ihm das Inventarfenster mit **Loot-Panel rechts** (`Client_OpenLoot`). Ein Timer (0,5 s, kein Tick) gibt die Sperre frei, wenn der Spieler weiter als `ReleaseDistanceCm` (420) weg ist oder stirbt; `Tab`/`Esc` gibt sie frei (`Server_ReleaseLoot`).
- `UAshfallContainerComponent` (erbt vom Inventar): gleiches Raster, Inhalt repliziert an alle (`ContentCondition`), das Fenster zeigt ihn nur dem Sperr-Inhaber.
- Umlagern per Server-RPC am Inventar des Spielers: `Server_TakeFromContainer`, `Server_PutIntoContainer` (Zelle oder automatisch), `Server_TakeAllFromContainer`. Server prüft: Container gesperrt für diesen Spieler, Spieler lebt, Entfernung. Passt etwas nicht, bleibt es dort, wo es war.
- Fenster: Ziehen zwischen den Rastern, Doppelklick auf ein Loot-Item = nehmen, Rechtsklick "Nehmen" / "Hineinlegen", Knopf "Alles nehmen".
- `UAshfallLootTable` (`DA_LootTable_*`): gewichtete Einträge (Item, Gewicht, Menge von/bis, "nichts" möglich), `MinRolls`/`MaxRolls`. Der Server würfelt einmal beim Spielstart, das Ergebnis ist der Inhalt. **Abweichung:** Einträge nennen Items direkt, "nach `ItemTags`" folgt, wenn es mehr Items gibt.
- **Tod-Tasche:** Stirbt ein Spieler (Gesundheit 0), legt der Server eine Tasche (10×10, `bDeathBag`) mit allem ab: Beutel, Ausrüstung, Waffenslots. Was nicht passt, liegt daneben. Ist die Tasche leer und frei, verschwindet sie. (Der echte Tod-/Downed-Ablauf kommt in M4.)
- Level: `Tools/Scripts/Make-LootContainers.py` legt `DA_LootTable_Warehouse` an und stellt 3 Kisten in `L_Test_Warehouse`. Der alte M2-Testschalter ist entfernt.
- Von Claude mit Host und Client geprüft: Panel öffnet, Doppelklick nimmt, zweiter Spieler sieht "(wird gerade durchsucht)" und kann nicht öffnen, nach `Tab` des ersten öffnet er, Tod-Tasche mit Inhalt (beim Client repliziert), "Alles nehmen", Hineinziehen auf eine Zelle, Sperre fällt beim Tod des Öffnenden. Logs ohne Fehler.

**Aufräumen (erledigt):** Alpha-Klassen `UAshfallInventoryWidget`, `UAshfallInteractionComponent`, `UAshfallPromptWidget`, der Alpha-Selbsttest `-AshfallTestInventory` und der M2-Testactor `AshfallInteractableTestActor` sind gelöscht. `UAshfallLootComponent` bleibt, weil die Alpha-Gegner sie noch nutzen (geht in M4 weg, wenn Gegner eine Tod-Tasche fallen lassen). Der Alpha-Pawn `BP_PlayerCharacter_Test` (nur alte Warehouse-Karte) verliert dadurch seine Interaktionskomponente.

**Hinweis "Bag full":** Passt etwas nicht in den Beutel (Aufheben, aus Container nehmen, in Container legen), schickt der Server `Client_ShowNotice`; die Meldung steht 2,5 s unter dem Fadenkreuz ("Bag full" / "Container full"). Gebaut, kompiliert, im Log fehlerfrei; die Anzeige selbst habe ich nicht per Maus-Zielen gesehen, bitte beim Testen beachten.

**Offen:** Kisten sind Standardwürfel (echte Meshes später), Abstand-Freigabe nur per Test mit Tod geprüft (Bewegung ist bei offenem Fenster gesperrt), 3–4-Spieler-Test.

## 7. PIE-Abnahme M3.0 (für Orhan)

1. Editor öffnen, `L_Dev_ItemShowcase` laden, Play im Editor (1 Spieler). Erwartet: 17 Items liegen in Reihen auf dem Boden, jedes mit Namensschild, Dosen und Flaschen haben Deckel/Kappen oben drauf.
2. Im Content Browser `Items/Food/DA_Item_Food_CannedBeans` öffnen. Erwartet: Name, Gewicht 0,4, Stack 4, Effekt „Hunger −30“, Tag `Item.Consumable.Food`.
3. Dort Hunger auf −40 ändern, speichern. Erwartet: lässt sich ändern ohne Compile.
4. `Maps/Dev/L_Test_Warehouse` laden, Play. Erwartet: Lagerhaus ohne Gegner, Spieler spawnt, Lampe mit `F` geht an.

## 8. Definition of Done (gesamt M3)

- [x] M3.0: Datenmodell, 17 Items importiert, Schaufenster-Level
- [x] M3a: Vitals repliziert, Moodles, Item-Effekte wirken serverseitig (2-Spieler-PIE-Test durch Orhan bestanden, 2026-12-10)
- [x] M3b: Inventar repliziert, Tragelast, UI (gebaut, von Claude geprüft und von Orhan abgenommen)
- [x] M3c: Loot-Container mit Server-Lock, Pickups repliziert (gebaut, von Claude geprüft und von Orhan abgenommen)
- [x] Alpha-Code entfernt (Interaktionskomponente, altes Inventar-Widget, alter Prompt, M2-Testactor)
- [ ] 3–4-Spieler-PIE-Test (2-Spieler-Test ist durch Orhan bestanden), Testprotokoll aktualisiert
