# Testprotokoll Phase 3: Sine Qua Non – Formel-Synthesizer

Stand: 24.12.2026. Phase 3 „Science-Pack, Würfel, Presets“ (`docs/PLAN-phase3.md`). Die Abschnitte 1 und 2 laufen **automatisch**, dort hast Du nichts zu tun. Von Hand bleiben Abschnitt 3 (Ableton Live, etwa 30 Minuten, davon 20 Hören) und am Ende Abschnitt 4 (Logic Pro, etwa 10 Minuten). Apple Silicon, kein Windows.
Bei `nok` bitte in „Notiz“ schreiben, was Du gesehen oder gehört hast.
**Stand 29.12.2026:** Phase 3 ist seit dem 25.12.2026 geschlossen. Übersprungene Zeilen sind „nicht getestet“ und werden nicht nachgeholt (Maxx, 27.12.2026).

**Mit dem Testfenster:** Im Entwickler-Build (`SQN_DEV_TOOLS=ON`) öffnet Zahnrad-Menü, „Testfenster öffnen“ diese Tabellen vor dem Plugin.

**Lauf der automatischen Prüfungen** (macht der Agent, Bildschirm entsperrt, Live sonst leer):

```sh
SQN_LIVETEST_DIR="$PWD/build/live-test/user" tools/live-test/cycle.sh --reopen
```

Er baut, testet, installiert, startet Live neu und trägt `auto ok` ein. `auto: nicht gelaufen` heißt: nicht geprüft (Grund in `build/live-test/report.md`), nicht bestanden. Bleibt eine Zeile aus Abschnitt 2 so stehen, sagt der Agent Dir, ob daraus eine Handprüfung wird.

## 1. Automatisch im Build (ctest)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 1.1 | Würfel-Netz, Stichprobe (Gate: keine stillen oder zu lauten Würfe) | Jeder ausgegebene Wurf klingt und bleibt in den Pegelgrenzen. Der volle 10 000er-Lauf (`sqn_dice_net_run`) lief am 24.12.2026 ohne Fehlschlag | auto ok (2026-12-24, sqn_dice_net_tests) | |
| 1.2 | Gleicher Seed (Gate) | Gleiche Eingaben geben byte-gleiche Patches | auto ok (2026-12-24, sqn_dice_tests) | |
| 1.3 | Bausteine und ganze Klänge (Gate) | Jeder lädt, klingt, hat Tooltip und Referenz-Wiedergabe | auto ok (2026-12-24, sqn_science_pack_tests) | |
| 1.4 | Ganzer Patch-Wechsel bei gehaltener Note, im Kern | Neuester Klang hörbar, kein Knacken, Effekt-Fahne klingt weiter | auto ok (2026-12-24, sqn_patch_change_tests) | |
| 1.5 | Gebaute Plugins: Parameter und Programmliste | IDs und Reihenfolge unverändert, 128 Programme mit festen Namen, VST3 mit einem Parameter „Program“ | auto ok (2026-12-24, sqn_host_tests) | |
| 1.6 | H2 im Test-Host: Programm wählen, ändern, Zustand in neue Instanz (VST3, AU) | Der geänderte Klang bleibt, auch wenn der Host danach das gemeldete Programm wählt | auto ok (2026-12-24, sqn_host_tests) | |
| 1.7 | H3 im Test-Host (VST3): „Program“ setzen | Das passende Werks-Preset lädt | auto ok (2026-12-24, sqn_host_tests) | |
| 1.8 | „Anhören“ beim Offline-Export | Die Vorschau ist nie im Export, gehaltene Noten klingen gleich | auto ok (2026-12-24, sqn_ui_tests) | |
| 1.9 | Preset-Ordner: speichern, überschreiben, umbenennen, löschen, Favoriten | Kein alter Inhalt geht verloren (Datei oder Papierkorb) | auto ok (2026-12-24, sqn_preset_tests) | |

## 2. Automatisch in Live (`run.py`, Teil Phase 3)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 2.1 | H1: Preset-Liste, die Live Skripten zeigt (VST3, AU) | Kick, Bass, Arp, Pad stehen darin. „nicht gelaufen“: Live gibt die Liste nicht heraus, dann zählt Zeile 4.1 | auto: nicht gelaufen (sqn_live_tests) | Von Hand: nicht getestet (Maxx, 27.12.2026: übersprungen, wird nicht nachgeholt) |
| 2.2 | Parameterliste in Live (VST3) | „Program“ genau einmal, die bisherigen Namen unverändert | auto ok (2026-12-24, sqn_live_tests) | |
| 2.3 | H2: Programm wählen, ändern, Spur duplizieren, Gerät löschen und Rückgängig (VST3, AU) | Immer der geänderte Klang, nie wieder das Werks-Preset darüber | auto ok (2026-12-24, sqn_live_tests) | |
| 2.4 | H2: Set speichern, Live neu starten, Set öffnen (VST3, AU, nur mit `--reopen`) | Nach dem Öffnen der geänderte Klang | auto ok (2026-12-24, sqn_live_tests) | |
| 2.5 | H3: „Program“ in einem Clip automatisieren (VST3) | Beim Abspielen wechselt Kick zu Bass | auto ok (2026-12-24, sqn_live_tests) | |
| 2.6 | Ganzer Klangwechsel bei gehaltener Note, dreimal | Klingt weiter, Lücke höchstens 50 ms, kein Knacken, kein Block über seiner Zeit | auto ok (2026-12-24, sqn_live_tests) | |
| 2.7 | Preset Bass ↔ Pad bei gehaltener Note | Wie 2.6, Lücke höchstens 100 ms | auto ok (2026-12-24, sqn_live_tests) | |
| 2.8 | Würfeln bei gehaltener Note | Klingt mit dem neuen Klang weiter, kein Knacken | auto ok (2026-12-24, sqn_live_tests) | |
| 2.9 | Würfeln, Rückgängig, Wiederholen | Lives Regler (Namen und Werte) folgen jedem Schritt | auto ok (2026-12-24, sqn_live_tests) | |
| 2.10 | „Anhören“ in Live | Hörbar, Patch und Regler unverändert. Nimmst Du in Live dabei per Resampling auf, ist die Vorschau mit drauf: Sie ist Teil des Plugin-Ausgangs | auto ok (2026-12-24, sqn_live_tests) | |

## 3. Von Hand in Live (etwa 30 Minuten)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 3.1 | Hören: die Hörseite der Würfe (`cmake --build build/coreonly --target hoermappe_wuerfel_netz`, der Agent öffnet sie), etwa 10 Minuten | Die meisten Würfe sind brauchbar, keiner ist unangenehm; Auswahl kopieren und dem Agenten geben | | |
| 3.2 | Hören: die Entwürfe neuer Bausteine und die Rausch-Hi-Hat (Hörseite vom Agenten), etwa 10 Minuten | Du gibst jeden frei oder lehnst ihn ab | | |
| 3.3 | Aussehen: Würfel-Bereich, Preset-Browser und Bibliothek in Live bei kleinem und großem Fenster | Verständlich, nichts abgeschnitten, gefällt Dir | ok | Maxx, 27.12.2026, Stand a88604c |
| 3.4 | H6: Spur auf „Latch“, im Arrangement aufnehmen, Preset im Plugin wechseln | Aufgezeichnet wird höchstens der Wechsel selbst; danach lässt sich die Automation normal löschen. Notiere, was aufgezeichnet wurde | nicht getestet | Maxx, 27.12.2026, Stand a88604c: übersprungen, wird nicht nachgeholt |
| 3.5 | H4: Klang ändern, in Live als Preset speichern (Diskette am Gerät), anderes wählen, gespeichertes laden | Der geänderte Klang ist wieder da, Regler-Namen wie vorher | ok | Maxx, 27.12.2026, Stand a88604c |
| 3.6 | H5: eine `.sqnpatch`-Datei aus dem Finder ins Plugin-Fenster ziehen | Die Datei lädt; eine andere Datei wird abgelehnt | ok | Maxx, 27.12.2026, Stand a88604c |
| 3.7 | H3: das Set aus 3.4 oder einen Clip mit „Program“-Automation exportieren (Bounce) und die Datei anhören | Die Preset-Wechsel sind wie beim Abspielen zu hören | nicht getestet | Maxx, 27.12.2026, Stand a88604c: übersprungen, wird nicht nachgeholt |

## 4. Von Hand in Logic Pro, am Ende der Phase (etwa 10 Minuten)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 4.1 | H1 und H2: Werks-Preset im Preset-Menü des Plugin-Fensters wählen, ein Macro ändern, Projekt speichern, schließen, öffnen; Spur duplizieren | Die Werks-Presets stehen im Menü; nach dem Öffnen und in der Kopie der geänderte Klang | nicht getestet | Maxx, 27.12.2026: übersprungen, wird nicht nachgeholt |
| 4.2 | H4: in Logic als Einstellung speichern (`.aupreset`), anderes wählen, gespeicherte laden | Der geänderte Klang ist wieder da | nicht getestet | Maxx, 27.12.2026: übersprungen, wird nicht nachgeholt |
| 4.3 | H7: im Plugin ein Preset speichern, „Ordner öffnen“, das Preset löschen | Datei liegt im Ordner, der Finder öffnet ihn, die gelöschte Datei ist im Papierkorb | nicht getestet | Maxx, 27.12.2026: übersprungen, wird nicht nachgeholt |
| 4.4 | Während eine Note klingt: Preset vor und zurück, einmal würfeln | Klingt weiter, kein Knacken | nicht getestet | Maxx, 27.12.2026: übersprungen, wird nicht nachgeholt |
