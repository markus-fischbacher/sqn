# SQN – Plan für Phase 1 „Kern-Synth“

19.12.2026 · Status: Entwurf zum Review

Dieser Plan konkretisiert Phase 1 aus `docs/PLAN.md`. Er erfindet keine neuen Produktentscheidungen. Wo der Plan etwas offen lässt, steht es unter „Entscheidungen, die du unterwegs triffst“. Gilt wie immer nur für Apple Silicon, Windows bleibt zurückgestellt (Entscheidung 19.12.2026).

## Ziel und Gate

**Meilenstein M1 „Klingt“:** Kick, Bass und Arp aus Presets, im Standalone und in Live spielbar, am Ende der Phase auch in Logic. Dazu eine Hörprobe für dich.

**Gate-Kriterien aus `PLAN.md` (Abnahmekriterien je Phase):**

- Alle Presets rendern ohne NaN, Knackser und Clipping.
- Aliasing und Pegel liegen im Grenzwert.
- Patch speichern und laden ist verlustfrei.
- pluginval und VST3-Validator bestanden (dazu `auval` für das AU).
- Ein langer Dauerlauf ist kein Gate-Kriterium, er wird nur bei Bedarf lokal getestet.

**Doku-Aufgaben der Phase** (ein Gate gilt nur, wenn die Texte da sind): Fehlerkatalog für Parser und Prüfer, erste Referenz aus den Metadaten, README und Systemanforderungen.

**Reihenfolge der Tests:** Während der Phase nur in Live, Logic kommt am Ende dazu. Erst danach gilt das Gate als bestanden.

## Arbeitspakete

Kurzform der Spalte „aus dem Prototyp“: Der Prototyp lag unter `prototypes/interpreter/` und liegt jetzt unter `core/` (JUCE-freie Bibliothek, Benchmark, Tests mit 20 405 Prüfungen) und `prototypes/host-test/`.

### Paket 1 – Produkt-Gerüst

- **Inhalt:** CMake-Projekt `sqn` mit Plugin (VST3 und AU) und Standalone-App. Feste Kennungen: AU-Hersteller `Klrw`, AU-Plugin `Sqn1`, eine einmal erzeugte VST3-Klassen-ID, Bundle-ID `com.klirrwerk.sqn`. Compiler-Regeln: `-ffp-contract=off`, kein Fast-Math, kein `-march=native`. CI-Jobs aus dem Prototyp übernehmen (macOS arm64, Linux nur Build). Ad-hoc-Signatur **ganz am Ende** des Builds (JUCE 9.0.7 schreibt danach noch ins Bundle, sonst lehnt Live das VST3 als „kein Plugin“ ab, PR #17). Mindestens ein Programm melden, weil manche Hosts bei null Programmen Probleme machen.
- **Ergebnis (prüfbar):** Leeres Plugin lädt in Live (VST3 und AU), `auval` und pluginval laufen in der CI durch. Kennungen stehen in einer Datei und sind eingefroren.
- **Abhängigkeiten:** keine, startet zuerst.
- **Quelle:** PLAN „Plugin-Host: Befunde“ (Kennungen, Logic und Signierung, Latenz), „Formate, Build, Lizenzen“; CLAUDE.md (Build-Regeln, Plugin-IDs).
- **Prototyp / neu:** Übernommen: CMake-Grundlagen, CI-Workflows, Signier-Schritt und Installer-Skripte der Release-Probe. Neu: Produktname, Kennungen, Standalone-Ziel mit Gerätewahl.
- **Warum früh:** Ändert sich später eine Kennung, finden Hosts alte Projekte nicht mehr und die Automation läuft ins Leere.

### Paket 2 – Sprachkern übernehmen und ergänzen

- **Inhalt:** Parser, Prüfer, Bytecode, die Executors und die eigene Mathe-Bibliothek aus dem Prototyp in den Produktcode übernehmen, mit allen Tests. Neu nach Spezifikation v1.0: die fehlende Funktionsbibliothek (`mtof`, `tri`, `saw`, `sqr`, `round`, `sign`, `frac`, `exp2`, `log2` und weitere), `x` im Shaper, `beat_frac`, `bar`, Operatoren mit Zustand (`integ` mit Grenze ±10 000 und Zustand in doppelter Genauigkeit, `delay`, `smooth`, `hold`; höchstens 16 pro Slot), 4096-Zeichen-Grenze, Fehler-IDs im Format `SQN-P012`, Zuordnung der Konstanten zu Reglern. Fuzzing von Parser und Prüfer.
- **Ergebnis:** Alle Spezifikations-Funktionen laufen mit Tests, Fuzzing findet keinen Absturz, die Render-Hashes der Referenz-Patches sind unverändert oder bewusst neu freigegeben.
- **Abhängigkeiten:** Paket 1 (Gerüst). Danach Grundlage für fast alles.
- **Quelle:** SPEC „Grenzen“, „Rechenkosten und Stimmenzahl“, `integ`-Regel, Funktionsbibliothek; PLAN „Formelsprache“, „Mathematik: Review des Mathematikers“, „Qualität: Fuzzing“; HANDOFF Punkt 7.
- **Prototyp / neu:** Übernommen: Parser, Prüfer, Bytecode, Executors, Mathe (`pow`-Regeln, Division, `log`-Untergrenze). Neu: alles aus der Liste oben.
- **Warum:** Der MCP-Server macht den Parser später zur Angriffsfläche, deshalb Fuzzing von Anfang an.

### Paket 3 – Kostenregel

- **Inhalt:** Der Prüfer schätzt die Kosten eines Patches aus den Befehlen (Gewicht je Funktion, `pow` etwa das 47-Fache eines billigen Schritts; Rechenrate; Oversampling-Faktor). Ist der Patch zu teuer, sinkt die höchste Stimmenzahl automatisch, der Slot wird gelb mit Meldung. Abgelehnt wird nur, wenn schon eine Stimme das Budget sprengt. Die Gewichte werden an der echten Engine gemessen und eingestellt (das Phase-0-Modell unterschätzt um 25 bis 30 %).
- **Ergebnis:** Test mit dem schlimmsten Fall aus `sqn_bench --worst-case`: Patch wird gelb, Stimmen sinken, Last bleibt unter dem Budget (32 Stimmen, 48 kHz, 128 Samples, unter 25 % eines M3-Pro-Kerns). Meldungen haben Fehler-IDs.
- **Abhängigkeiten:** Paket 2 (Prüfer) und Paket 4 (echte Engine zum Eichen).
- **Quelle:** SPEC „Rechenkosten und Stimmenzahl“; PLAN „Technisches Review: Entscheidungen“ Punkt 2; HANDOFF „Next steps“ 0.
- **Prototyp / neu:** Übernommen: Benchmark `sqn_bench`. Neu: Schätzer, Gewichte, automatische Absenkung, gelbe Meldung.
- **Warum:** Feste Grenzen pro Slot können das Rechenbudget nicht garantieren. Mit der Regel gibt es bei teuren Patches weniger Stimmen statt Aussetzer.

### Paket 4 – Engine

- **Inhalt:** 8 Rollen-Slots (Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index), Verkettung nur vorwärts. Stimmen 1–32 (Standard 16), älteste Stimme blendet in 2 ms aus, Modi Poly, Mono, Legato (mit Glide). Pitch-Bend ±24 (Standard ±2), in der Prototyp-Engine noch nicht vorhanden. Unison (zählt zum Limit, Pan mit konstanter Leistung, Mono-Bass unter 120 Hz). Filter als Zustandsvariablen-Filter (Tiefpass, Hochpass, Bandpass). Oversampling pro Slot plus ADAA, Standard 4-fach mit ADAA bei verzerrendem Shaper, 2-fach bei leichter Verzerrung, 8-fach als Qualitätsoption. Plugin-Latenz fest 0. Sample-genauer Notenstart im Block. DC-Filter hinter dem Shaper, weicher Limiter ohne Vorausschau (Ceiling −1 dBFS), NaN und Unendlich erreichen nie den Ausgang. Patch-Tausch ohne Lock. Interner Beat-Zähler bei stehendem Transport (Tempo des letzten Stands, sonst 120 BPM).
- **Ergebnis:** Block-Unabhängigkeits-Test (Blockgrößen 1 bis 2048 und zufällig) bleibt grün, auch mit den neuen Teilen. Eigenschaftstest „Ausgang immer endlich“. Lasttest 32 Stimmen im Budget. Der Patch-Tausch klickt nicht.
- **Abhängigkeiten:** Paket 2. Läuft parallel zu 5 bis 7.
- **Quelle:** PLAN „Engine und Rollen-Slots“, „Klang und Signalverarbeitung“, „Produzenten-Review“, „Technisches Review“ Punkt 6, Host-Befund „Latenz“ und „Transport steht“; HANDOFF (Punkte 5, 10, 11).
- **Prototyp / neu:** Übernommen: Slot-Rollen, Verkettung, Stimmen, Control-Rate mit linearen Rampen, Oversampler (IIR-Halbbänder, Latenz 0), ADAA für `tanh` und `clamp`, Block-Unabhängigkeit. Neu: Pitch-Bend, Mono und Legato, Unison, Filter, Limiter und DC-Filter, automatischer Standard-Faktor, 2-ms-Ausblenden bei Stimmenklau, Beat-Zähler.
- **Offene Punkte aus dem Prototyp, die hier geschlossen werden:** (a) Der Patch-Tausch passiert am Anfang von `process()`, sein genauer Zeitpunkt hängt also an den Blockgrenzen. **Entschieden (20.12.2026): bewusst ausgenommen** von der Gleichheitsregel, beschrieben in `core/README.md` und SPEC 1.0.4 (ein Tausch kommt aus der Oberfläche, nicht aus der Zeitleiste; beim Projekt-Laden steht der Patch vor dem ersten Block, Bounces bleiben gleich). (b) Die Oversampling-Filter verzögern den Shaper-Pfad um 3 bis 5 Samples und sind nicht streng minimalphasig, die Verzögerung wird nicht gemeldet. **Entschieden: Latenz bleibt 0**, gemessene Verzögerung unter 0,1 ms (2×: 2,7, 4×: 3,8, 8×: 4,2 Samples Gruppenlaufzeit; 0,056 bis 0,094 ms bei 48 und 44,1 kHz), alle Noten laufen über denselben Pfad, die Filter bleiben unverändert (Tabelle in `core/README.md`). (c) Aliasing über 20 kHz, Filterkoeffizienten für 48 kHz (bei 44,1 kHz endet das Durchlassband bei 18,4 kHz), festgehaltene Kopien von `t` und `gate` in Oversampling-Slots. **Entschieden (20.12.2026, Schritt b): Koeffizienten bleiben**, Durchlassband je Samplerate in `core/README.md` und SPEC 1.0.5 (18,4 kHz bei 44,1 kHz, 20 kHz bei 48 kHz); `t` und `t_off` sind in Oversampling-Slots jetzt genau (billig, ohne Hash-Änderung), `gate`, `freq`, `beat` und Control-Rate-Slots bleiben festgehaltene Kopien (sie können sich nur auf der Basisrate ändern).
- **Warum Block-Unabhängigkeit:** Hosts rufen mit beliebigen Blockgrößen auf. Hängt der Klang davon ab, klingt ein Bounce anders als das Abspielen.

### Paket 5 – Befehlsschicht

- **Inhalt:** Jede Änderung am Patch läuft als Befehl mit Gegenbefehl (Undo, Redo) über den Message-Thread. Der Audio-Thread liest nur unveränderliche Schnappschüsse. Befehle prüfen vor dem Anwenden. Verlaufstiefe begrenzt.
- **Ergebnis:** Eigenschaftstest „jede Befehlsfolge, dann Undo, ergibt den Ausgangszustand“. Schmale, dokumentierte Schnittstelle, auf die Oberfläche, Würfel und MCP-Server aufbauen.
- **Abhängigkeiten:** Paket 2. Früh stabilisieren, weil spätere Phasen alle daran hängen (kritischer Pfad).
- **Quelle:** PLAN „Vision“, „Threading, Zustand und Speicherung“, „Projektplanung: Abhängigkeiten“.
- **Prototyp / neu:** Übernommen: `PatchExchange` (atomarer Tausch). Neu: Befehle, Undo, Redo, Prüfung.
- **Warum:** Prüfung, Undo und Redo gibt es so nur einmal, statt je einmal für Oberfläche, Würfel und KI.

### Paket 6 – Parameter-Pool

- **Inhalt:** 64 Regler `k1`–`k64` und 8 Macros `m1`–`m8` mit festen IDs, die nie umsortiert oder wiederverwendet werden. Konstanten bekommen eine feste Kennung im Patch, Belegung bleibt bei Formeländerung stabil, Warnung vor dem Löschen einer automatisierten Konstante. Reihenfolge in der DAW: Macros, XY-Pad, feste Regler, dann der Pool. Namen höchstens etwa 14 Zeichen. Alle Änderungen von innen laufen als Geste mit Beginn und Ende.
- **Ergebnis:** Umbenennen und Neuladen behalten die Automation (Test mit dem Host-Test-Muster). Reihenfolge und Namen in Live geprüft.
- **Abhängigkeiten:** Paket 2 (Konstanten), Paket 5 (Befehle).
- **Quelle:** PLAN „Automatisierung und Parameter-Pool“, Host-Befunde „Parameterliste“ und „Änderungen als Gesten“, `prototypes/host-test/TESTPROTOKOLL.md`.
- **Prototyp / neu:** Übernommen: Parameterliste und Umbenennen aus dem Host-Test (beides in Live und Logic bestanden). Neu: Zuordnung an die Patch-Konstanten, Gesten.
- **Befunde aus dem Host-Test, die gelten:** Live zeigt die Parameter nicht von selbst, jeder erscheint erst, wenn er bei eingeschaltetem „Konfigurieren“ bewegt wurde. Macros und wichtigste Regler müssen deshalb in SQNs eigenem Fenster bedienbar sein, die Anleitung erklärt „Konfigurieren“. Der VST3-Benutzerordner muss in Lives Einstellungen eingeschaltet sein (sonst findet Live das Plugin nicht). Live und Logic melden „Aufnahme läuft“ nie, SQN darf sich nicht darauf verlassen.

### Paket 7 – Speichern und Laden

- **Inhalt:** Patch-Format mit Format-Version und Sprachversion, enthält Slots, Parameterzuordnung, Pool und Macros. Beim Laden werden die Formeln **synchron** kompiliert, bevor der erste Block läuft (sonst rendert ein Bounce direkt nach dem Laden Stille). Dasselbe Format für VST3, AU und Standalone. Archiv alter Patch-Dateien im Repository, das nie gelöscht wird.
- **Ergebnis:** Rundlauf-Test (speichern, laden, Render vergleichen, bitgleich) für alle Presets. Erste Archivdatei der Version 1 liegt im Repository. Live: Projekt speichern, schließen, öffnen, Klang gleich.
- **Abhängigkeiten:** Paket 5, 6.
- **Quelle:** PLAN „Threading, Zustand und Speicherung“, „Teststrategie“ (Integrationstests), Host-Befund „Zustand laden“.
- **Prototyp / neu:** alles neu. Die Patches des Prototyps sind im Code, nicht als Datei. **Offen:** das Dateiformat selbst (siehe Entscheidungen).

### Paket 8 – Einfache Oberfläche

- **Inhalt:** Formelfelder je Slot, Regler für Macros und die wichtigsten festen Parameter, Fehleranzeige am Slot mit Alltagstext und gelbe Meldung der Kostenregel. Preset-Auswahl, Master-Regler, Pegelanzeige mit Clip-Lampe. Noch kein Canvas (Phase 2). Fenster 960×600, Minimum 800×500. Formeleingabe ohne Tastenabfang durch den Host. Standard-Zeichner (CoreGraphics) wie in der Render-Probe.
- **Ergebnis:** Lange Formel mit `^ ( ) .` auf der deutschen Tastatur kommt in Live an (Test aus dem Host-Test wiederholt, in Logic am Ende). Ein Tippfehler lässt den letzten Klang stehen und zeigt die Meldung.
- **Abhängigkeiten:** Paket 5, 6, 7.
- **Quelle:** PLAN „Oberfläche: Patch-Canvas, Formeleditor, HiDPI“, Produzenten-Review („Fehlertoleranz“, „Sofort Ton“), Host-Befund „Tastatur und Formeleingabe“, „Fenster und Zeichnen“, `docs/look-*.html`.
- **Prototyp / neu:** Übernommen: Render-Probe-Erkenntnisse und die Mockups. Neu: die gesamte Oberfläche (die Prototyp-App ist nur eine Testhülle).

### Paket 9 – Presets

- **Inhalt:** Init-Preset (klingt sofort), Kick, Bass und Arp aus den Referenz-Patches. Pegel nach Messprotokoll (Testnote C3, Velocity 100, zwei Sekunden, Spitze und Lautheit nach ITU-R BS.1770) auf einen gemeinsamen Wert normalisieren. Bass und Pad-Filterwerte nach Hören einstellen. Preset-Checkliste je Preset (mono-kompatibel unter 150 Hz, Retrigger ohne Knackser, Tonumfang C-1 bis C8, 44,1 und 96 kHz gleich).
- **Ergebnis:** Drei bis vier abgenommene Presets, Referenz-Wiedergaben im Repository. Die 100er-Bank folgt erst in Phase 3.
- **Abhängigkeiten:** Paket 4, 7. Pegelziele aus den Entscheidungen.
- **Quelle:** PLAN „Produzenten-Review“, „Klang und Signalverarbeitung“ (Pegelziele, Preset-Checkliste); HANDOFF Punkt 9.
- **Prototyp / neu:** Übernommen: Formeln von Kick, Bass und Pad. Neu: Arp (Note-Index), Normalisierung, Dateiform.

### Paket 10 – Messtests

- **Inhalt:** Render-Werkzeug auf der Kommandozeile (gleiche Engine-Quellen, ohne Oberfläche). Tests: Aliasing per Sinus-Sweep, Pegel, Gleichanteil, NaN und Unendlich, Knackser (Retrigger, Note-Off), Sampleraten-Unabhängigkeit, Echtzeit gleich Offline, Blockgrößen 1 bis 4096. Klangtests mit Referenzdateien und ein Befehl zur bewussten Neu-Freigabe. pluginval, VST3-Validator und `auval` in der CI. Echtzeit-Prüfung (RealtimeSanitizer, wo verfügbar).
- **Ergebnis:** Alles in der CI grün, Messwerte mit Grenzwert im Protokoll. Das ist der Beleg für „Klang sauber“ im Gate.
- **Abhängigkeiten:** Paket 4, 9. Das Render-Werkzeug entsteht schon mit Paket 4.
- **Quelle:** PLAN „Teststrategie und Abnahme“ (Testebenen, Messtests, Determinismus), „Qualität, Sicherheit, Performance“.
- **Prototyp / neu:** Übernommen: 20 405 Prüfungen, Render-Hashes, Block-Test, Aliasing-Messung des Benchmarks. Neu: Render-Werkzeug, Sweep-Messtest, Validatoren.

### Paket 11 – Texte

- **Inhalt:** Fehlerkatalog für Parser und Prüfer (Kennung, Text Deutsch und Englisch, Hilfeseite als Markdown, Aufbau „was, wo, was tun“). Erste Referenz aus den Metadaten der Funktionsbibliothek (Name, Rollen, Einheit, Bereich, Beispiel, ein Satz, zweisprachig), ein CI-Test meldet fehlende Einträge. README und Systemanforderungen (nur Apple Silicon, Mindestversion aus Phase 0 prüfen). Begriffstabelle gilt (Rechenrate, nie „Takt“). CONTRIBUTING und SECURITY.md, Lizenzhinweis im README aktuell halten (`LICENSE` existiert, AGPL-3.0-only).
- **Ergebnis:** Test: jede Fehler-ID hat beide Sprachen und eine Hilfeseite.
- **Abhängigkeiten:** Paket 2 (Fehler-IDs und Funktionsliste). Läuft parallel ab dann.
- **Quelle:** PLAN „Dokumentation und Texte“ (Befunde, Doku-Aufgaben je Phase), SPEC (Fehler-IDs), HANDOFF Punkt 2 und „Next steps“ 3.
- **Prototyp / neu:** Neu. Übernommen: Spezifikation und Begriffstabelle aus Phase 0.

### Paket 12 – Abschluss

- **Inhalt:** Hörprobe für dich (Kick, Bass, Arp, Pegel, Aliasing nach Gehör). Test in Live (VST3 und AU), danach Logic (AU): Laden, Speichern, Spielen, Parameter, Validatoren. Phase-1-Stand in `PLAN.md` nachtragen, Gate-Protokoll.
- **Ergebnis:** Alle Gate-Kriterien erfüllt, Messwerte und Testprotokoll im Repository, M1 erreicht.
- **Abhängigkeiten:** Alle anderen Pakete.
- **Quelle:** PLAN „Teststrategie und Abnahme“ (Host-Matrix, Reihenfolge der Tests), „Meilensteine“.

## Reihenfolge und Parallelität

1. Zuerst Paket 1, dann Paket 2.
2. Danach parallel: Paket 4 (Engine), 5 (Befehle), 6 (Pool), 7 (Speichern). Paket 5 früh stabil, weil alle späteren Phasen daran hängen. Paket 3 folgt, sobald die Engine zum Eichen steht.
3. Paket 11 (Texte) läuft ab Paket 2 nebenher.
4. Danach Paket 8 (Oberfläche) und 9 (Presets), dann 10 (Messtests, Render-Werkzeug schon früher).
5. Zum Schluss Paket 12.

Weiter gilt: Jedes Paket ist ein oder mehrere PRs, Sonnet-Threads bauen, der Hauptthread prüft, du gibst jeden Merge frei. Lokal bauen und testen vor jedem Push. Immer nur eine Phase auf einmal.

## Entscheidungen, die du unterwegs triffst

1. **Pegelziele** (bei Paket 9): Vorschlag aus dem Plan: Spitze −6 dBFS, Kicks und Percussion bis −3 dBFS, Limiter-Ceiling −1 dBFS. „Endgültig in Phase 1“ steht so im Plan.
2. **Aliasing-Grenzwert** (bei Paket 10, nach Hörtest): Vorschlag 60 dB in der Standard-Stufe. Gemessen ist 4-fach mit ADAA bei −57 dB (5 kHz, k = 27), 3 dB knapp daneben. 8-fach liegt bei −80 dB. Entschieden ist schon: Standard 4× plus ADAA, k ≤ 30, das Ziel von 60 dB gilt für die 8×-Option. Du bestätigst oder änderst nach dem Hören.
3. **Prototyp-Code übernehmen oder neu schreiben** (jetzt, vor Paket 2): Empfehlung „übernehmen und härten“, weil er 20 405 Prüfungen, Block-Unabhängigkeit und einen gemessenen Oversampler mitbringt.
4. **Dateiformat für Patches und Presets** (Paket 7): Der Plan nennt es als offenen Punkt (Parameter, Rollen, Tooltip, Version). Das Patch-Format ist Pflicht in Phase 1, das Baustein-Format erst Phase 3. Ich schlage vor, das Patch-Format zuerst als kurze deutsche Spezifikation zur Freigabe vorzulegen.
5. **Latenz 0 und die 3 bis 5 Samples Verzögerung der Oversampling-Filter** (Paket 4) – **entschieden: Latenz 0 ohne Meldung** (gemessen unter 0,1 ms). Zur Wahl stand: Als „Latenz 0“ ohne Meldung akzeptieren, oder die Zahl fest melden, oder die Filter strenger minimalphasig machen. Der Plan hat Latenz 0 entschieden, die genaue Auslegung ist offen.
6. **Qualitätsstufen:** Plan: Live (2×), Standard (4×), Hoch (8×). Entschieden ist, dass die Stufe die Latenz nie ändert. Offen: ob alle drei schon in Phase 1 als Schalter sichtbar sind oder nur der Standard.
7. **Offene Punkte des Plans, die Phase 1 berühren:** „Größe des Parameter-Pools“ (64 bleiben, messen an echten Patches), „Standard-Oversampling und ob 32 Stimmen laufen“ (teils entschieden, auf dem M3 gemessen).
8. **Patch-Tausch und Blockgrenzen** (Paket 4) – **entschieden: ausgenommen und beschrieben** (ein Tausch ohne Umbau am Block-Ablauf lässt sich nicht an einen Sample binden, er kommt aus der Oberfläche).

## Risiken für Phase 1

| Risiko | Gegenmaßnahme |
| --- | --- |
| Umfang wächst (acht große Ideen) | Gate-Kriterien einhalten, Neues in die Phase danach |
| Kostenregel eicht schlecht, Engine zu langsam | Gewichte an der echten Engine messen, 8-fach nur als Qualitätsoption |
| Aliasing nach Gehör schlechter als gemessen | Hörtest früh in Paket 10, Faktor pro Preset einstellbar |
| Der Patch-Tausch klickt oder hängt an Blockgrenzen | Test mit zufälligen Blöcken, Überblendung wie im Plan |
| Plugin-Verhalten in Logic anders als in Live | Logic am Ende, Host-Test-Befunde vorab einplanen |
| Preset-Klang zu schwach | Nur wenige, dafür von dir abgenommene Presets in Phase 1 |

## Aufwand

Zeiträume nennen wir noch nicht. **Nach Paket 2 schätze ich mit echten Zahlen** (Dauer eines PR-Zyklus, Größe der Pakete) und trage die Zeiträume hier ein.
