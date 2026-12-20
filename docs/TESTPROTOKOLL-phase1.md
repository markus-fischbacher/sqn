# Testprotokoll Phase 1: Sine Qua Non – Formel-Synthesizer

Stand: 20.12.2026. Das ist Paket 12 aus `docs/PLAN-phase1.md`: Dein Host-Test und die Hörprobe. Zuerst **Ableton Live**, am Ende der Phase **Logic Pro** (AU). Erst wenn beides durch ist, gilt das Gate von Phase 1 als bestanden.
Apple Silicon, kein Windows. Die Schrittnummern sind die des ursprünglichen Protokolls mit 85 Schritten und bleiben, damit Ergebnisse nachvollziehbar sind.

Trage das Ergebnis in die Spalte „Ergebnis“ ein (`ok` oder `nok`), Auffälligkeiten in „Notiz“. Bei `nok` bitte Schritt, Host (Live/Logic, VST3/AU) und was Du gehört oder gesehen hast notieren.

## Kurz vorweg: Was automatisch läuft

| Alte Nr. | Prüfung | Wo | Befehl / Ort |
| --- | --- | --- | --- |
| 1.1–1.3, 2.1, 11.1 | Plugin wird gefunden, lädt, Init gibt sofort Ton (kein NaN, Spitze ≤ −1 dBFS, kein Knacken) | Live-Skript (VST3 und AU, jeweils im Rack „SQN Test …“) | `python3 tools/live-test/run.py` |
| 2.8 | Akkord aus 6 Tönen, Velocity 127: nie über 0 dBFS | Host-Test (alle Presets, beide Formate); Live-Skript (nur Init) | CI `sqn_host_tests`; `run.py` |
| 5.2–5.6, 11.2 (Teile) | Regler ändert den Pegel, Macro m1 lesbar, Parameter in Lives Liste, Automation läuft und der Regler folgt | Live-Skript über das Rack; Host-Test (Automation mitten im Rendern, kein NaN) | `run.py`; CI `sqn_host_tests` |
| 9.5 | Zustand speichern und laden | Host-Test (Zustands-Rundlauf); Live-Skript nur mit `--save-reopen` | CI `sqn_host_tests`; `run.py --save-reopen` |
| 1.x, 6.x, 7.x (Audio), 8.x (Skalenwechsel) | Gebautes VST3 und AU wie ein DAW geladen: Parameter-IDs und Reihenfolge, Latenz 0, Presets bei 44,1/48/96 kHz, Blockgrößen, Pitch-Bend, Mono/Legato/Glide, Arp mit Skalenwechsel über den Zustand, schweres Patch begrenzt Stimmen, kaputter Zustand behält die Rohdaten | CI (und lokal) `sqn_host_tests` | `ctest --test-dir build/product --output-on-failure` |
| 1.4 (Teil), 2.x, 3.1, 3.5–3.9, 4.x, 5.1–5.3, 5.7, 5.8, 6.x, 7.x (Bedienelemente), 9.1–9.3 | Editor im Prozess, über die Komponenten bedient: Layout bei 800×500 bis 960×600 ohne Überlappung oder Abschneiden, Formel tippen, Fehlermeldung mit ID und Hilfeseite, Rückgängig/Wiederholen, Referenz-Menü, Tooltips vorhanden, Umbenennen, Preset-Menü, Kostenregel, Bedienung der Stimmen-Einstellungen | CI `sqn_ui_tests` (Deutsch und Englisch); Screenshots als CI-Artefakt **`ui-shots`** (Actions, Lauf öffnen, Artefakte) | `ctest …`, Bilder in `build/product/ui-shots/` |
| 2.6 | Pegel je Werks-Preset: Lautheit der typischen Phrase gegen das Ziel −18 LUFS (Hörtest 20.12.2026); der Test schlägt an, wenn ein Preset mehr als 0,25 dB daneben liegt. Das Ziel steht nur in `core/tools/level_target.h` | ctest `sqn_factory_levels` (`sqn_levels --check`, läuft in `ctest` und CI) | `ctest --test-dir build/product -R sqn_factory_levels` |
| 2.7, 10.1–10.8 | Hörentscheidungen: Lautheit (2.7, im Hörtest 20.12.2026 auf −18 LUFS korrigiert), Aliasing, Filter, Arp (alle entschieden) | Hörmappe (WAV-Dateien und eine Seite zum Anhören) | `cmake --build build/product --target hoermappe`, dann `build/hoermappe/index.html` |

Was die Tests **nicht** erreichen: echte Tastatur (deutsche Tottaste `^`), Tastaturfang und Zwischenablage im Host, wie ein Fenster aussieht und sich anfühlt, Datei-Dialoge, alles, was Du nach Gehör beurteilst, und Logic.

## Vorbereitung

```sh
cmake -S . -B build/product -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/product
ctest --test-dir build/product --output-on-failure   # muss mit „100% tests passed“ enden
OUT=build/product/src/plugin/sqn_plugin_artefacts/Release
mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
cp -R "$OUT/VST3/Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/VST3/
cp -R "$OUT/AU/Sine Qua Non.component" ~/Library/Audio/Plug-Ins/Components/
killall -9 AudioComponentRegistrar 2>/dev/null; true
auval -v aumu Sqn1 Klrw                              # muss „AU VALIDATION SUCCEEDED“ melden
```

Live-Skript einrichten (einmalig, Remote Script und die Racks „SQN Test VST3/AU“): `docs/live-test.md`. Aufräumen danach:

```sh
rm -rf ~/Library/Audio/Plug-Ins/VST3/"Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/Components/"Sine Qua Non.component"
killall -9 AudioComponentRegistrar 2>/dev/null; true
```

## 1. Bereits getestet (Maxx, 20.12.2026, Live VST3)

Deine Einträge, unverändert.

### 1. Live: Laden und sofort Ton

| Nr  | Schritt                                                          | Erwartet                                                                            | Ergebnis | Notiz                                                                                                                                                 |
| --- | ---------------------------------------------------------------- | ----------------------------------------------------------------------------------- | -------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1.1 | Scan, kein Meldungsfenster                                       | Plugin „Sine Qua Non“ taucht unter VST3 und unter Audio Units auf                 | ok       |                                                                                                                                                       |
| 1.2 | Neue MIDI-Spur, „Sine Qua Non“ als **VST3** daraufziehen | Fenster öffnet, Titel „Sine Qua Non“ mit „Formel-Synthesizer“, Preset „Init“ | ok       |                                                                                                                                                       |
| 1.3 | Sofort eine Note spielen, ohne etwas einzustellen                | Du hörst einen Sinus mit leiser zweiter Harmonischer, ohne Knacken                 | ok       |                                                                                                                                                       |
| 1.4 | Fenster ist 960×600, Größe ziehen bis klein                   | nicht kleiner als 800×500, nichts abgeschnitten, nichts überlappt                 | ?        | wenn ich es auf das mininum verkleinere, verschwinden controls. ich kann nicht erkennen, welche größe das fenster hat, wenn ich die größe ändere |
| 1.5 | Fenster wieder größer ziehen, schließen, öffnen              | Zustand bleibt, Klang bleibt                                                        | ok       |                                                                                                                                                       |

Nachtrag zu 1.4: Seit PR #46 zeigt das Fenster beim Ziehen seine Größe an und die Scrollleisten sind breiter. Unter 960×600 scrollt der Inhalt weiterhin (kompaktes Layout offen). **1.4 bitte neu prüfen** (Zeile 1.4 bei „Noch von Hand“).

### 2. Werks-Presets und Pegel

Spiele jeweils C3 (Velocity etwa 100) und danach eine kurze Melodie und einen Akkord. Pegelanzeige beobachten.

| Nr  | Schritt                                                                                      | Erwartet                                                                                   | Ergebnis | Notiz                        |
| --- | -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------ | -------- | ---------------------------- |
| 2.1 | Preset **Init**                                                                        | wie 1.3                                                                                    | ok       |                              |
| 2.2 | Preset **Kick** (Note C1 bis C2, kurz)                                                 | kurze Kick mit Tonhöhen-Absenkung, kein Knacken am Ende                                   | ok       |                              |
| 2.3 | Preset **Bass** (C1 bis C2, Töne halten und wiederholen)                              | Bass mit Filter-Sweep, kein Knacken beim Wiederholen                                       | ok       |                              |
| 2.4 | Preset **Arp**, Transport läuft, Akkord (z. B. C3 Es3 G3) halten                      | Muster aus 7 von 16 Schritten, steigt und fällt in C-Moll, läuft im Takt                 | ok       |                              |
| 2.5 | Preset **Pad**, Akkord halten, Töne wechseln                                          | breit, langsame Attacke (etwa 1 s), kein Knacken beim Wechsel der Akkorde                  | ok       |                              |
| 2.6 | **Pegel:** Alle fünf Presets nacheinander mit C3, Velocity 100                        | Du sagst: Welche sind zu laut, zu leise? Ziel: −18 LUFS je Preset (Hörtest 20.12.2026) |          | von Maxx nicht bewertet, wird gemessen (`sqn_factory_levels`, jetzt gegen −18 LUFS) |
| 2.7 | **Lautheit:** dasselbe. Der Arp ist laut Messung 13 LU leiser als Init (Spitze gleich) | Du sagst: Sollen die Ziele auch nach Lautheit gelten? (Vorschlag: nein)                    | ok       | nicht nach Lautheit (korrigiert im Hörtest 20.12.2026: −18 LUFS) |
| 2.8 | Spitze: Akkord mit 6 Tönen, Velocity 127, bei jedem Preset                                  | Pegelanzeige geht nie über 0 dBFS, die Clip-Lampe bleibt aus                              | ok       |                              |
| 2.9 | Klick auf die Clip-Lampe (falls sie leuchtet)                                                | Lampe geht aus                                                                             |          | sie leuchtet nicht           |

## 2. Noch von Hand: Live

Nur, was kein Test erreicht. Plugin als **VST3** (Live: Plug-ins, VST3). Das Testpatch für die Datei-Schritte liegt in `presets/test/heavy.sqnpatch`.

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 1.4 | Fenster ist 960×600. Größe ziehen bis ganz klein, dann wieder groß (neu prüfen, siehe Nachtrag oben) | beim Ziehen steht die Größe im Fenster; nicht kleiner als 800×500; wo der Inhalt nicht passt, scrollt er (kompaktes Layout), nichts überlappt; nach größer Ziehen, Schließen und Öffnen bleiben Zustand und Klang |  |  |
| 3.1–3.3 | Preset Init. Im Formelfeld des Osc-Slots alles löschen, `0.5 * sin(tau * ph) ^ 2` tippen (`^` ist eine Tottaste: Taste, dann Leertaste). Danach dasselbe mit eingeschalteter **Computertastatur als Klaviatur** (Live: `M`). Leertaste im Feld | alle Zeichen `^ ( ) .` kommen an, nach etwa einer halben Sekunde ändert sich der Klang; mit Klaviatur wird beim Tippen keine Note gespielt; Leertaste ist ein Leerzeichen, Live startet den Transport nicht |  |  |
| 3.4 | Cmd+C, Cmd+V, Cmd+A, Rechtsklick-Menü im Formelfeld | funktionieren |  |  |
| 3.5–3.7 | Tippfehler `0.5 * sin(tau * ph` (Klammer vergessen), dabei eine Note halten. Knopf „Hilfe“ an der Meldung lesen und schließen. Fehler beheben | alter Klang läuft weiter; roter Hinweis mit Fehler-ID (`SQN-P…`) und roter Unterstrich an der Stelle; Hilfe erscheint als Ebene im Plugin-Fenster (nicht dahinter), gerendert, lesbar („was, wo, was tun“); nach der Korrektur verschwindet die Meldung, neuer Klang |  |  |
| 3.8 | Cmd+Z und Umschalt+Cmd+Z im Formelfeld und daneben, dann die Knöpfe „Zurück“ und „Wieder“ | geht an die Patch-Historie, nicht an einen Text-Verlauf des Feldes; Live verschiebt dabei nichts im Arrangement |  |  |
| 4.3 | Mauszeiger über einen Funktionsnamen im Formelfeld, dann über Knöpfe und Regler | Tooltip mit einem Satz, deutsch (ist es nicht so: nok mit Notiz) |  |  |
| 5.7 | Doppelklick auf den Namen eines Reglers, „Cutoff“ eintippen; in Lives Gerät „Konfigurieren“ ansehen; Automation aufnehmen und danach umbenennen; leeren Namen eingeben | Name ändert sich im Plugin **und** in Lives Parameterliste; die aufgenommene Automation läuft weiter; leerer Name geht zurück auf „k1“ |  |  |
| 6.1–6.2 | Preset-Menü, „Patch aus Datei laden …“, `presets/test/heavy.sqnpatch`. Akkord mit 10 Tönen halten | lädt, gelbe Meldung (`SQN-P034`: höchstens 8 Stimmen); es klingen höchstens 8, der älteste verschwindet weich; keine Aussetzer, Live zeigt keine Überlastung |  |  |
| 9.1–9.4 | Preset Bass, `k2` auf einen krummen Wert, Formel ändern. „Patch in Datei speichern …“ als `test.sqnpatch`. Preset Kick wählen, „Patch aus Datei laden …“ `test.sqnpatch`, dann Zurück. Datei im Texteditor kaputtmachen (z. B. `{` löschen) und laden | Datei ist lesbarer Text; geladen klingt es wie vor dem Speichern (Formeln, Reglerwerte); Zurück bringt Kick; kaputte Datei: verständliche Meldung (`SQN-F…`), aktuelles Patch bleibt, kein Absturz |  |  |
| 7.1–7.4, 10.9 | Preset Bass, Tab „Klang“. **Mono**, Töne überlappend; **Legato** mit Gleiten 0.2 s und mit 0; zurück auf **Poly**. Filterart Hochpass und Bandpass | Mono: ein Ton, jeder Anschlag startet die Hüllkurve neu; Legato: Töne gleiten (bzw. springen bei 0), Hüllkurve startet nicht neu; Poly: Akkorde gehen; Filterarten klingen anders, kein Knacken beim Umschalten |  |  |
| 7.5–7.7 | Pitch-Bend-Rad bis zum Anschlag bei Bereich 2, 12 und 24; Stimmen-Anzahl auf 1, dann 32, mit Akkord | ± 2, ± 12, ± 24 Halbtöne, weiche Bewegung, kein Treppen; Stimmenzahl passt hörbar |  |  |
| 7.8 | Preset Pad, Unison 4, Breite 0.8, mit Kopfhörern | im Stereobild breit, tiefe Töne unter etwa 120 Hz bleiben mittig |  |  |
| 8.1–8.4, 8.7 | Preset Arp, Transport läuft, Note C3 halten. Skala „Dur“, Grundton D, „Pentatonik“; dann einen Akkord halten | Muster in C-Moll; wechselt hörbar mit Skala und Grundton; Akkord: jede Note spielt dasselbe Muster, Tonhöhen verschoben |  |  |
| 8.5, 8.6 | Transport stoppen, Note halten; Tempo ändern | Muster läuft mit dem internen Beat-Zähler weiter (Tempo des letzten Stands, sonst 120) und folgt dem Tempo |  |  |
| 9.6 | Zwei Instanzen mit verschiedenen Presets in einem Set | beide klingen wie gewählt, nicht vertauscht |  |  |
| 9.5 (optional) | Live-Set speichern, Live beenden, Set öffnen. **Nicht nötig, wenn `python3 tools/live-test/run.py --save-reopen` gelaufen ist** (dort ohne Umbenennung und Automation; mit Schritt 5.7 hier: Name „Cutoff“ und Automation noch da) | Klang, Formeln, Reglerwerte, Macros, Modus wie vorher |  |  |
| 11.2 | **AU in Live**, nur das, was das Skript nicht sieht: 3.1 und 3.5 mit dem AU wiederholen | wie VST3 |  |  |

## 3. Hörtest

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 10.x | `cmake --build build/product --target hoermappe`, `build/hoermappe/index.html` öffnen (etwa 15 Minuten, Kopfhörer oder gute Monitore, mäßig laut). Aliasing 4× und 8×, Filter von Bass und Pad, Arp-Varianten, Stimmenklau. Am Ende **„Ergebnis kopieren“** und hier unten einfügen | Deine Entscheidungen: Aliasing-Grenzwert und Standard-Oversampling (10.5), Filterwerte (10.6, 10.7), Arp (10.8) | ok | Ergebnis siehe `docs/PLAN-phase1.md` (Entscheidungen 18–21) |

2.7 wurde im Hörtest am 20.12.2026 korrigiert: **gleiche Lautheit, −18 LUFS** für alle Werks-Presets (Entscheidung 18 in `docs/PLAN-phase1.md`). 2.6 wird gegen dieses Ziel gemessen (`sqn_factory_levels`).

Ergebnis der Hörmappe (eingefügt):

```
## Hörmappe Phase 1: Ergebnis

- Pegel: Reihe 2 (gleiche Lautheit), −18 LUFS
- Aliasing: 4× reicht (schlechtester Fall tanh 27: 4× −49,3 dB, 8× −64,7 dB)
- Bass: A (aktuell), Pad: A (aktuell), Arp: A (aktuell behalten)
- Knackser: ok, nichts gehört
```

## 4. Logic (AU), am Ende der Phase

Nur der AU. Neues Projekt, Software-Instrument-Spur, „Sine Qua Non“ aus den Audio Units (Hersteller „Klirrwerk“ / „Klrw“, falls Logic den Hersteller anzeigt).

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 12.13 | Logic, Einstellungen, Plug-in-Verwaltung, „Plug-ins überprüfen“ | „Sine Qua Non“ besteht („Gültig“) |  |  |
| 12.1 | Plugin laden, Note spielen | Preset Init, sofort Ton |  |  |
| 12.4, 12.6 | Formel mit `^ ( ) .` auf der deutschen Tastatur tippen; Cmd+Z im Formelfeld | alles kommt an, Logic fängt keine Taste ab (Leertaste, Buchstaben als Klaviatur); Cmd+Z geht an die Patch-Historie |  |  |
| 12.7 | Parameterliste und Automation: In Logics Automationsliste die Parameter ansehen, dann Regler im Plugin ziehen, Automation aufnehmen (Modus „Latch“), abspielen | Reihenfolge wie in Live: **Macros m1–m8 zuerst, dann feste Regler, dann der Pool k1–k64** (seit der AU-Korrektur in PR #46; vorher standen k1…k9 vor den Macros); Kurve stimmt |  |  |
| 12.11 | Projekt speichern, schließen, öffnen | Klang und Regler wie vorher |  |  |

## Gesamtergebnis

|                  | Live (VST3) | Live (AU) | Logic (AU) |
| ---------------- | ----------- | --------- | ---------- |
| alle Schritte ok |             |           |            |
| nok-Schritte     |             |           |            |

Entscheidungen aus der Hörprobe (bitte ausfüllen, ich trage sie in `docs/PLAN-phase1.md` und `docs/messwerte-phase1.md` ein):

- Pegelziele (2.6, 2.7): gleiche Lautheit, −18 LUFS (Hörtest 20.12.2026)
- Aliasing-Grenzwert und Standard-Oversampling (10.5): 4× reicht, kein 60-dB-Ziel
- Bass-/Pad-Filterwerte (10.6, 10.7): Bass A, Pad A (aktuell)
- Arp (10.8): A (aktuell)
- Knackser: ok
