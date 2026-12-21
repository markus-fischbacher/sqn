# SQN – Plan für Phase 2 „Morph und Oberfläche“

20.12.2026 · Status: freigegeben (Maxx, 20.12.2026)

Dieser Plan konkretisiert Phase 2 aus `docs/PLAN.md`. Er erfindet keine neuen Produktentscheidungen. Gilt nur für Apple Silicon, Windows bleibt zurückgestellt (Entscheidung 19.12.2026).

## Ziel und Gate

**Ziel:** M2 „interne Beta“. Morph, XY-Pad und die echte Oberfläche, gut genug, dass Du das Plugin in eigenen Tracks nutzt.

**Gate-Kriterien aus `PLAN.md`:**

- Parameter-Automation in Live (VST3) und am Ende der Phase in Logic (AU) verlustfrei aufgezeichnet und abgespielt.
- Oberfläche bei 100, 150 und 200 Prozent Skalierung und beim Monitorwechsel korrekt.
- Undo und Redo über alle Befehle bestanden.
- Einfach-Ansicht ohne Hilfe bedienbar: In dieser Phase testet **eine Person mit der Standalone-App** (keine DAW, interessiert an Mathe). Die Abnahme mit fünf Einsteigern vor dem Release bleibt.

**Reihenfolge der Tests:** Während der Phase nur in Live, Logic kommt am Ende dazu.

## Entscheidungen (Maxx, 20.12.2026)

1. **Warp**, die dritte Morph-Art, kommt später. Phase 2 baut Crossfade und Parameter-Morph.
2. **Patch-Canvas:** Etappen a bis c (anzeigen, Kabel mit Typprüfung, Knoten ziehen mit Zoom und Pan). Feinschliff wie Auto-Layout und Knoten auf Kabel ziehen kommt später.
3. **Einsteiger-Test:** eine Testperson mit der Standalone-App. Weil sie keine DAW hat, muss die App vor dem Test fertig sein; deshalb bleiben Standalone und Effekte in Phase 2 (keine eigene Phase 2b). Die Person ist an Mathe interessiert und damit keine typische Einsteigerin. Was sie leicht findet, ist für Einsteiger ohne Mathe nicht automatisch leicht; das prüft die Abnahme vor dem Release.

## Arbeitspakete in Reihenfolge

1. **Specs zuerst (Deutsch, Du gibst frei):** Morph-Knoten und XY-Pad in Formelsprache und Patchformat, Oberflächen-Spezifikation aus dem UI/UX-Review (Abschnitt „Bedienung und Oberfläche“ in `PLAN.md`), Theme-Format.
2. **Morph-Knoten und XY-Pad im Kern:** Crossfade mit gleicher Leistung und Phasenabgleich, Parameter-Morph, Glättung aller Morph-Regler, Kostenregel (doppelte Rechenzeit außer an den Enden), Patchformat 1.1 mit Migration alter Patches. `xy_x` und `xy_y` sind schon Host-Parameter.
3. **Theme-System:** Design-Token als JSON, die drei Themes Neon Cyber (Standard), Industrial, Oszilloskop, Benutzerordner für eigene Themes. Schriften gebündelt, OFL-Lizenz geprüft und beigelegt. Keine festen Farben im Code.
4. **Texte und Sprache:** Alle Oberflächentexte in eine Tabelle statt `tr(de, en)` im Code. Sprachauswahl in den Einstellungen (Deutsch, Englisch, System), gilt für alle Instanzen, nicht im Patch.
5. **Einfach-Ansicht:** Macro per Rechtsklick an einen Regler binden, Vorlagen-Auswahl beim leeren Start, Statusanzeige je Slot, Knöpfe für Rückgängig und Wiederholen in der Kopfzeile.
6. **Formeleditor:** Syntaxfarben, Vervollständigung, Hinweis zu den Argumenten, Hilfe beim Überfahren mit Cmd-Klick zur Hilfeseite, Panel „Funktionen“. Alles aus `core/reference/functions.json`.
7. **Kurvenanzeige je Rolle** mit ziehbaren Griffen, die die Konstanten ändern. Daten kommen lock-free aus dem Audio-Thread, gezeichnet mit etwa 60 Bildern pro Sekunde.
8. **Patch-Canvas in Etappen:** a) Graph anzeigen, b) Kabel mit Typprüfung (nur vorwärts, Signaltyp auch über Linienstil und Port-Form), c) Knoten ziehen, Zoom und Pan auch per Trackpad.
9. **Fenster:** HiDPI bei 100, 150 und 200 Prozent, Monitorwechsel, kompaktes Layout unter 960×600.
10. **Standalone-App:** Audio- und MIDI-Wahl (gespeichert, Gerätewechsel im Betrieb ohne Absturz), Bildschirm-Klaviatur und Computertastatur, eigenes Tempo mit Start, Stopp und Tap, MIDI-Learn, WAV-Aufnahme (24 Bit).
11. **Effekte am Ende der Phase:** Chorus, Delay, Hall vor dem Limiter, je Dry/Wet und Ein/Aus. Schwanzlänge an den Host, Überblenden beim Presetwechsel, feste Regler in der Parameterliste hinter den Macros.
12. **Testfenster** für Handtests im Entwickler-Build (siehe `PLAN.md`, „Teststrategie und Abnahme“).
13. **Rest aus Phase 1:** Kosten-Gewichte auf ruhigem Rechner neu messen, `-Wconversion` im Kern, Fuzzing für Stimmen-Modi und Ereignisse, Comboboxen ohne Mausrad.
14. **Abschluss:** Test mit der Testperson (Standalone), Live (VST3 und AU), dann Logic (AU), Eintrag in `PLAN.md`.
15. **Sustain und Modrad** (neu am 20.12.2026, entschieden von Maxx): Sustain-Pedal (MIDI CC 64) und Modulationsrad (CC 1, Eingang `modwheel`) samt CC 120, 121 und 123, Spec 1.1.1 zuerst (Maxx gibt frei, bevor Code entsteht), dann Kern, Tests und Live-Test. **Grund:** `PLAN.md` fordert in der Host-Testliste „MIDI: Pitch-Bend, Modrad, Sustain, Alle-Noten-aus“ und nennt beide als Formel-Eingänge, im Kern und im Plugin gibt es aber weder CC 1 noch CC 64. Der Ereignis-Fuzzer (`core/fuzz`, `checkEvents`) muss um CC 1, 64, 120 und 123 (und 121) erweitert werden. Die Standalone-App bekommt Schieber und Schalter dafür (Paket 10, siehe Offene Fragen der Spec). Paket 15 steht vor dem Abschluss (14); die Nummer bleibt 15, damit keine andere Nummer sich ändert.

**Achtung bei der Parameterliste:** Die Host-Parameter sind eingefroren (Phase 1, Entscheidung 15). Neue Parameter wie die Effekt-Regler kommen nur **hinten** dazu, mit neuer Versionsangabe, damit alte Projekte ihre Automation behalten.

## Arbeitsweise

- Jedes Paket ein oder mehrere PRs, gebaut von Agenten (Sonnet für Engine, Editor, Audio und Tests; Haiku für mechanische Teile). Der Hauptthread prüft und merged.
- Specs (Paket 1) gibst Du frei, bevor Code dazu entsteht.
- Nach jedem Merge läuft `tools/live-test/cycle.sh`. Das Live-Skript lernt Morph und XY-Pad.
- Paket 1 zuerst; danach 2 bis 4 teils parallel; 5 bis 9 bauen auf 3 und 4 auf; 10 vor dem Test mit der Testperson; 11 am Ende.

## Stand 20.12.2026

| Paket | Stand | PRs |
| --- | --- | --- |
| 1 Specs | erledigt (freigegeben 20.12.2026) | #66, #67 |
| 2 Morph und XY-Pad | erledigt (Live-Test der Automation von `morph1`–`morph4` steht aus) | #69 |
| 3 Themes | erledigt (Schriften OFL 1.1 geprüft) | #68 |
| 4 Texte und Sprache | erledigt (auch 400/800 ms Formelübernahme) | #70 |
| 5 Einfach-Ansicht | offen | – |
| 6 Formeleditor | erledigt (F1 und Tastatur im Host: Live-Test steht aus) | siehe PR |
| 7 Kurvenanzeige | fertig, PR offen | Vorschau auf dem Message-Thread aus der kompilierten Formel (`core/include/sqn/curves.h`), kein Audio-Thread-Zugriff; Datenweg freigegeben 20.12.2026. Offen als Folgeaufgabe: Live-Marke der laufenden Stimme (braucht die lock-free Warteschlange) |
| 8 Patch-Canvas | Etappen a bis c fertig, PR offen | Tab „Canvas“ (nimmt die volle Breite, ersetzt die Slot-Liste solange er offen ist); Graph aus `core/include/sqn/graph.h` (eine Wahrheit, keine eigene Datenhaltung), Kabel-Befehle mit Undo, Knotenlage im Patch (`layout`, Spec 1.2.1 Abschnitt 3b, kein neues Format). Noch offen: Auto-Layout, Knoten auf Kabel ziehen, Mini-Kurve im Knoten, Neuanlegen von Morph-Knoten im Canvas (Entscheidung 20.12.2026). Zuordnung Kabel zu Formel: Vorschlag, von Maxx zu bestätigen (21.12.2026), siehe `core/docs/commands.md` Abschnitt „Canvas“ |
| 9 Fenster | fertig, PR offen | Zoom 75–200 % (Editor-Maßstab, global gespeichert), kompaktes Layout unter 960×600 mit Symbolen in der Kopfzeile, Monitor begrenzt Zoom und Größe, Fenstergröße (Plugin) und Fensterlage (App) werden gespeichert; Tab „Regler“ gekürzt, weil sechs Tabs nicht passten. Handtest Monitorwechsel: `TESTPROTOKOLL-phase2.md` Abschnitt 9. Vorschläge in `SPEC-oberflaeche-v1.0.md` Abschnitt 8 |
| 10 Standalone-App | fertig, PR offen | eigene App-Hülle (`StandaloneApp.cpp`) statt JUCE-Standardfenster; reine Logik in `src/app_logic`; Handtest siehe `TESTPROTOKOLL-phase2.md` Abschnitt 6 |
| 11 Effekte | fertig, PR offen | Spec `SPEC-effekte-v1.0.md` (Entwurf). Abweichung vom Plan: Effekt-Regler stehen am **Ende** der eingefrorenen Parameterliste (nicht hinter den Macros), Macro-Bindung für Effekt-Regler offen. Hörtest und Live-Bounce stehen aus |
| 12 Testfenster | erledigt (Handtest in Live steht aus) | siehe PR |
| 13 Rest aus Phase 1 | offen | – |
| 14 Abschluss | offen | – |
| 15 Sustain und Modrad | Spec 1.1.1 freigegeben (#74), Kern und Plugin umgesetzt, PR offen (Live-Test offen) | #74 |
