# Automatischer Live-Test (SQN_Test)

Stand: 20.12.2026. Ersetzt die Klickarbeit in Live (Protokoll Abschnitte 1, 2.8, 5.x, 11) durch ein Skript. Kommandos, Wire-Format und Technik: [`tools/live-test/README.md`](../tools/live-test/README.md) (englisch).

## Wie es funktioniert

Live lädt ein kleines **Remote Script** `SQN_Test` (abgeleitet von MidiBakery). Es lauscht nur auf `127.0.0.1`, mit Token (`~/Library/Application Support/SQN_Test/token.json`, nur für Dich lesbar). Ein Python-Skript `run.py` außerhalb von Live legt Spuren `SQN_TEST_*` an, lädt SQN (VST3, dann AU), spielt Noten über Clips, nimmt den Master-Ausgang über eine Audiospur mit Eingang „Resampling“ auf, analysiert die WAV-Dateien und schreibt `build/live-test/report.md` mit den WAVs daneben. Am Ende löscht es seine Spuren und stellt Tempo und Start-Quantisierung wieder her. Eigene Spuren fasst es nie an.

## Einrichten (einmalig)

1. Plugins installieren wie im Testprotokoll, Abschnitt 0.
2. `tools/live-test/install.sh` ausführen (legt einen Symlink in `~/Music/Ableton/User Library/Remote Scripts`). Folgt Live dem Symlink nicht, den Ordner `tools/live-test/SQN_Test` dorthin kopieren.
3. Live, Einstellungen, **Link, Tempo & MIDI**, bei „Control Surface“ **SQN_Test** wählen (Input/Output: Keine). Unten in Live erscheint „SQN_Test ready on port 47691“.
4. Prüfen: `python3 tools/live-test/run.py --dry-run`. Es meldet Verbindung und ob SQN unter VST3 und Audio Units gefunden wird.
5. **Parameter freischalten über Racks:** Live zeigt Skripten bei einem frisch geladenen Plugin nur „Device On“; die Plugin-Parameter erscheinen erst nach „Konfigurieren“, und Plugin-eigene Presets (`.vstpreset`, `.aupreset`) behalten das nicht. Deshalb gibt es zwei **Instrument Racks**, in denen SQN schon konfiguriert ist (einmal pro Format, Du hast sie schon gebaut):
   - Leeren Instrument Rack auf eine MIDI-Spur ziehen, SQN (VST3 bzw. Audio Units) in die Kette ziehen.
   - Am Plugin **Konfigurieren** einschalten und im Plugin **Master, m1 und k1** bewegen, damit sie in der Liste landen.
   - Rack (nicht das Plugin) speichern, in der User Library unter `Presets/Instruments/Instrument Rack/` als **`SQN Test VST3`** bzw. **`SQN Test AU`** (genau diese Namen).

   `run.py` findet die Racks dort selbst, lädt sie und spricht das Plugin als Gerät 0 → Kette 0 → Gerät 0 an. Fehlt das Rack, oder zeigt das Plugin darin nur „Device On“, lädt es das nackte Plugin und meldet die Parameter-Schritte als `manuell`. Im Report steht unter „Ladeweg“, welcher Weg benutzt wurde. `python3 tools/live-test/run.py --list-params` zeigt, was Live im Rack liefert.
**Live neu starten** (nach einer Plugin-Installation oder einer Änderung an SQN_Test, denn Live behält beides bis zum Neustart im Speicher): `tools/live-test/restart_live.sh`. Es beendet Live, beantwortet „Save changes?“ mit **Don't Save** und die Frage nach den temporären Aufnahmen mit **Delete**, und startet Live wieder. Nur für Test-Sets gedacht. Das Terminal braucht dafür das Bedienungshilfen-Recht.

**Alles in einem Lauf:** `tools/live-test/cycle.sh` führt Konfigurieren, Bauen, `ctest`, Installation von VST3 und AU, `codesign`, `auval`, Live-Neustart und `run.py` nacheinander aus und bricht beim ersten Fehler ab (dann steht die volle Ausgabe des Schritts im Terminal). Mit `--no-build` nur installieren (ohne cmake und ctest), mit `--no-live` ohne Live-Neustart und ohne Live-Lauf. Auch hier gilt: nur Test-Sets, Live wird ohne Speichern beendet.

**Testfenster:** `cycle.sh` konfiguriert mit `-DSQN_DEV_TOOLS=ON`. Dieser Build hat im Zahnrad-Menü den Eintrag „Testfenster öffnen“: ein kleines, eigenes Fenster, das immer vor dem Plugin bleibt, die Zeilen des neuesten `docs/TESTPROTOKOLL-phase*.md` mit ok/nok und Notiz zeigt (Datei wählbar, „Nur offene“) und Ergebnisse sofort in die Datei zurückschreibt (atomar; ändert jemand die Datei gleichzeitig, wird zusammengeführt, eine fremd geänderte Zeile wird nicht überschrieben und gemeldet). Schließen versteckt es nur. Von Hand bauen: `cmake -S . -B build/product -DSQN_DEV_TOOLS=ON`. CI und Releases bauen ohne den Schalter; `ctest` (`sqn_dev_tools_guard`) prüft, dass das Plugin dann nichts davon enthält.

## Lauf

```sh
python3 tools/live-test/run.py                  # VST3 und AU
python3 tools/live-test/run.py --formats VST3   # nur ein Format
```

Live sollte sonst ruhen (kein anderes Set mit Arbeit, keine Wiedergabe). Es läuft hörbar über Deine Lautsprecher, etwa 2 Minuten je Format. Ausgabe: `ok`, `nok` oder `manuell`. Exitcode 1 bei `nok`.

Der Live-Test sendet **keine Tasten** und nutzt die Zwischenablage nicht (`tools/live-test/mac_ui.py`): Er klickt nur Menüpunkte und Knöpfe von Live über die **Bedienungshilfen** (Systemeinstellungen, Datenschutz & Sicherheit, für das Terminal). Arbeitest Du gerade in einer anderen App, wartet er und lässt den Schritt aus. Schritt 9.5 prüfst Du von Hand.

## Was automatisch läuft

Protokoll 1.1–1.3, 2.1, 2.8 (nur Init), 5.2–5.6 (über das Rack), 11.1, 11.2 (Teile), 9.5 von Hand. Geprüft wird: Ton vorhanden, kein NaN, Spitze ≤ −1 dBFS (mit 0,1 dB Spielraum), kein Knacken (einfache Ableitungsprüfung), Parameter ändern den Pegel, Automation läuft und der Regler folgt.

## Prüfungen je Protokollzeile (Paket 3, 22.12.2026)

Zusätzlich zu den Schritten oben läuft für VST3 ein Teil, der **je Protokollzeile** meldet und dieselben Ergebnisdateien schreibt wie die C++-Tests (`build/product/rows/sqn_live_tests.jsonl`). `cycle.sh` trägt sie dann zusammen mit den anderen automatischen Ergebnissen in `docs/TESTPROTOKOLL-phase*.md` ein (`auto ok`). Lief Live nicht (Bildschirm gesperrt, Rack oder Postfach fehlt), steht dort `auto: nicht gelaufen`, nie `auto ok`.

Dafür braucht es zwei Dinge, die `cycle.sh` selbst herstellt:

1. **Das Rack „SQN Test FX VST3“.** `tools/live-test/make_racks.py` baut es aus Deinem Rack „SQN Test VST3“ und legt es daneben in die User Library. Es enthält zusätzlich die 19 Effekt-Regler und „Slot 1 On“ bis „Slot 8 On“ (das Konfigurieren per Hand entfällt).
2. **Das Dev-Postfach im Plugin** (nur Entwickler-Build, nur Dateien, nie im Release): Live kann im Plugin keinen Patch wählen, keinen Regler umbenennen oder binden und nicht sehen, was das Plugin mit der Automation tat. Das Postfach (`<Nutzerordner>/dev/commands`, auf dem Mac `~/Library/Klirrwerk/SQN/dev/`) tut das. Es ist ohne diesen Ordner untätig, `run.py` legt ihn an.

Geprüft werden Zeilen 3.4, 3.7, 7.9, 7.11 und P1 5.7 ganz, von 7.8, 7.10 und 11.7 nur die Teile, die Live kann (im Report als „(Teil)“). Details: README in `tools/live-test/`.

`cycle.sh` hält den Bildschirm während des Laufs wach (`caffeinate`), weil ein gesperrter oder dunkler Bildschirm Lives Dialoge verbirgt.

## Phase 3 (24.12.2026)

`run.py` prüft nach den bisherigen Schritten auch die Zeilen 2.x aus [`TESTPROTOKOLL-phase3.md`](TESTPROTOKOLL-phase3.md) (Preset-Liste, „Program“, H2 und H3, Wechsel und Würfeln bei gehaltener Note, Anhören). Der ganze Lauf:

```sh
SQN_LIVETEST_DIR="$PWD/build/live-test/user" tools/live-test/cycle.sh --reopen
```

`--reopen` speichert ein Test-Set unter `build/live-test/h2 Project/`, startet Live zweimal neu und prüft, dass nach dem Öffnen der geänderte Klang da ist. Dafür muss der Bildschirm entsperrt sein und das Terminal das Bedienungshilfen-Recht haben. `--phase3` lässt nur die Phase-3-Prüfungen in Live laufen. Zeigt `SQN_Test` noch in einen anderen Ordner als den, aus dem Du testest, vorher dort `tools/live-test/install.sh` ausführen und Live neu starten.

## Was manuell bleibt

| Schritte | Grund |
| --- | --- |
| 1.4, 1.5, 3.x, 4.x, 5.7, 5.8 | Plugin-Fenster, Tastatur, Tooltips |
| 2.2–2.5 | Werks-Presets: `run.py` wählt sie in diesem Teil nicht (sein Bericht nennt noch den alten Grund „nur ein Programm“; SQN meldet heute 128 Programmplätze, geprüft wird „Program“ im Phase-3-Teil) |
| 2.6, 2.7, 10.x | Hörentscheidungen |
| 6.x, 9.1–9.4, 9.6 | Datei-Dialoge im Plugin |
| 7.x | Modus, Stimmen, Unison sind nicht automatisierbar; Pitch-Bend gibt es in Lives Skript-API nicht als Hüllkurve |
| 8.x | Skala und Preset nur im Plugin; Noten bei gestopptem Transport brauchen MIDI-Eingabe |
| 12.x | Logic Pro |

Ideen, um davon noch etwas zu holen: pro Werks-Preset ein Rack nach demselben Muster (einmal von Hand speichern), das das Skript lädt; oder später ein Test-Hook im Plugin.

## Stand der Läufe

**29.12.2026:** Das Skript läuft gegen ein echtes Live; zuletzt am 28.12.2026, VST3 und AU ohne Fehler, auch Set speichern, Live neu starten und wieder öffnen (`PLAN-phase5.md`). Die Unit-Tests (`ctest` Test `sqn_live_test_tools`) laufen gegen eine Attrappe. Frühere Warnung vor dem ersten echten Lauf: Er kann an Details der Live-API scheitern (z. B. Aufnahme-Routing „Resampling“, Pfad der aufgenommenen Datei, Hüllkurven-API). Ebenfalls ungeprüft: ob Live eine Automations-Hüllkurve für einen Parameter *innerhalb* eines Racks anlegt. Falls nicht, meldet das Skript Schritt 5.6 als `manuell`; Ausweg dann: Master auf ein Rack-Makro legen und das Makro automatisieren. Fehlermeldungen stehen im Terminal und in Lives `Log.txt`.
