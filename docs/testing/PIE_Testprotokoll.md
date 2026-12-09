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
