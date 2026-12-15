# Ashfall - Roadmap (Markdown-Fassung der Roadmap vom 2026-12-09)

Kritischer Pfad: M1 -> M2 -> M3 -> M4 -> M5. Jeder Meilenstein ist erst fertig, wenn er im 2-Spieler-Listen-Server-PIE besteht (ab M3 zusaetzlich 3-4 Spieler).

| # | Meilenstein | haengt ab von | Groesse | Ergebnis | Status |
|---|---|---|---|---|---|
| M1 | Projekt-Setup | - | S | Leeres C++-Projekt, Listen Server (ohne Session), World Partition, Streaming-Source pro Spieler | in Arbeit |
| M2 | Framework und Testlevel | M1 | S | 5 Framework-Klassen, 2 Spieler im Testlevel | erledigt |
| M3 | Vitals, Inventar, Interaktion | M2 | L | Survival-Schleife, Loot-Container mit Server-Lock | in Arbeit (M3.0 Items, M3a Vitals, M3b Inventar/Ausruestung/Tragelast und M3c Container + Tod-Tasche gebaut und von Orhan im 2-Spieler-PIE abgenommen, Alpha-Code entfernt; offen: 3-4-Spieler-Test) |
| M4 | Kampf und Laerm-Events | M3 | M-L | Nah-/Fernkampf, Downed/Revive, Noise | fast fertig (`docs/milestones/M4_Kampf_und_Laerm.md`): M4a-M4f abgenommen, M4g Doku gebaut; offen: 3-4-Spieler-Test, Posen/Animation geparkt |
| M5 | Zombie-KI | M4 | L | Zombies hoeren, sehen, jagen (Server) | abgenommen (`docs/milestones/M5_Zombie-KI.md`): Koerper, Sinne, Angriff, Gruppen, Animation, zufaellige Bevoelkerung ohne Nachschub, Sleep/Wake; offen: 3-4-Spieler-Test; spaeter: mehr Tiefe bei KI und Animation |
| M6 | Basisbau | M3 | L | Snapping, Server-Validierung, Strukturintegritaet | abgenommen (`docs/milestones/M6_Basisbau.md`): M6a (Baumodus, Holzzaun) abgenommen, Nacharbeit zurueckgestellt; M6b (Verrammeln, 3 Lagen, Testhaus) abgenommen; M6c (Zombies schlagen Bretter und Zäune kaputt, Splitter und Ton; volle Verrammelung hält) abgenommen; M6d freies Bauen (Boden, Wand, Türrahmen, Fensterwand, Dach, Einsturz, Abreißen) gebaut, M6d-1/-2 abgenommen; M6e Lagerkiste, Werkbank, Türflügel gebaut; M6d-3/-4 und M6e erstmals von Orhan getestet (2026-12-15), M6f Nacharbeit (Anvisieren, Überstand beim Einsturz, Bau-Menü) von Orhan abgenommen 2026-12-15; M6g Werkbank-Crafting (2 Rezepte, Menü an der Werkbank) gebaut 2026-12-15, wartet auf Handabnahme; Politur (Türflügel, Optik, Ton) später |
| M7 | Save/Load | M3 | M | Host-Speicherstand, Profile per UniqueNetId | in Arbeit (`docs/milestones/M7_Speichern_und_Laden.md`): Plan bestätigt, M7a (Gerüst, Spielerprofile, F5) M7b (Bauteile, Container, Items) M7c (Zombies, Zeit, Quest) und M7d (Meldungen, Gruppen-Tod, Mehrspieler-Test) gebaut, wartet auf Handabnahme |
| M8 | Handel, Fraktionen, Quests | M3, M5 | L | Haendler, geteilte Quests, Menschen-NPCs | offen |
| A | Art-Pipeline und Overcast-Licht | M1 | M | Palettenatlas, Master-Materialien, Licht-Prototyp | offen |

## Abweichung (Entscheidung 2026-12-09)
M1 startet als Listen Server **ohne Session**. Steam-Sessions (Create/Find/Join) folgen in einem eigenen Arbeitsschritt; Steam-Plugins sind aktiviert, aktives Subsystem ist NULL.

Details pro Meilenstein: `docs/milestones/`. Die urspruengliche PDF-Roadmap liegt bei Orhan.
