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


## M4c-M4f Lärm, Nahkampf, Downed/Revive, Test-Gegner (für Orhan, 2026-12-12)

Setup: `L_Test_Warehouse`, 2 Spieler (Listen-Server). Konsole mit `^`. `F3` blendet das Debug-Overlay (Texte über den Spielern) ein/aus, `Ashfall.DebugNoise 1` zeichnet Lärmkreise. M4c-M4e hast du am 2026-12-12 als "klappt" gemeldet; die Tabelle ist für M4f und die noch nie gesehenen Punkte.

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Beide laufen zu den zwei Test-Gegnern (ca. 11 m vor dem Spawn: Ständer mit schwarzem Körper, weißem Kopf, rotem Arm) | zwei Dummys stehen da | |
| 2 | Spieler 1 geht nah an den Dummy "Striker" (links, näher als 2 m) | Arm hebt sich, nach ca. 0,6 s trifft er: 25 Schaden, orangefarbener Lärmkreis (mit `Ashfall.DebugNoise 1`); nächster Schlag nach 2,5 s | |
| 3 | Spieler 1 tritt im Wind-up einen Schritt zurück | Schlag geht ins Leere | |
| 4 | Spieler 2 beobachtet Schritt 2 | sieht den Schwung des Dummys, beide Fenster zeigen dieselbe Gesundheit | |
| 5 | Brecheisen (`Ashfall.DebugGiveItem 0 Crowbar 1 equip`) auf den Dummy: mehrfach linke Maustaste | Dummy verliert Gesundheit, Brecheisen zieht Ausdauer ab, Lärmkreis 500 cm | |
| 6 | Pistole/MP (Waffenkiste) auf den Dummy schießen | Trefferkreuz, Dummy verliert Gesundheit; ab 150 HP liegt er flach (rotes Trefferkreuz) | |
| 7 | 8 Sekunden warten | Dummy steht mit voller Gesundheit wieder auf (beide Fenster) | |
| 8 | "Bag" (rechts) beschießen/schlagen | nimmt Treffer, schlägt nie zurück | |
| 9 | Spieler 1 bleibt beim "Striker" stehen, bis er Downed ist | "DOWNED", Verblutungs-Zeit sichtbar, Dummy ignoriert den Gefallenen und schlägt Spieler 2, wenn dieser nah ist | |
| 10 | Spieler 2 (mit Verband, `Ashfall.DebugGiveItem 1 Bandage 2`) hält `E` auf Spieler 1 | "Hold to revive", Balken beim Helfer, nach 6 s steht Spieler 1 mit 30 HP auf, 1 Verband weniger | |
| 11 | Beim Wiederbeleben Spieler 2 wegbewegen oder treffen lassen | Revive bricht ab | |
| 12 | `Ashfall.DebugDummyDamage 200` (Host-Konsole) | beide Dummys fallen um und stehen nach 8 s wieder auf | |
| 13 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |

3-4-Spieler-Test: Schritte 2, 6, 9, 10 mit Host + 3 Clients.


## M5 Zombies: Angriff und Gruppen (für Orhan, 2026-12-13)

Setup: `L_Test_Warehouse`, 2 Spieler (Listen-Server). Die Zombies stehen zufällig in der hinteren Hallenhälfte (siehe M5d). Konsole mit `^`. `Ashfall.DebugZombieAI 1` (Host) zeigt Zustand und Ziel über jedem Zombie.

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Zombies im Ruhezustand in beiden Fenstern beobachten | sie schlurfen mit Laufanimation umher, auch beim Host | |
| 2 | Spieler 1 schießt einmal in die Luft | Zombies kommen, Arme beim Jagen nach vorn | |
| 3 | Stehen bleiben, wenn ein Zombie herankommt | er holt mit beiden Armen aus, schlägt, Spieler verliert 15 Gesundheit | |
| 4 | Beim Ausholen schnell rückwärts gehen | Schlag geht ins Leere | |
| 5 | Beim Ausholen zur Seite hinter den Zombie laufen | Schlag geht ins Leere | |
| 6 | Zombie mit dem Brecheisen treffen, während er ausholt | er taumelt zurück, kein Treffer | |
| 7 | Sofort noch einmal mit dem Brecheisen treffen | Schaden ja, aber kein zweites Taumeln (kurze Immunität) | |
| 8 | Spieler 1 lässt sich Downed schlagen | Zombies lassen ihn in Ruhe und gehen auf Spieler 2 | |
| 9 | Spieler 2 lockt die Zombies weg, läuft zurück und belebt Spieler 1 | Revive klappt, danach können Zombies Spieler 1 wieder angreifen | |
| 10 | Allein an einen Zombie anschleichen und ihn von hinten schlagen (andere in der Nähe) | er dreht sich und greift an, Nachbarn kommen dazu | |
| 11 | Vor den Zombies hinter Regale/Container verschwinden | sie gehen zur letzten Position, suchen, geben nach ca. 8 s auf | |
| 12 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |

Werte zum Ändern stehen im Asset `DA_Zombie_Shambler` (Kategorien Zombie, Group, Combat).

## M5d Zombie-Bevölkerung und Schlafen (für Orhan, 2026-12-14)

Setup: `L_Test_Warehouse`, 2 Spieler (Listen-Server). Konsole (`^`) immer im Host-Fenster.

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Nach dem Start stehen bleiben und umschauen | kein Zombie in der Nähe, vorne ist Ruhe | |
| 2 | Langsam nach hinten gehen | dort stehen oder schlurfen Zombies, einzeln oder in kleinen Gruppen; keiner taucht vor deinen Augen auf | |
| 3 | Dreimal neu starten und jedes Mal nachsehen | jedes Mal andere Anzahl (6–12) und andere Orte | |
| 4 | Alle töten, die Halle ablaufen, 2 Minuten warten | es kommen keine neuen, Looten in Ruhe | |
| 5 | Neu starten, `Ashfall.DebugZombieSleepDistance 1500 1200`, am Start stehen | entfernte ruhige Zombies frieren ein, jagende nicht | |
| 6 | Auf einen schlafenden Zombie schießen | er wacht auf und kommt | |
| 7 | `Ashfall.DebugZombieSleepDistance 7000 6000` | alle bewegen sich wieder, auch beim Client | |
| 8 | `Ashfall.DebugInvulnerable`, dann `Ashfall.DebugSpawnZombies 27`, einmal schießen, `stat unit` | Horde kommt, Spiel bleibt flüssig (Frame unter 16 ms) | |
| 9 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |

Anzahl und Abstände ändern: im Level `ZombiePopulation_Hall` anklicken, Details -> Population und Distance.

## M6a Bauen: Holzzaun (für Orhan, 2026-12-14)

**Abgenommen (Orhan, 2026-12-14): "klappt gut".** Kleinere Fehler und Nacharbeit am Baumodus folgen später.

Setup: `L_Test_Warehouse`, 2 Spieler (Listen-Server). Ein paar Meter vor dem Start liegen rechts Hammer, Bretter und Nägel am Boden.

| # | Testschritt | Erwartet | Ergebnis |
|---|---|---|---|
| 1 | Ohne Hammer `B` drücken | Vorschau rot, "You need a hammer" | |
| 2 | Hammer, alle Bretter und Nägel mit `E` aufheben, `B` drücken | durchsichtiger Zaun folgt dem Blick, unten Name und Material | |
| 3 | Linke Maustaste auf freiem Boden | Zaun steht, Bretter −3, Nägel −1; Spieler 2 sieht ihn auch | |
| 4 | Vorschau neben das Ende des Zauns halten | sie rastet bündig ein, grün | |
| 5 | `R` drücken, über Eck setzen | dreht in 15°-Schritten, Ecke passt | |
| 6 | Vorschau in eine Kiste, einen Spieler oder einen Zaun halten | rot, "Something is in the way", nichts wird gebaut | |
| 7 | Gegen den Zaun laufen und darauf schießen | Figur kommt nicht durch | |
| 8 | Bauen, bis das Material leer ist | "Not enough material" | |
| 9 | Spieler 2 hebt selbst Material auf und baut | klappt genauso, Spieler 1 sieht es | |
| 10 | `B` oder rechte Maustaste, dann mit `1` die Waffe ziehen | Baumodus aus, Waffe normal | |
| 11 | Logs durchsuchen | kein `Accessed None`, keine `LogAshfall`-Warnungen | |
