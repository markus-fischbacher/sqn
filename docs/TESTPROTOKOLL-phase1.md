# Testprotokoll Phase 1: Sine Qua Non – Formel-Synthesizer

Stand: 20.12.2026. Das ist Paket 12 aus `docs/PLAN-phase1.md`: Deine Hörprobe und der Host-Test. Zuerst **Ableton Live** (VST3 und AU), danach **Logic Pro** (AU), denn Logic kommt am Ende der Phase dazu. Erst wenn beides durch ist, gilt das Gate von Phase 1 als bestanden.
Apple Silicon, kein Windows. Dauer: etwa 90 Minuten (Live 60, Logic 30).

Trage das Ergebnis in die Spalte „Ergebnis“ ein (`ok` oder `nok`), Auffälligkeiten in „Notiz“. Bei `nok` bitte Schritt, Host (Live/Logic, VST3/AU) und was Du gehört oder gesehen hast notieren.
Hörschritte (Pegel, Klang) haben kein „richtig“ im Vorhinein: Dort entscheidest Du, und Deine Entscheidung steht in der Notiz. Sie ersetzt die „vorläufig“-Werte im Plan.

## 0. Vorbereitung

### Bauen (im Repo-Ordner)

```sh
cmake -S . -B build/product -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/product
ctest --test-dir build/product --output-on-failure
```

Der erste Lauf lädt JUCE und dauert einige Minuten. `ctest` muss mit „100% tests passed“ enden.

### Installieren (der Build kopiert nichts selbst)

```sh
OUT=build/product/src/plugin/sqn_plugin_artefacts/Release
mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
cp -R "$OUT/VST3/Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/VST3/
cp -R "$OUT/AU/Sine Qua Non.component" ~/Library/Audio/Plug-Ins/Components/
killall -9 AudioComponentRegistrar 2>/dev/null; true
auval -v aumu Sqn1 Klrw
```

`auval` muss am Ende `AU VALIDATION SUCCEEDED` melden. Die Standalone-App liegt unter `$OUT/Standalone/Sine Qua Non.app` und braucht keine Installation.

### Deinstallieren (nach den Tests)

```sh
rm -rf ~/Library/Audio/Plug-Ins/VST3/"Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/Components/"Sine Qua Non.component"
killall -9 AudioComponentRegistrar 2>/dev/null; true
```

### Live vorbereiten

1. Live, Einstellungen, Plug-ins: VST3 und Audio Units einschalten, **VST3-Benutzerordner** (`~/Library/Audio/Plug-Ins/VST3`) einschalten, neu scannen. Steht das VST3 in `~/Library/Preferences/Ableton/Live <Version>/PluginScanner.txt` als „not a plugin“, ist meist die Signatur kaputt: `codesign --verify --deep --strict "<Pfad>"`.
2. Das Testpatch liegt in `presets/test/heavy.sqnpatch` (für Schritt 11). Die Werks-Presets sind im Plugin eingebaut.

## 1. Live: Laden und sofort Ton

| Nr  | Schritt                                                          | Erwartet                                                                            | Ergebnis | Notiz                                                                                                                                                 |
| --- | ---------------------------------------------------------------- | ----------------------------------------------------------------------------------- | -------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1.1 | Scan, kein Meldungsfenster                                       | Plugin „Sine Qua Non“ taucht unter VST3 und unter Audio Units auf                 | ok       |                                                                                                                                                       |
| 1.2 | Neue MIDI-Spur, „Sine Qua Non“ als **VST3** daraufziehen | Fenster öffnet, Titel „Sine Qua Non“ mit „Formel-Synthesizer“, Preset „Init“ | ok       |                                                                                                                                                       |
| 1.3 | Sofort eine Note spielen, ohne etwas einzustellen                | Du hörst einen Sinus mit leiser zweiter Harmonischer, ohne Knacken                 | ok       |                                                                                                                                                       |
| 1.4 | Fenster ist 960×600, Größe ziehen bis klein                   | nicht kleiner als 800×500, nichts abgeschnitten, nichts überlappt                 | ?        | wenn ich es auf das mininum verkleinere, verschwinden controls. ich kann nicht erkennen, welche größe das fenster hat, wenn ich die größe ändere |
| 1.5 | Fenster wieder größer ziehen, schließen, öffnen              | Zustand bleibt, Klang bleibt                                                        | ok       |                                                                                                                                                       |

## 2. Werks-Presets und Pegel

Spiele jeweils C3 (Velocity etwa 100) und danach eine kurze Melodie und einen Akkord. Pegelanzeige beobachten.

| Nr  | Schritt                                                                                      | Erwartet                                                                                   | Ergebnis | Notiz                        |
| --- | -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------ | -------- | ---------------------------- |
| 2.1 | Preset **Init**                                                                        | wie 1.3                                                                                    | ok       |                              |
| 2.2 | Preset **Kick** (Note C1 bis C2, kurz)                                                 | kurze Kick mit Tonhöhen-Absenkung, kein Knacken am Ende                                   | ok       |                              |
| 2.3 | Preset **Bass** (C1 bis C2, Töne halten und wiederholen)                              | Bass mit Filter-Sweep, kein Knacken beim Wiederholen                                       | ok       |                              |
| 2.4 | Preset **Arp**, Transport läuft, Akkord (z. B. C3 Es3 G3) halten                      | Muster aus 7 von 16 Schritten, steigt und fällt in C-Moll, läuft im Takt                 | ok       |                              |
| 2.5 | Preset **Pad**, Akkord halten, Töne wechseln                                          | breit, langsame Attacke (etwa 1 s), kein Knacken beim Wechsel der Akkorde                  | ok       |                              |
| 2.6 | **Pegel:** Alle fünf Presets nacheinander mit C3, Velocity 100                        | Du sagst: Welche sind zu laut, zu leise? Vorläufiges Ziel: Spitze −6 dBFS, Kick −3 dBFS | ok       | Entscheidung 1 im Phasenplan |
| 2.7 | **Lautheit:** dasselbe. Der Arp ist laut Messung 13 LU leiser als Init (Spitze gleich) | Du sagst: Sollen die Ziele auch nach Lautheit gelten? (Vorschlag: nein)                    | ok       | nicht nach Lautheit          |
| 2.8 | Spitze: Akkord mit 6 Tönen, Velocity 127, bei jedem Preset                                  | Pegelanzeige geht nie über 0 dBFS, die Clip-Lampe bleibt aus                              | ok       |                              |
| 2.9 | Klick auf die Clip-Lampe (falls sie leuchtet)                                                | Lampe geht aus                                                                             |          | sie leuchtet nicht           |

## 3. Formeln tippen (deutsche Tastatur)

| Nr  | Schritt                                                                                                                                        | Erwartet                                                                                                                                                                | Ergebnis | Notiz |
| --- | ---------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------- | ----- |
| 3.1 | Preset Init. Im Formelfeld des Osc-Slots alles löschen und `0.5 * sin(tau * ph) ^ 2` tippen. `^` ist eine Tottaste: Taste, dann Leertaste | alle Zeichen `^ ( ) .` kommen an, nach etwa einer halben Sekunde ändert sich der Klang                                                                               |          |       |
| 3.2 | dasselbe mit eingeschalteter **Computertastatur als Klaviatur** (Live: Taste `M`)                                                      | alle Zeichen kommen an, keine Note wird beim Tippen gespielt                                                                                                            |          |       |
| 3.3 | Leertaste im Feld                                                                                                                              | Leerzeichen, Live startet den Transport nicht                                                                                                                           |          |       |
| 3.4 | Cmd+C, Cmd+V, Cmd+A, Rechtsklick-Menü                                                                                                         | funktionieren                                                                                                                                                           |          |       |
| 3.5 | **Tippfehler:** `0.5 * sin(tau * ph` (Klammer vergessen), währenddessen eine Note halten                                              | der letzte Klang läuft weiter, am Slot erscheint ein roter Hinweis mit Fehler-ID (`SQN-P…`), roter Unterstrich an der Stelle, Text sagt, dass der alte Klang bleibt |          |       |
| 3.6 | Knopf „Hilfe“ an der Meldung                                                                                                                 | Hilfefenster mit Erklärung („was, wo, was tun“), Du kannst es lesen und schließen                                                                                   |          |       |
| 3.7 | Fehler beheben                                                                                                                                 | Meldung verschwindet, neuer Klang                                                                                                                                       |          |       |
| 3.8 | Cmd+Z / Umschalt+Cmd+Z im Formelfeld und daneben                                                                                               | geht an die Patch-Historie (Schritt für Schritt zurück und wieder vor), nicht an einen Text-Verlauf des Feldes. Live verschiebt dabei nichts im Arrangement           |          |       |
| 3.9 | Knöpfe „Zurück“ und „Wieder“ in der Kopfzeile                                                                                            | dasselbe wie 3.8                                                                                                                                                        |          |       |

## 4. Referenz und Tooltips

| Nr  | Schritt                                       | Erwartet                                                                    | Ergebnis | Notiz |
| --- | --------------------------------------------- | --------------------------------------------------------------------------- | -------- | ----- |
| 4.1 | Knopf „Referenz“                            | Menü mit allen Funktionen, Eingängen, Konstanten, gruppiert, mit Kurztext |          |       |
| 4.2 | Eintrag z. B. `clamp` wählen               | Hilfefenster mit Beispiel, Einheit, Bereich                                 |          |       |
| 4.3 | Mauszeiger über Funktionsnamen im Formelfeld | Tooltip mit einem Satz (falls es hier keinen gibt: nok mit Notiz)           |          |       |
| 4.4 | Tooltips an den Knöpfen und Reglern          | sind da, deutsch (Systemsprache)                                            |          |       |

## 5. Regler, Macros, Automation (Live)

Befunde aus dem Host-Test: Live zeigt Parameter erst, wenn sie bei „Konfigurieren“ bewegt wurden.

| Nr  | Schritt                                                                                        | Erwartet                                                                                                     | Ergebnis | Notiz |
| --- | ---------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------ | -------- | ----- |
| 5.1 | Preset Bass. Tab „Regler“                                                                    | nur die benutzten Regler (k1–k4) mit Namen, Wert, Bereich                                                   |          |       |
| 5.2 | Regler im Plugin ziehen, während eine Note klingt                                             | Klang folgt ohne Knacken                                                                                     |          |       |
| 5.3 | Tab „Klang“: Macros M1–M8 bewegen                                                           | Wert ändert sich in der Anzeige (Macros wirken nur, wenn eine Formel `m1` usw. liest)                     |          |       |
| 5.4 | In einer Formel `m1` verwenden (z. B. Filter-Slot `20 + 60 * m1`), M1 bewegen              | Klang ändert sich hörbar                                                                                   |          |       |
| 5.5 | In Live im Gerät „Konfigurieren“ einschalten, dann Macro M1 und Regler k1 im Plugin bewegen | Parameter erscheinen in Lives Liste. Reihenfolge: Macros, feste Regler, dann der Pool                        |          |       |
| 5.6 | Automation aufnehmen: Aufnahme-Knopf an, Regler ziehen, stoppen, abspielen                     | Kurve stimmt, der Regler im Plugin folgt                                                                     |          |       |
| 5.7 | Doppelklick auf den Namen eines Reglers, „Cutoff“ eintippen                                  | Name ändert sich im Plugin **und** in Lives Parameterliste; die aufgenommene Automation läuft weiter |          |       |
| 5.8 | Leeren Namen eingeben                                                                          | Name geht zurück auf „k1“                                                                                 |          |       |
| 5.9 | Live-Set speichern, Live beenden, Set öffnen                                                  | Name „Cutoff“ und Automation sind noch da                                                                  |          |       |

## 6. Kostenregel (schweres Patch)

| Nr  | Schritt                                                                                        | Erwartet                                                                                                                          | Ergebnis | Notiz |
| --- | ---------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- | -------- | ----- |
| 6.1 | Preset-Menü, „Patch aus Datei laden …“, `presets/test/heavy.sqnpatch`                    | lädt, gelbe Meldung rechts unten: „Dein Patch ist rechenintensiv: SQN spielt höchstens 8 Stimmen gleichzeitig“ (`SQN-P034`) |          |       |
| 6.2 | Akkord mit 10 Tönen halten                                                                    | es klingen höchstens 8, der älteste verschwindet weich (kein Knacken), keine Aussetzer, Live zeigt keine Überlastung           |          |       |
| 6.3 | Wieder auf Init wechseln                                                                       | gelbe Meldung verschwindet                                                                                                        |          |       |
| 6.4 | Formel so lange aufblasen (Shaper mit sehr vielen `pow`), bis ein einzelner Ton zu teuer ist | Slot wird abgelehnt (`SQN-P033`), alter Klang bleibt                                                                            |          |       |

## 7. Mono, Legato, Glide, Pitch-Bend

Tab „Klang“.

| Nr  | Schritt                                                                                             | Erwartet                                                          | Ergebnis | Notiz |
| --- | --------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------- | -------- | ----- |
| 7.1 | Preset Bass, Stimmen-Modus **Mono**, Töne überlappend spielen                               | immer nur ein Ton, jeder neue Anschlag startet die Hüllkurve neu |          |       |
| 7.2 | Modus **Legato**, Gleiten 0.2 s, überlappend spielen                                         | Töne gleiten ineinander, Hüllkurve startet **nicht** neu  |          |       |
| 7.3 | Legato, Gleiten 0                                                                                   | Töne springen ohne Gleiten, aber ohne neuen Anschlag             |          |       |
| 7.4 | Modus **Poly** zurück                                                                        | Akkorde gehen wieder                                              |          |       |
| 7.5 | Pitch-Bend-Rad bis zum Anschlag, Bereich 2                                                          | ± 2 Halbtöne, weiche Bewegung, kein Treppen                     |          |       |
| 7.6 | Bereich auf 12 und 24 stellen, wieder Anschlag                                                      | ± 12 bzw. ± 24 Halbtöne                                        |          |       |
| 7.7 | Stimmen-Anzahl auf 1, dann 32, mit Akkord                                                           | passt hörbar                                                     |          |       |
| 7.8 | Unison 4, Breite 0.8, Preset Pad: im Stereobild breit, tiefe Töne unter etwa 120 Hz bleiben mittig | Du hörst es mit Kopfhörern                                      |          |       |

## 8. Note-Index (Arp) mit Skalenwechsel

| Nr  | Schritt                                      | Erwartet                                                                                 | Ergebnis | Notiz |
| --- | -------------------------------------------- | ---------------------------------------------------------------------------------------- | -------- | ----- |
| 8.1 | Preset Arp, Transport läuft, Note C3 halten | Muster in C-Moll                                                                         |          |       |
| 8.2 | Skala „Dur“ (Grundton C)                   | gleiches Muster, aber in C-Dur                                                           |          |       |
| 8.3 | Grundton D                                   | Muster in D                                                                              |          |       |
| 8.4 | Skala „Pentatonik“                         | nur Pentatonik-Töne                                                                     |          |       |
| 8.5 | Transport stoppen, Note halten               | Muster läuft mit dem internen Beat-Zähler weiter (Tempo des letzten Stands, sonst 120) |          |       |
| 8.6 | Tempo ändern                                | Muster folgt                                                                             |          |       |
| 8.7 | Akkord halten                                | jede Note spielt dasselbe Muster, Tonhöhen verschoben                                   |          |       |

## 9. Speichern und Laden

| Nr  | Schritt                                                                                                           | Erwartet                                                                                | Ergebnis | Notiz |
| --- | ----------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------- | -------- | ----- |
| 9.1 | Preset Bass, `k2` auf einen krummen Wert, Formel ändern. „Patch in Datei speichern …“ als `test.sqnpatch` | Datei liegt da (lesbarer Text)                                                          |          |       |
| 9.2 | Preset Kick wählen, dann „Patch aus Datei laden …“ `test.sqnpatch`                                          | gleicher Klang wie vor dem Speichern, gleiche Formeln, gleiche Reglerwerte              |          |       |
| 9.3 | Zurück (Rückgängig)                                                                                            | Kick ist wieder da (das Laden ist rückgängig machbar)                                 |          |       |
| 9.4 | Datei im Texteditor kaputtmachen (z. B. `{` löschen), laden                                                    | verständliche Meldung (`SQN-F…`), aktuelles Patch bleibt unverändert, kein Absturz |          |       |
| 9.5 | **Live-Set speichern, Live beenden, neu starten, Set öffnen**                                              | Klang, Formeln, Reglerwerte, Macros, Modus wie vorher                                   |          |       |
| 9.6 | Set mit zwei Instanzen verschiedener Presets speichern und laden                                                  | beide wie vorher, nicht vertauscht                                                      |          |       |

## 10. Hören: Aliasing und Filter

Diese Schritte sind Deine Entscheidung (Aliasing-Grenzwert, Filterwerte). Kopfhörer oder gute Monitore, mäßig laut.

Messwerte: Bei verzerrendem Shaper (`tanh(27·x)`) liegt der schlechteste Alias bei 4× **−48 dB** (Grundton 10 kHz), bei 8× **−60,8 dB**. Vorschlag war 60 dB für 8×. Hörst Du es?

| Nr   | Schritt                                                                                         | Erwartet                                                                                                                              | Ergebnis | Notiz                 |
| ---- | ----------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------- | -------- | --------------------- |
| 10.1 | Preset Init. Shaper-Slot hinzufügen: `tanh(27 * x) / tanh(27)`, Überabtastung **4×** | stark verzerrter Klang                                                                                                                |          |                       |
| 10.2 | Hohe Melodie spielen (etwa C6 bis C8 und höher)                                                | Hörst Du **fremde, unmusikalische Töne** (Aliasing, klingt wie Glasklirren oder „Zwitschern“, das nicht zur Melodie passt)? |          | Notiz: ab welchem Ton |
| 10.3 | Dasselbe mit Überabtastung **8×**                                                       | weniger oder kein Zwitschern                                                                                                          |          |                       |
| 10.4 | Dasselbe mit **2×** und mit **Automatisch**                                        | zum Vergleich                                                                                                                         |          |                       |
| 10.5 | Entscheidung                                                                                    | Reicht 4× als Standard? Ist 8× „sauber genug“? (ja/nein, ggf. Grenzwert ändern)                                                  |          |                       |
| 10.6 | Preset Bass: Filter (Sweep k2, Geschwindigkeit k3, Velocity k4, Resonanz)                       | klingt gut? Werte, die Du lieber hättest, in die Notiz                                                                               |          |                       |
| 10.7 | Preset Pad: Filter (Mitte k1, Tiefe k2, Rate k3, Resonanz), Unison, Attacke                     | klingt gut? Werte in die Notiz                                                                                                        |          |                       |
| 10.8 | Preset Arp: Klangfarbe, Rhythmus (7 auf 16), Skala                                              | gefällt? Änderungswünsche in die Notiz                                                                                             |          |                       |
| 10.9 | Filterart Hochpass und Bandpass                                                                 | filtert hörbar anders, kein Knacken beim Umschalten                                                                                  |          |                       |

## 11. AU in Live

| Nr   | Schritt                                                   | Erwartet                       | Ergebnis | Notiz |
| ---- | --------------------------------------------------------- | ------------------------------ | -------- | ----- |
| 11.1 | Neue Spur, „Sine Qua Non“ aus den **Audio Units** | lädt, Preset Init, sofort Ton |          |       |
| 11.2 | Wiederholen: 3.1, 3.5, 5.5 bis 5.7, 9.5                   | wie VST3                       |          |       |

## 12. Logic Pro (AU, am Ende)

Nur der AU. Neues Projekt, Software-Instrument-Spur, „Sine Qua Non“ aus den Audio Units (Hersteller „Klirrwerk“ / „Klrw“, falls Logic den Hersteller anzeigt).

| Nr    | Schritt                                                                                         | Erwartet                                                                                        | Ergebnis | Notiz |
| ----- | ----------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- | -------- | ----- |
| 12.1  | Plugin laden, Note spielen                                                                      | Preset Init, sofort Ton                                                                         |          |       |
| 12.2  | Fenster verkleinern auf Minimum                                                                 | 800×500, nichts abgeschnitten                                                                  |          |       |
| 12.3  | Alle fünf Presets durchschalten und spielen                                                    | klingen wie in Live                                                                             |          |       |
| 12.4  | Formel mit `^ ( ) .` auf der deutschen Tastatur tippen                                        | alles kommt an, Logic fängt keine Taste ab (Logic-Tasten: Leertaste, Buchstaben als Klaviatur) |          |       |
| 12.5  | Tippfehler in der Formel                                                                        | alter Klang bleibt, Meldung mit Hilfe                                                           |          |       |
| 12.6  | Cmd+Z im Formelfeld                                                                             | geht an die Patch-Historie                                                                      |          |       |
| 12.7  | Regler im Plugin ziehen, Automation in Logic aufnehmen (Automation-Modus „Latch“), abspielen  | Kurve stimmt                                                                                    |          |       |
| 12.8  | Regler umbenennen                                                                               | neuer Name in Logics Automationsliste (kann erst nach Neuladen kommen, dann notieren)           |          |       |
| 12.9  | Heavy-Patch laden                                                                               | gelbe Meldung, keine Aussetzer                                                                  |          |       |
| 12.10 | Arp mit laufendem Transport und Tempowechsel                                                    | Muster im Takt                                                                                  |          |       |
| 12.11 | Projekt speichern, schließen, öffnen                                                          | Klang und Regler wie vorher                                                                     |          |       |
| 12.12 | Bounce (Offline) eines Arp-Abschnitts und Echtzeit-Aufnahme desselben                           | beide klingen gleich                                                                            |          |       |
| 12.13 | Logic: Plugin-Validierung (Logic, Einstellungen, Plug-in-Verwaltung, „Plug-ins überprüfen“) | „Sine Qua Non“ besteht („Gültig“)                                                          |          |       |

## Gesamtergebnis

|                  | Live (VST3) | Live (AU) | Logic (AU) |
| ---------------- | ----------- | --------- | ---------- |
| alle Schritte ok |             |           |            |
| nok-Schritte     |             |           |            |

Entscheidungen aus der Hörprobe (bitte ausfüllen, ich trage sie in `docs/PLAN-phase1.md` und `docs/messwerte-phase1.md` ein):

- Pegelziele (2.6, 2.7):
- Aliasing-Grenzwert und Standard-Oversampling (10.5):
- Bass-/Pad-Filterwerte (10.6, 10.7):
- Arp (10.8):
