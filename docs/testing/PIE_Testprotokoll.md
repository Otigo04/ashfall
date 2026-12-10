# PIE-Testprotokoll (Vorlage)

Kopiere diesen Block pro Testlauf.

| Feld | Wert |
|---|---|
| Datum | |
| Build / Commit | |
| Net Mode | Play As Listen Server |
| Spieleranzahl | 2 |
| Map | |

| # | Testschritt | Erwartetes Ergebnis | Ergebnis (✓/✗) | Notizen |
|---|---|---|---|---|
| 1 | | | | |

Output-Log-Auffälligkeiten (`Error`, `Accessed None`, `Ensure`):

## Stats- und Debug-Befehle
`stat fps` · `stat unit` · `stat gpu` · `stat net` · `wp.Runtime.ToggleDrawRuntimeHash2D` (WP-Zellen) · `net.ListActorChannels`

## Performance-Referenz (Host, 2 Spieler)
| Map | Aufloesung | Host-FPS | stat net (Leerlauf) | Datum |
|---|---|---|---|---|
| L_Test_M1 | | | | |

---

## Lauf 2026-12-09 (M1-Abnahme, Standalone-Instanzen)

| Feld | Wert |
|---|---|
| Datum | 2026-12-09 |
| Build / Commit | `45598c8` |
| Net Mode | Listen Server (2 Standalone-Instanzen, `Tools/Scripts/Run-ListenServer.ps1`) |
| Spieleranzahl | 2 |
| Map | `L_Test_M1` |

| # | Testschritt | Ergebnis | Notizen |
|---|---|---|---|
| 1 | 2 Spieler, Listen Server | ✓ | Host + Client verbunden, beide spawnen |
| 2 | Host bewegt sich, Client sieht es | ✓ | |
| 3 | Client bewegt sich, Host sieht es | ✓ | |
| 4 | WP-Zellen bei A/B | ✓ | Client bei X=-380 m, Host bei A: > Loading Range (384 m) Abstand. Client lädt Zellen nach, kein Durchfallen (Z=154). Host: "Server Streaming Disabled", alle 66 Zellen geladen (kein 2D-Plot auf dem Host, erwartet). |
| 5 | Disconnect / Rejoin | ✓ | Client-Fenster geschlossen und neu verbunden |
| 6 | stat fps / stat net Referenz | ✓ | Host ca. 127 FPS (7,9 ms), In 4,2 KB/s, Out 2,9 KB/s, 165 Actors. Client In 2,9 KB/s, Out 4,2 KB/s, Ping 12-13 ms, 59 Actors. |
| 7 | Output-Log ohne Projektfehler | ✓ | Kein Fehler aus Projekt-Code, kein `Accessed None`/`Ensure`. Bekannt, ohne Bezug zum Projekt: LogPython-Fehler experimenteller Engine-Toolsets (`ToolsetDefinition`, `AgentSkill`), `GameFeatureData`-Regel. Fund: Warnung `HLODBuilderInstancingSettings` fehlt, Plugin `WorldPartitionHLODUtilities` war nicht aktiv, jetzt in `Ashfall.uproject` aktiviert. |
| 8 | Standalone, 2 Instanzen | ✓ | Erst nach Fix `bUseSteamNetworking=false` (sonst `NetDriverListenFailure`) |
| 9 | Frischer Clone baut | ✓ | Clone von GitHub (`b9d30bb`), `AshfallEditor Win64 Development` gebaut in 342 s, 0 Fehler; LFS-Content (802 Dateien) ausgecheckt; `L_Test_M1` laedt, 656 Assets unter `/Game/Ashfall`. |

Hinweis: WP-Server-Streaming ist auf `L_Test_M1` aus (Host lädt die ganze Karte). Für die große Open-World-Karte `wp.Runtime.EnableServerStreaming=1` einplanen.

---

## Lauf 2026-12-10 (M2, Zwischenstand, Standalone-Instanzen)

| Feld | Wert |
|---|---|
| Datum | 2026-12-10 |
| Build / Commit | `1e0d55a` |
| Net Mode | Listen Server (2 Standalone-Instanzen, `Tools/Scripts/Run-ListenServer.ps1`) |
| Spieleranzahl | 2 |
| Map | `L_Test_Framework` |

| # | Testschritt | Ergebnis | Notizen |
|---|---|---|---|
| 1 | 2 Spieler, verschiedene Starts, Overlay | ✓ | Rollen/Net-Mode im Overlay (Authority/ListenServer, AutonomousProxy/SimulatedProxy) |
| 2 | Namen | ✓ | `Survivor1`, `Survivor2` |
| 3 | Laufen, Springen, Sprinten, Kopf-/Körperdrehung | ✓ | Orhan: "alles klappt" |
| 4 | Taschenlampe `F` in beiden Fenstern | ✓ | |
| 5 | Late Join | ✓ | |
| 6 | Interaktion `E` am Testschalter | ✓ | |
| 7 | `Ashfall.DebugSetLifeState` | ✓ | |
| 8 | `Ashfall.DebugPrintGameMode` | ✓ | |
| 9 | WP-Streaming A/B | ✓ | Client sprintet ab X=-7 m bis X=-488 m (Y=-277 m, Z=33 m auf Hügel), > 384 m Loading Range; 2D-Plot zeigt Zellen nachgeladen, Status `Idle`/`Good`, kein Durchfallen. Nur Richtung B gelaufen (A symmetrisch). |
| 10 | `stat net` Leerlauf | ✓ | 2 Spieler, nichts bewegt, Lampe aus. Host: In ca. 4,3 KB/s, Out ca. 3,0 KB/s, 196 Actors. Client: In ca. 2,8 KB/s, Out ca. 4,2 KB/s, Ping 12-13 ms, 89 Actors. Entspricht der M1-Referenz; Grundlast = CharacterMovement-Moves, kein Zusatz-Traffic durch M2. |
| 11 | 3-4 Spieler | ✓ | 4 Spieler (Host + 3 Clients), `players=4`, 4 verschiedene Namen, getrennte Startpunkte. Lampe von Survivor4 in Client 3 sichtbar "light on", Host-Lampe in allen Clients synchron. |
| 12 | Output-Log ohne Projektfehler | ✓ | 4 Instanz-Logs: 0x `Accessed None`, `Ensure`, `LogScript`, `LogBlueprint`, `LogAshfall` Warning/Error, kein Crash. Nur Engine-Rauschen und bekannte HLOD-Warnung (`/Script/WorldPartitionHLODUtilities` nicht geladen im `-game`-Modus). |
| 13 | Code-Suche | ✓ | 0 Treffer `GetPlayer*(0)`, 0 `NetMulticast` |
| 14 | Frischer Clone | ✓ | Clone von `b798284` (lokal, LFS von GitHub): `git lfs pull` ok, 0 Pointer-Reste; Build 99 s, 0 Fehler; `git status` sauber; `L_Test_Framework` startet, 2 Spieler, Lampe synchron. |

Funde beim Test: (1) `IMC_Default` war leer, weil per Python in das veraltete Feld `mappings` geschrieben wurde, Laufzeit liest `DefaultKeyMappings`. (2) `AshfallPlayerController` hatte `bCanEverTick=false`, dadurch keine Eingabe. Beides behoben (`d22496f`, `1e0d55a`). Hinweis: `Run-ListenServer.ps1` startet bereits Host **und** Client; `Run-Client.ps1` nur für einen zusätzlichen.

Abschluss 2026-12-10: Tests 9-12 und 14 hat Claude im Auftrag von Orhan per simulierter Tastatureingabe und Screenshots ausgeführt (Commit `b798284`, 2-4 Standalone-Instanzen). Zwischen den Läufen entfernt: `L_Test_M1`, `BP_GM_M1Test`, `AshfallDevCharacter` (`0c03cdd`).

## M3a Vitals, 2026-12-10

| Feld | Wert |
|---|---|
| Build / Commit | `fc441d9` |
| Net Mode | Play As Listen Server, 2 Spieler (Editor-PIE) |
| Map | `L_Test_Warehouse` |

| # | Testschritt | Ergebnis | Notizen |
|---|---|---|---|
| 1 | Start, kein Moodle | ✓ | |
| 2 | `DebugSetVital 0 Hunger 70` | ✓ | Moodle nur beim Host |
| 3 | `DebugSetVital 1 Thirst 90` | ✓ | Moodle nur beim Client |
| 4 | `DebugUseItem 0 CannedBeans` | ✓ | Hunger-Moodle schwächer |
| 5 | `DebugUseItem 1 WaterBottle` | ✓ | Durst-Moodle schwächer |
| 6 | Client sprintet bis Erschöpfung | ✓ | Moodle nur beim Client, Charakter langsamer |
| 7 | Erholung | ✓ | Moodle verschwindet, Sprint wieder möglich |
| 8 | Durst 100, Gesundheit sinkt | ✓ | |
| 9 | Log ohne `Accessed None` | ✓ | Claude-Lauf: Host- und Client-Log ohne Fehler |

Hinweis: Orhan startete zuerst als Standalone (`NetMode=0`, getrennte Spiele). Mit Net Mode "Als Listen-Server spielen" funktionierte alles.

## M3b/M3c Inventar, Container, Tod-Tasche (für Orhan, 2026-12-10)

Setup: `L_Test_Warehouse`, Net Mode "Als Listen-Server spielen", 2 Spieler. Drei Kisten stehen ca. 4–6 m vor den Spawnpunkten (die Spieler schauen nach -X).

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Spieler 1 geht an eine Kiste, zielt drauf | "[E] Search Crate" unter dem Fadenkreuz | |
| 2 | `E` | Fenster mit Loot-Panel "CRATE" rechts, Items drin | |
| 3 | Doppelklick auf ein Item im Panel | Item wandert ins eigene Inventar, Gewicht steigt | |
| 4 | Spieler 2 zielt auf dieselbe Kiste | "Crate (in use)", `E` öffnet nichts | |
| 5 | Spieler 1 drückt `Tab` | Fenster zu; bei Spieler 2 steht wieder "Search Crate" | |
| 6 | Spieler 2 `E`, "Take all" | Alles landet im Inventar (was nicht passt, bleibt) | |
| 7 | Item aus dem Inventar in einen leeren Platz im Loot-Panel ziehen | Item liegt dort | |
| 8 | Konsole `Ashfall.DebugSetVital 0 Health 0` (Spieler 1 hat Items) | Beutel von Spieler 1 leer, am Boden liegt eine "Dropped bag" (bei beiden sichtbar) | |
| 9 | Spieler 2 öffnet die Tasche | 10×10-Panel mit allem Loot von Spieler 1 | |
| 10 | Alles nehmen, Fenster zu | Tasche verschwindet | |
| 11 | Spieler 2 öffnet eine Kiste und stirbt (`DebugSetVital 1 Health 0`) | Panel schließt sich, Kiste ist wieder frei | |
| 12 | Beutel per `Ashfall.DebugGiveItem 0 SMG 1` (mehrfach) füllen, dann etwas vom Boden aufheben oder per "Take all" aus einer Kiste nehmen | Rote Meldung "Bag full" ca. 2,5 s unter dem Fadenkreuz, das Item bleibt liegen bzw. in der Kiste | |
| 13 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |

Hinweis: Der Spieler stirbt in M3 noch nicht richtig (Gesundheit 0 = "Badly injured", Tod-Ablauf kommt in M4). Ein Spieler mit Gesundheit 0 kann keine Container öffnen.

## M4a Gesundheit, Friendly Fire, Tod (für Orhan, 2026-12-10)

Setup: `L_Test_Warehouse`, 2 Spieler (Listen-Server). Konsole mit `^`, Befehle laufen nur auf dem Host.

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Host: `Ashfall.DebugDamage 0 30` | Spieler 1 hat "hp 70" (Overlay, in beiden Fenstern gleich), unten links "Lightly injured" | |
| 2 | Host: `Ashfall.DebugDamage 1 20 0` (Spieler 1 trifft Spieler 2) | Spieler 2 hat "hp 90" (halber Schaden, Friendly Fire 0,5), in beiden Fenstern gleich | |
| 3 | Host: `Ashfall.DebugDamage 1 200` | Spieler 2: "Dead | hp 0" in beiden Fenstern, bleibt stehen; hatte er Items, liegt eine "Dropped bag" da | |
| 4 | Spieler 2 hatte das Inventar offen (`Tab`), dann Schritt 3 | Inventar schließt sich von selbst | |
| 5 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |

## M4b-1 Schusswaffen (für Orhan, 2026-12-11)

Setup: `L_Test_Warehouse`, 2 Spieler (Listen-Server). Konsole mit `^`. Hinweis: Der erste Mausklick ins Spielfenster löst schon einen Schuss aus, wenn eine Waffe gezogen ist.

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Host: `Ashfall.DebugGiveItem 0 Pistol 1` und `Ashfall.DebugGiveItem 0 Ammo9mm 30` | Pistole und Munition im Beutel (`Tab`) | |
| 2 | `Tab`, Rechtsklick auf die Pistole, "Equip: Pistol", `Tab` zu | Pistole im Slot "Pistol" | |
| 3 | `1` drücken | Pistole in der rechten Hand, unten rechts "0 / 30" und "Empty"; Spieler 2 sieht die Pistole bei Spieler 1 | |
| 4 | `R` | "Reloading", nach ca. 2 s "17 / 13" | |
| 5 | Linke Maustaste (3x) | Schuss mit Mündungsfeuer und Ton, Zahl sinkt; Spieler 2 sieht/hört die Schüsse | |
| 6 | Spieler 1 schießt auf Spieler 2 | Spieler 2 verliert pro Treffer 17 Gesundheit (Friendly Fire), in beiden Fenstern gleich, Trefferkreuz bei Spieler 1 | |
| 7 | Dasselbe mit vertauschten Rollen (`Ashfall.DebugGiveItem 1 ...`) | funktioniert gleich | |
| 8 | Magazin leer schießen, weiter klicken | Klick-Ton, "Empty", automatisches Nachladen wenn Reserve da ist | |
| 9 | `H`; danach Pistole im Inventar ablegen während sie gezogen ist | Pistole verschwindet aus der Hand, Hände leer | |
| 10 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |

