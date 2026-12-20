# Automatischer Live-Test (SQN_Test)

Stand: 20.12.2026. Ersetzt die Klickarbeit in Live (Protokoll Abschnitte 1, 2.8, 5.x, 11) durch ein Skript. Kommandos, Wire-Format und Technik: [`tools/live-test/README.md`](../tools/live-test/README.md) (englisch).

## Wie es funktioniert

Live lädt ein kleines **Remote Script** `SQN_Test` (abgeleitet von MidiBakery). Es lauscht nur auf `127.0.0.1`, mit Token (`~/Library/Application Support/SQN_Test/token.json`, nur für Dich lesbar). Ein Python-Skript `run.py` außerhalb von Live legt Spuren `SQN_TEST_*` an, lädt SQN (VST3, dann AU), spielt Noten über Clips, nimmt den Master-Ausgang über eine Audiospur mit Eingang „Resampling“ auf, analysiert die WAV-Dateien und schreibt `build/live-test/report.md` mit den WAVs daneben. Am Ende löscht es seine Spuren und stellt Tempo und Start-Quantisierung wieder her. Eigene Spuren fasst es nie an.

## Einrichten (einmalig)

1. Plugins installieren wie im Testprotokoll, Abschnitt 0.
2. `tools/live-test/install.sh` ausführen (legt einen Symlink in `~/Music/Ableton/User Library/Remote Scripts`). Folgt Live dem Symlink nicht, den Ordner `tools/live-test/SQN_Test` dorthin kopieren.
3. Live, Einstellungen, **Link, Tempo & MIDI**, bei „Control Surface“ **SQN_Test** wählen (Input/Output: Keine). Unten in Live erscheint „SQN_Test ready on port 47691“.
4. Prüfen: `python3 tools/live-test/run.py --dry-run`. Es meldet Verbindung und ob SQN unter VST3 und Audio Units gefunden wird.
5. **Parameter freischalten (wahrscheinlich nötig):** Live zeigt Skripten nur Plugin-Parameter, die über „Konfigurieren“ freigegeben sind. `python3 tools/live-test/run.py --list-params` zeigt, was Live wirklich liefert. Steht dort nur „Device On“ (1 Parameter): SQN in Live laden, „Konfigurieren“ einschalten, im Plugin **Master, m1 und k1** bewegen, dann das Gerät als Live-Preset speichern. Das ist der Rest-Handgriff; danach ist die Liste vollständig. (Das Skript lädt dieses Preset noch nicht selbst; bis dahin meldet es die Parameter-Schritte als `manuell`.)

## Lauf

```sh
python3 tools/live-test/run.py                  # VST3 und AU
python3 tools/live-test/run.py --formats VST3   # nur ein Format
python3 tools/live-test/run.py --save-reopen    # zusätzlich Schritt 9.5
```

Live sollte sonst ruhen (kein anderes Set mit Arbeit, keine Wiedergabe). Es läuft hörbar über Deine Lautsprecher, etwa 2 Minuten je Format. Ausgabe: `ok`, `nok` oder `manuell`. Exitcode 1 bei `nok`.

`--save-reopen` bedient Live per `osascript` (Cmd+Umschalt+S in ein Set unter `build/live-test/set/`, dann `open`). Dafür braucht das **Terminal** Rechte unter Systemeinstellungen, Datenschutz & Sicherheit, **Bedienungshilfen**. Achtung: Das aktuelle Live-Set wird dadurch unter neuem Namen gespeichert. Nur in einem leeren Set benutzen. Standardmäßig aus.

## Was automatisch läuft

Protokoll 1.1–1.3, 2.1, 2.8 (nur Init), 5.2–5.6, 11.1, 11.2 (Teile), 9.5 mit `--save-reopen`. Geprüft wird: Ton vorhanden, kein NaN, Spitze ≤ −1 dBFS (mit 0,1 dB Spielraum), kein Knacken (einfache Ableitungsprüfung), Parameter ändern den Pegel, Automation läuft und der Regler folgt.

## Was manuell bleibt

| Schritte | Grund |
| --- | --- |
| 1.4, 1.5, 3.x, 4.x, 5.7, 5.8 | Plugin-Fenster, Tastatur, Tooltips |
| 2.2–2.5 | Werks-Presets: SQN meldet dem Host nur ein Programm, Presets wählt man nur im Plugin |
| 2.6, 2.7, 10.x | Hörentscheidungen |
| 6.x, 9.1–9.4, 9.6 | Datei-Dialoge im Plugin |
| 7.x | Modus, Stimmen, Unison sind nicht automatisierbar; Pitch-Bend gibt es in Lives Skript-API nicht als Hüllkurve |
| 8.x | Skala und Preset nur im Plugin; Noten bei gestopptem Transport brauchen MIDI-Eingabe |
| 12.x | Logic Pro |

Ideen, um davon noch etwas zu holen: pro Werks-Preset ein Live-Geräte-Preset (einmal von Hand speichern), das das Skript lädt; oder später ein Test-Hook im Plugin.

## Nicht getestet

Der Code lief bisher nur gegen eine Attrappe von Live (Unit-Tests, `ctest` Test `sqn_live_test_tools`). Der erste echte Lauf kann an Details der Live-API scheitern (z. B. Aufnahme-Routing „Resampling“, Pfad der aufgenommenen Datei, Hüllkurven-API). Fehlermeldungen stehen im Terminal und in Lives `Log.txt`.
