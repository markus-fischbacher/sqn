# SQN – Plan Testautomatik

21.12.2026 · Status: **freigegeben von Maxx (21.12.2026)**, Punkt 5 (Bedienungshilfen) zurückgestellt. Pakete 1 und 2 werden zuerst gebaut.

**Stand 29.12.2026:** Pakete 1 bis 4 sind gebaut (Abschnitte 7 bis 10), Paket 5 (Testmodus der Standalone-App) und Paket 6 (Sonde) nicht. Die Zahlen unten gelten für ihr jeweiliges Datum; die Galerie hat heute 220 Vergleichsbilder (`tests/golden/`).

Auslöser (Maxx, 21.12.2026): „Tests abgeschlossen. Das ist ein recht großer Aufwand. Das müssen wir so bald als möglich automatisieren.“ Das Handprotokoll von Phase 2 hat 126 Zeilen, dazu kommen die Handzeilen aus Phase 1. Ziel: Du machst nur noch, was Ohren, Geschmack oder echte Hardware verlangt. Alles andere läuft per Knopfdruck und trägt sein Ergebnis selbst ins Protokoll ein.

Grundlage: `docs/TESTPROTOKOLL-phase2.md` (Stand mit Deinen Ergebnissen vom 21.12.2026: 124 ok, 2 nok; liegt auf dem Zweig `docs/protocol-phase2-results`), `docs/TESTPROTOKOLL-phase1.md`, `src/plugin/ui_tests.cpp`, `src/plugin/host_test.cpp`, die Kerntests in `core/tests/`, `src/app_logic/app_logic_tests.cpp`, `tools/live-test/` (Live-Fernsteuerung), `tools/protocol/` (Testfenster).

## 0. Das Wichtigste vorweg

- **Die meisten Zeilen sind schon automatisiert, Du siehst es nur nicht.** Von 149 Zeilen (126 aus Phase 2, 23 gebündelte Zeilen aus Phase 1) decken bestehende Tests 92 ab (62 %). Es fehlt die Verbindung: Kein Test weiß, zu welcher Protokollzeile er gehört. Darum musstest Du alles noch einmal von Hand durchklicken. Das ist der größte Hebel (Paket 1).
- **Ehrlichkeit zur Einstufung:** Ich habe für jede Zeile den passenden Testabschnitt in `ui_tests.cpp` (Kommentar „---- …“), den Kerntest oder die Host-Prüfung gesucht und gelesen, wofür er da ist. Ich habe **nicht** jede einzelne `CHECK`-Zeile gegen den Erwartet-Text gehalten. Klasse A heißt deshalb „der Test ist da und deckt das Thema ab“. Ob er jede Behauptung der Zeile abdeckt, zeigt erst Paket 1: Dort bekommt jede Behauptung eine Zeilen-Kennung im Test, und was keine bekommt, fällt sofort auf.
- **Zwei nok-Zeilen zeigen die Lücke:** 1.2 (Leuchten lässt sich von „Schwach“ nicht zurück auf „Voll“ stellen) ist ein echter Fehler, den `themeTests` nicht fand, weil er nur „Voll“ und „Aus“ je für sich prüft, nie die Reihenfolge Voll → Schwach → Voll. 3.4 („Automation ruht“ ist nirgends zu sehen) ist keine Testlücke, sondern eine offene Spezifikationsfrage (siehe Abschnitt 3).
- **Zwei Arten von Handtests.** (1) Erstbeurteilung („klingt der Hall gut?“, „ist der Text verständlich?“): Das machst Du einmal, wenn etwas neu ist. (2) Regression („geht das nach der Änderung immer noch?“): Das soll nie wieder von Hand laufen. Fast alles, was Du gerade durchgeklickt hast, war Regression.

## 1. Die Klassen

| Klasse | Bedeutung |
| --- | --- |
| **A** | Schon durch einen automatischen Test abgedeckt (Test und Art der Abdeckung stehen dabei). |
| **B** | Mit vorhandenen Werkzeugen machbar, der Test fehlt nur: Test im Editor-Prozess (`sqn_ui_tests`), Render mit Messung (Kern, `measure`), Host-Test, Live über `run.py` und `SQN_Test`. |
| **C** | Braucht ein neues Werkzeug (steht dabei, welches). |
| **D** | Bleibt von Hand (Grund steht dabei). |

Regel für eine Zeile mit mehreren Behauptungen: Sie ist nur A, B oder C, wenn **alles** davon automatisch geht. Sonst D, und die automatisierbaren Teile stehen in der Spalte „Wie“.

### Zählung

(Stand nach Paket 4, 22.12.2026: 5 Zeilen von C auf A (8.13, 9.14, 9.15, 10.7, 10.19), jede gilt erst, wenn Du die Bilder der Galerie einmal beurteilt hast (Abschnitt 10); vorher 116/1/7/25. Stand nach Paket 3, 22.12.2026: 5 Zeilen von B/C auf A (3.4, 3.7, 7.9, 7.11, P1 5.7), 3 von B auf D (7.8, 7.10, 11.7), Abschnitt 9; vorher 111/8/8/22. Stand nach Paket 2, 22.12.2026: 22 Zeilen von B auf A (Abschnitt 8); vor Paket 2 waren es 87/32/8/22. Stand nach Paket 1, 22.12.2026: Beim Zuordnen habe ich die Behauptungen der Zeilen gegen die `CHECK`-Zeilen gehalten. 10 Zeilen sind von A auf B gefallen, 5 von B/C auf A gestiegen (davon 1.2 durch den Fix-PR #104); Begründung je Zeile in Abschnitt 2, Gesamtbild in Abschnitt 7. Vorher: 83/23/8/12 und 92/26/9/22.)

| | A | B | C | D | Summe |
| --- | --- | --- | --- | --- | --- |
| Phase 2 | 109 | 0 | 2 | 15 | 126 |
| Phase 1 (nur die noch von Hand gebliebenen, gebündelte Zeilen) | 12 | 1 | 0 | 10 | 23 |
| **Zusammen** | **121 (81 %)** | **1 (1 %)** | **2 (1 %)** | **25 (17 %)** | **149** |

Die 14 Phase-1-Zeilen aus Abschnitt 1 und „Kurz vorweg“ des Protokolls (Laden, Ton, Pegel, Zustand speichern) sind schon A (`run.py`, `sqn_host_tests`, `sqn_factory_levels`) und stehen hier nicht noch einmal.

## 2. Tabelle Phase 2 (alle 126 Zeilen)

Kurzformen für Tests: **UI** = `sqn_ui_tests_de` und `_en` (Editor im Prozess, simulierte Klicks und Tasten; Abschnitt = Kommentar „---- …“ in `ui_tests.cpp`), **Host** = `sqn_host_tests` (VST3 und AU wie von einer DAW geladen), **Kern** = die Kerntests in `core/tests/`, **App** = `sqn_app_logic_tests`, **Live** = `tools/live-test/run.py` mit dem Remote Script `SQN_Test`. Die Zeilennummern 10.10 gibt es zweimal (alte Handzeile und Nachtrag); ich nenne sie 10.10a und 10.10b (siehe Paket 1, dort bekommen alle Zeilen eindeutige Kennungen).

### 1 Themes und Leuchten

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 1.1 | Theme wechseln, alles ändert sich | A | UI `themeTests`: `checkAllColoursFromTheme` geht alle Komponenten durch und verlangt Theme-Farben; läuft für alle drei Themes |
| 1.2 | Leuchten Aus/Schwach/Voll **(nok)** | A | UI: Menüfolge Voll → Schwach → Voll → Aus → Voll im Editor durchklicken und die Einstellung prüfen. Der Fehler muss zuerst repariert werden (eigener Fix-PR) **Paket 1 (22.12.): Der Fix und der Test „the way back up“ (PR #104) sind auf main; `themeTests` geht Voll → Aus → Schwach → Voll in jedem Theme durch und prüft Einstellung, gespeicherten Wert, Haken im Menü und das gezeichnete Halo. Maxx' `nok` (Handtest) ist damit überholt, bleibt aber stehen: nur er ändert es.** |
| 1.3 | Wahl bleibt nach Neustart | A | UI `themeTests` (gewähltes Theme bleibt, neuer Editor startet damit); `UserSettings` für das Leuchten. **Paket 1 (22.12.): Das Theme nach Neustart prüft `themeTests`, das Leuchten nach Neustart wird nirgends geprüft (nur „gespeichert“). Test fehlt** **Paket 2: `persistenceTests` schließt den Editor, setzt den Speicher durcheinander, öffnet einen neuen und prüft für alle 3 Themes × 3 Leuchtstufen Einstellung, Haken im Menü und Stärke.** |

### 2 Sprache

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 2.1 | Deutsch/English/System | A | UI `languageTests`: Regeln (Wahl schlägt Systemsprache), jeder Text in beiden Sprachen, Platzhalter; `sqn_texts_generated`; Tooltips über `collectMissingTooltips` |
| 2.2 | Zweite Instanz übernimmt die Sprache | A | UI: zwei Editoren im selben Prozess, Sprache im ersten ändern, zweiter liest sie (die Einstellung ist global). **Paket 1: gibt es schon, `languageTests` öffnet zwei Editoren im selben Prozess und prüft beide** |

### 3 Einfach-Ansicht

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 3.1 | Regler an Macro binden | A | UI „macro binding“ (Rechtsklick-Menü, Undo, Dateirundlauf); Kern `commands_test` |
| 3.2 | Macro-Lernen | A | UI „macro binding“ (Lern-Modus) |
| 3.3 | Bereichsbalken, Hinweis gesteuerter Regler | A | UI „macro binding“ (Band, wirksamer Wert) und „a macro drives the knob“ bei den Kurven (Macro gewinnt, Griff abgeblendet, sagt warum) |
| 3.4 | Automation eines gebundenen Reglers ruht **(nok)** | A | UI (`SQN_COVERS` in `sqn_ui_tests`, Abschnitt Makro-Bindung): Hinweis sichtbar unter der Zeile, Meldung in der Statuszeile, höchstens alle 2 s, ungebundener Regler nie. **Paket 3:** dazu Live `run.py` (Zeile `P2-3.4`): K1 an M1 gebunden, K1 per Clip-Hüllkurve automatisiert, Aufnahme: Pegel folgt K1 **nicht** (Hälften gleich), und das Plugin meldet die ignorierte Bewegung (Dev-Postfach `state`) mindestens einmal und höchstens alle 2 s; dasselbe für „Reverb Mix“ an M2. Maxx' `nok` (der Hinweis stand ihm nicht sichtbar) bleibt stehen; die Entscheidung dazu ist umgesetzt |
| 3.5 | Vorlagenwahl beim leeren Start | A | UI „start choice“ (jede Wahl lädt einen Undo-Schritt und klingt; Esc/„behalten“) |
| 3.6 | Slot-Status, Fehler mit ID und Hilfe | A | UI „slot status marks“ (ok, wartend, Fehler, Warnung; Klick zeigt Meldung); `sqn_error_catalog_tests` |
| 3.7 | Morph-Regler und XY-Pad, Automation in Live | A | **Paket 3:** Live `run.py` (`P2-3.7`) mit Test-Patches `tools/live-test/patches/` (über das Dev-Postfach geladen): Hüllkurve auf Morph1, XY X und XY Y; der Parameter folgt, der Pegel steigt je Viertel um mehr als 3 bzw. 6 dB, kein Knacken (Knack-Verhältnis unter 40). Glättung und Gewichte: Kern `morph_tests` |
| 3.8 | Zurück/Wieder in der Kopfzeile | A | UI „header: undo and redo buttons“ |

### 4 Formeleditor

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 4.1 | Tab übernimmt, Fokus bleibt im Feld (Live) | D | Die Übernahme prüft UI „keys: … Tab and Enter insert“. Der Fokus **in Live** (Live darf die Taste nicht fangen) ist nur im echten Host sichtbar. Möglich später per Tastatursonde (Paket 6, Machbarkeit offen) |
| 4.2 | Enter übernimmt, kein Zeilenumbruch | A | UI „keys“ |
| 4.3 | Esc schließt die Liste, geht nicht an Live | D | Liste und Text: UI „keys“ (Esc schließt, Text bleibt). „Nicht an Live“ nur im Host, wie 4.1 |
| 4.4 | Argument-Hinweis bei `clamp(` | A | Kern `sqn_formula_assist_tests` („argument hint“), UI Paket-6-Abschnitt (aktuelles Argument hervorgehoben, zu viele Argumente: nichts) |
| 4.5 | Hinweis über Funktionsnamen | A | UI „hover help“ |
| 4.6 | Cmd-Klick öffnet Hilfeseite | A | UI „hover help … Cmd-click and F1 open the help page“ |
| 4.7 | F1 öffnet Hilfeseite | A | wie 4.6 |
| 4.8 | Tab „Funktionen“ | A | UI „the Funktionen panel“ (Suche, Rolle, Einfügen an der Cursor-Stelle) |
| 4.9 | Legende ein/aus | A | UI Legenden-Tests („hidden by default“, „show one“: Zeile wächst, nichts überlappt) |
| 4.10 | Legende folgt dem Rollenwechsel | A | UI „a role change rewrites the legend“ |
| 4.11 | Legende zeigt Slots davor | A | UI „every role lists exactly the inputs of the catalog“ (mit Namen, Rollen, „keine“ im ersten Slot) |
| 4.12 | Klick auf Namen fügt ein, ein Undo-Schritt | A | UI „a click on a name writes it into the formula“ |
| 4.13 | „Legenden immer zeigen“ | A | UI „the gear menu sets the default for all slots“ und „the stored default is read when the list is built“ |
| 4.14 | Legenden bei 800×500, Texte verständlich | A | Layout: UI „fits at both window sizes“. Die Verständlichkeit hast Du einmal beurteilt (Erstbeurteilung, gilt bis sich der Text ändert) |

### 5 Bedienung

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 5.1 | Mausrad über Auswahlbox ändert nichts | A | UI: `mouseWheelMove` auf eine `NoWheelComboBox` schicken, Auswahl unverändert, Wheel geht an den Eltern-Viewport. Es gibt bisher keinen Test dafür **Paket 2: `comboTests` schickt das Rad auf jede sichtbare Auswahlbox (Rad dort eingeschaltet): Auswahl und Patch bleiben, die Slot-Liste scrollt; eine normale Box ändert sich als Gegenprobe.** |
| 5.2 | Auswahlbox anklicken und wählen | A | UI, im selben Test **Paket 2: `comboTests`: die Liste öffnet sich, eine Zeile wählen ändert das Patch (ein Undo-Schritt), Undo stellt es her.** |

### 6 Standalone-App

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 6.1 | Erster Start, Tasten klingen | A | UI `appTests` („computer keyboard“, Klaviatur leuchtet) und „start choice“ |
| 6.2 | Kein Audio-/MIDI-Gerät | A | UI `appTests` „start without an audio device“ (Hinweis, Weg zu den Einstellungen) |
| 6.3 | Audio/MIDI-Wahl bleibt nach Neustart, Texte in Sprache | C | Standalone-Testmodus (Paket 4): App starten, Wahl setzen, beenden, neu starten, Einstellungsdatei lesen. Dialogtexte per Bild (Galerie) |
| 6.4 | Kopfhörer/Interface im Betrieb abziehen | D | Echte Hardware. Das Verhalten ohne Gerät deckt 6.2 ab |
| 6.5 | Keine Mikrofon-Abfrage | A | `tools/standalone_smoke.sh`: `Info.plist` ohne `NSMicrophoneUsageDescription`. **Paket 1: bleibt A, aber `tools/standalone_smoke.sh` ist ein Skript außerhalb der Zeilen-Kennung; Anbindung offen** |
| 6.6 | Tippen im Formelfeld spielt keine Töne | A | UI: Fokus ins Formelfeld, `a s d` tippen, Prozessor bleibt still, nach Klick auf den Hintergrund spielen die Tasten. Bisher prüft `appTests` nur die Tasten und Esc ohne Feld **Paket 2: `keyFocusTests`: echter Tastaturfokus im Formelfeld, Tasten gehen durch den Fensterpeer; `a s d` erscheinen als Text, kein Ton; nach Fokus auf den Hintergrund spielt `a`.** |
| 6.7 | Oktave Y/X, Computertastatur aus/an | A | UI `appTests` „computer keyboard“ |
| 6.8 | Leertaste = Halten | A | UI `appTests`; Kern `sqn_sustain_tests` |
| 6.9 | Mod-Schieber, Pitch-Rad federt zurück | A | UI `appTests` („the wheels send the same messages a MIDI device would“, `modwheel`) |
| 6.10 | Tempo, Stopp/Start, Arpeggio folgt | A | UI `appTests` „Tempo: tap, start and stop feed the engine's beat counter“; `AppTransport` in App-Tests |
| 6.11 | Tap-Tempo | A | App `TapTempo` (inkl. 2 s Pause), UI `appTests` |
| 6.12 | MIDI-Learn auf M1, bleibt nach Neustart | A | UI `appTests` „MIDI learn“ (global gespeichert, bewegt das Bedienelement); App `MidiLearnMap`. Echter Controller nicht nötig |
| 6.13 | Zuordnung löschen | A | wie 6.12 („removable“) |
| 6.14 | Esc bricht MIDI-Learn ab | A | UI `appTests` „MIDI learn“ |
| 6.15 | Aufnahme als 24-Bit-WAV | A | UI `appTests` „Recording“ (WAV mit Ton im Ordner, Name in der Statuszeile); App `WavWriter`, `Recorder` |
| 6.16 | Aufnahme-Ordner ändern | A | wie 6.15 (`record_folder`) |
| 6.17 | Samplerate-Wechsel während der Aufnahme | A | Standalone-Testmodus (Paket 4): Aufnahme starten, die Samplerate des echten Geräts per Skript umstellen. Die Logik „Aufnahme endet, Datei abspielbar“ prüft App `Recorder`. **Paket 1: `appTests` simuliert den Samplerate-Wechsel des Geräts (Aufnahme endet, Meldung) und `Recorder` schließt die Datei sauber; nur das echte Gerät fehlt** |
| 6.18 | „Über Sine Qua Non …“ | A | UI `appTests` (`aboutText()` mit Quellcode-Link und AGPL). **Paket 1: der Test prüft nur Quellcode-Link und Lizenz, nicht Name, Version und Commit** **Paket 2: `aboutAndLanguageTests` prüft Name, Zusatz „Formel-Synthesizer“, Version (Zahl), Commit (Hash), Link, Lizenz, in Deutsch und Englisch, und den Menüpunkt.** |
| 6.19 | Sprache English in der App | A | UI `languageTests` und `appTests`. **Paket 1: `languageTests` prüft die Editor-Texte, nicht Leiste, Klaviatur und App-Menüs** **Paket 2: `aboutAndLanguageTests` schaltet in der App auf English und prüft Leiste, Klaviatur, Menü und das offene Audio-Fenster; Dateidialog-Titel ändert sich mit der Sprache.** |
| 6.20 | Testfenster öffnen | A | UI `testWindowTests` (nur Entwickler-Build); `sqn_protocol_tests` |
| 6.21 | Warnung SQN-P040 bei Amp `1` | A | UI `panicTests` (Warnung, Hilfeseite); `sqn_error_catalog_tests` |
| 6.22 | Panik-Knopf, Schwänze weg nach 30 ms | A | UI `panicTests` (Amp `1`, Hall, Pedal gehalten: alles still, Schwanz endet) |
| 6.23 | Esc = Panik, Halten aus | A | UI `panicTests` „App: Esc is Panic …, held keys are released and do not restart“ |
| 6.24 | Esc im Formelfeld löst keine Panik aus | A | UI `panicTests` (derselbe Abschnitt, „not with a text field focused“). **Paket 1: der Kommentar im Test verspricht „nicht im Textfeld“, es gibt aber keine Prüfung dazu** **Paket 2: `keyFocusTests`: Esc mit Fokus im Feld lässt Ton und Sustain stehen, nach Fokus auf den Hintergrund wirkt Esc als Panik.** |
| 6.25 | Panik-Knopf bei 800×500 und 960×600 | A | UI `panicTests` „The button: present, in the header, big enough, no overlap“ |
| 6.26 | Plugin: Panik, Esc tut nichts | A | UI `panicTests` „Plug-in: … no Esc shortcut“ |

### 7 Effekte

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 7.1 | Chorus: breiter, kein Rauschen, Bass mittig | A | Render und Messung: Seitensignal (L−R) wird größer, Bass unter 120 Hz bleibt mono, Tonhöhe stabil (kein Sprung im Frequenzverlauf). Kern `effects_tests` prüft schon: endlich, blockgrößenunabhängig. „Klingt gut“ war eine Erstbeurteilung **Paket 2: `effects_tests` `testChorusMeasured` (Seitensignal, Tonhöhe stabil, Wobbel-Frequenz = 4×Rate, Bass unter 120 Hz mono, Rauschen außerhalb des Tons unter −50 dB).** |
| 7.2 | Delay synchron, Notenwertwechsel ohne Knacken | A | Kern `effects_tests` (Tempo-Sync, „clicks at switching“) |
| 7.3 | Rückkopplung, Ping-Pong, dumpfer pro Echo | A | Kern `effects_tests` prüft „bounded feedback“. Dazu: Render eines Impulses, Echos wechseln den Kanal, Schwerpunkt des Spektrums sinkt je Echo **Paket 2: `effects_tests` `testDelayEchoes` (Echos wechseln den Kanal, ohne Ping-Pong gleich, Höhenanteil und Tiefenanteil fallen je Echo, Rückkopplung am Anschlag bleibt begrenzt).** |
| 7.4 | Hall klingt aus, nicht metallisch | D | Ausklingen prüft Kern `effects_tests` („tails“) und Host (Schwanzlänge). „Nicht metallisch, nicht schwebend“ ist Hörurteil. Hörmappe-Seite für Effekte (Paket 2) macht es in 5 Minuten statt in Live |
| 7.5 | Hall-Qualität umschalten ohne Knacken | A | Kern `effects_tests` („clicks at switching“); „Hoch klingt dichter“ war Erstbeurteilung |
| 7.6 | Preset wechseln, Schwänze laufen weiter | A | Render im Kern: Hall-Schwanz läuft, Patch tauschen (a) Effekte aus, (b) andere Werte; Sprünge im Signal messen. **Paket 1: gibt es schon, Kern `testPresetChange` (Effekte aus, Effekte mit anderen Werten, Schwanz läuft weiter, Sprünge gemessen)** |
| 7.7 | Effekte ausschalten, 50 ms, kein Knacken, Leerlauf ohne CPU | A | Kern `effects_tests` („Off = bypass“, Schalten), `sqn_cost_tests` (Kostenregel) |
| 7.8 | Export mit Hall bis zum Ende | D | **Paket 3 herabgestuft:** Lives Export-Dialog ist eine Oberfläche (und ein Dateidialog), die Live-API kann keinen Export starten. Geprüft wird der Teil davor, als „P2-7.8 (Teil)“ im Report ohne Auto-Eintrag: die dem Host gemeldete Schwanzlänge (Dev-Postfach, 10 s bei Hall plus Rückkopplung 0,9) und dass der Schwanz in Lives Wiedergabe bis zum Ende zu hören ist. Schwanzlänge im Host: `sqn_host_tests`. „Exportzeit ändert sich nicht“ und das Ende des Exports bleiben von Hand |
| 7.9 | Effekt-Regler im Parameterfenster, Automation | A | **Paket 3:** Live `run.py` (`P2-7.9`) mit dem Rack „SQN Test FX VST3“ (`make_racks.py`): alle 19 Namen in Lives Liste, Schalter zeigen Off/On (Delay Sync: Free/Tempo), „Reverb Mix“ und „Delay Feedback“ per Hüllkurve automatisiert (Parameter folgt, Hall am Ende hörbar, kein Knacken). „Am Ende der Liste“ in Lives Liste nicht prüfbar (Live zeigt nur konfigurierte Regler): `sqn_host_params_tests` (`SQN_COVERS`, Reihenfolge und Namen gegen die eingefrorene Liste) |
| 7.10 | Live-Projekt mit Effekten speichern und laden | D | **Paket 3 herabgestuft:** Set speichern, Live beenden und öffnen geht nur über Tastatursteuerung von Lives Dialogen (der Spike f2 ist zurückgestellt); die Live-API speichert nichts. Als „P2-7.10 (Teil)“ ohne Auto-Eintrag: Lives Spur-Kopie lädt den Plugin-Zustand in eine neue Instanz (derselbe Weg wie Speichern und Laden): Effekte, Schalter und umbenannter Regler kommen gleich an (34 Parameter verglichen). Altes Phase-1-Projekt: Kern `patch_test` (Archiv) |
| 7.11 | Live-Tempo ändern, Delay folgt | A | Kern `effects_tests` (Tempo-Sync). **Paket 3:** Live `run.py` (`P2-7.11`): Delay 1/8 bei 120 BPM im Abstand 0,25 s, bei 60 BPM 0,5 s (gemessen aus der Aufnahme), Tempowechsel mitten im gehaltenen Ton ohne Knacken |
| 7.12 | Standardwerte: kein Lautstärkesprung beim Einschalten | A | Render: Pegel (LUFS-Messung wie `sqn_levels`) mit und ohne Effekt bei Standardwerten, Grenzwert in dB. Ob die Werte „schön“ sind, hast Du entschieden **Paket 2: Hörmappe `sqn_fx_hoermappe` (ctest): LUFS-Sprung beim Einschalten höchstens 1 dB bei Standardwerten, Umschalten bei gehaltenem Akkord, Hallschwanz, Delay-Echo, kein NaN. Ob die Werte schön klingen, beurteilst Du mit den WAVs in `<build>/hoermappe-effekte/`.** |

### 8 Patch-Canvas

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 8.1 | Knoten, Macros, XY-Pad, Kabel mit Linienstil | A | UI `canvasTests` a) (jedes Werks-Preset: Knoten je Slot in Reihenfolge, jedes Kabel zwischen vorhandenen Knoten) und Bilder. **Paket 1: Anordnung der Knoten und der Kabel prüft `canvasTests`, Linienstil, Anschlussform und Legende nur das Bild (Galerie)** **Paket 2: `canvasGapTests`: Macros oben, XY unten, Ausgang rechts; Legende per Bildpunkten: Audio durchgezogen + Kreis, Pitch gestrichelt + Raute, Control gepunktet + Quadrat, in allen drei Themes.** |
| 8.2 | Doppelklick öffnet die Formel | A | UI `canvasTests` („a double-click on a slot opens its formula“) |
| 8.3 | Ziehen: nur passende Eingänge leuchten | A | UI `canvasTests` b) (Kabel, graue Eingänge, Grund sichtbar) |
| 8.4 | Loslassen auf Eingang: Kabel, Formel, Undo | A | UI `canvasTests` b) |
| 8.5 | Kabel löschen | A | UI `canvasTests` b) |
| 8.6 | Loslassen auf grauem Eingang | A | UI `canvasTests` b) („drop on a refused input: nothing changes“) |
| 8.7 | Pitch-Quelle ziehen und lösen | A | UI `canvasTests` („pitch source“) |
| 8.8 | Knoten ziehen, Undo, Lage gespeichert | A | UI `canvasTests` c) (ein Undo-Schritt, Rundlauf über die Datei) |
| 8.9 | Trackpad: zwei Finger, Pinch, Cmd+Rad | D | Zoom und Verschieben sind getestet (UI „zoom and pan“ ruft `zoomAt`, den gemeinsamen Endpunkt von Pinch und Cmd+Rad). Dass macOS die echten Trackpad-Gesten dorthin liefert, geht nur mit echtem Trackpad |
| 8.10 | Leertaste halten und ziehen, leere Fläche ziehen | A | UI: Taste und Mausereignisse in den Canvas schicken, Ansicht verschiebt sich, keine mittlere Taste nötig (im Test bisher nicht) **Paket 2: `canvasGapTests`: Leertaste+Ziehen und Ziehen der leeren Fläche mit gewöhnlichen Linksklick-Ereignissen verschieben die Ansicht, Patch und Undo bleiben.** |
| 8.11 | „Alles zeigen“, „Auf Auswahl zoomen“ | A | UI `canvasTests` („zoom and pan“) |
| 8.12 | Morph-Eingänge und -Knoten | A | UI `canvasTests` („morph nodes and the XY pad“) |
| 8.13 | Themes im Canvas (Industrial gelb mit Streifen) | A | Bildergalerie (Paket 4, Gruppe `canvas-themes`): gilt ab Deiner Erstbeurteilung der Bilder, davor „auto: nicht gelaufen“. Farben aus dem Theme prüft schon UI `themeTests` |
| 8.14 | 800×500, Punkte laufen nur sichtbar | A | Layout: UI Fenster-Tests (alle Tabs bei 800×500, A). Neu: UI-Test, dass der Canvas-Timer stoppt, wenn der Tab verborgen ist (wie bei den Kurven, dort „a hidden window runs no timer“) **Paket 2: `canvasGapTests`: bei 800×500 ohne Layoutfehler; der Timer läuft nur bei sichtbarem Canvas (Tab-Wechsel, verborgenes Fenster), in jedem Theme.** |

### 9 Fenster, HiDPI, Monitorwechsel

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 9.1 | Live VST3 auf 100-%- und Retina-Monitor scharf | D | Echte Monitore, Schärfe ist ein Augenurteil. Die Bild-Erzeugung bei Pixeldichte 1, 1,5, 2 prüft UI „HiDPI: the glow image is rendered at the display's pixel density“ |
| 9.2 | Dasselbe mit AU in Live | D | wie 9.1 |
| 9.3 | Dasselbe in der Standalone-App | D | wie 9.1 |
| 9.4 | macOS „Mehr Fläche“, verschiedene Auflösungen | A | UI Fenster-Tests: Zoom und Größe werden von einer kleinen Anzeige begrenzt (`forceDisplay`, 1366×768 bei 125 %), Statuszeile nennt den Wert, wieder frei auf einer großen. Dass macOS die Auflösung wirklich so meldet, ist Systemverhalten |
| 9.5 | Fenster zwischen Monitoren ziehen (VST3) | D | Echte zwei Monitore |
| 9.6 | Zurück und mit AU | D | wie 9.5 |
| 9.7 | Standalone zwischen Monitoren | D | wie 9.5 |
| 9.8 | Zoom-Knopf 75 bis 200 %: Live-Fenster wächst mit | C | Teil „alles vollständig sichtbar“: UI (jeder Tab bei drei Zoomstufen). Teil „Live-Fenster wächst“: neue Fenstersonde (Paket 6: AppleScript/Accessibility liest die Fenstergröße des Plugin-Fensters in Live) |
| 9.9 | Zoom global, Cmd+Plus/Minus/0 | A | Global gespeichert: UI „the zoom: stored globally, restored by a new editor“ (A). Die Tastenkürzel haben bisher keinen Test: UI `keyPressed` mit Cmd+Plus/Minus/0 im Editor. Dass Live sie nicht fängt, lässt sich nicht prüfen; die Zeile sagt dafür schon „sonst Knopf benutzen“. **Paket 1: gibt es schon, `handleShortcut` mit Cmd+Plus/Minus/0 und „Zoom global gespeichert“ in den Fenster-Tests** |
| 9.10 | Zoom 200 % auf kleiner Anzeige | A | UI „the zoom … limited by a small display and freed again on a large one“ |
| 9.11 | Umschaltpunkt 960×600 mit Hysterese | A | UI „compact layout: symbols without labels below 960x600 … hysteresis of 20 points“ |
| 9.12 | Fenstergröße speichern, kaputter Wert | A | UI „the window size: stored, restored, limited, damaged values ignored“ |
| 9.13 | Standalone: Lage merken, fehlender Monitor | A | Funktion „Fenster auf vorhandene Anzeigen setzen“ (`WindowLayout`) als Test mit mehreren künstlichen Anzeigen (`forceDisplay` kann schon eine; auf mehrere erweitern). Das echte Abziehen eines Monitors bleibt aus **Paket 2: Die Regel steckt jetzt als `ui::win::keepOnDisplays` in `WindowLayout.h` (die App ruft sie auf); `displayTests` prüft sie mit künstlichen Anzeigen (Monitor fehlt, weit weg, unter der Menüleiste, größer als die Anzeige, Mindestgröße).** |
| 9.14 | Alle Ansichten bei 800×500, 200 %, scharf | A | Layout: UI (A). „Scharf, lesbar“: Bildergalerie (Paket 4, Gruppe `small-200`, 6 Reiter bei 1600×1000 Pixeln), gilt ab der Erstbeurteilung |
| 9.15 | Drei Themes bei 150 %, Leuchten ohne Randartefakte | A | Bildergalerie (Paket 4, Gruppe `zoom150-glow`): drei Themes bei 150 %, Leuchten Schwach und Voll; gilt ab der Erstbeurteilung |

### 10 Live-Marker und Live-Linie

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 10.1 | Leuchtender Punkt läuft, bleibt bei Beat 3 | A | UI `curveLiveTests`/`curveTraceTests` („a held note: the dot sits at the voice's own time“); Kern `sqn_live_tests`. **Paket 1: der Erwartet-Text („bleibt bei Beat 3 stehen“) ist seit der EKG-Linie überholt; der Test prüft den Punkt an der echten Stelle. Protokolltext anpassen** **Paket 2: Erwartet-Text im Protokoll angepasst (EKG-Linie, Scrollen); Abschnitte „dot sits at the voice's own time“ und „long held: the live line goes on“ tragen jetzt die Kennung.** |
| 10.2 | Loslassen: Punkt in den Release-Teil | A | wie 10.1 |
| 10.3 | Sechs Töne: höchstens 4 Punkte | A | UI „several voices: one dot each, at most four, the newest brightest“ |
| 10.4 | Osc/Shaper/Filter: Kurve leuchtet mit dem Pegel | A | UI „the picture changes with a voice (dot, trail, glow)“ |
| 10.5 | „Kurven animieren“ aus, bleibt gespeichert | A | UI „the setting hides everything and stops the timers“, „the setting … off: no trace, no timer“ |
| 10.6 | Leuchten Aus: einfacher Punkt | A | UI „… at glow Full and glow Off“. **Paket 1: der Test sieht nur, dass sich das Bild ändert, nicht, dass das Halo fehlt (Galerie)** **Paket 2: `curveGapTests`: bei Leuchten Aus ändert sich das Bild neben dem Punkt höchstens 7 Punkte, bei Voll 14 (Halo); die Kurve wird heller.** |
| 10.7 | Drei Themes mit gehaltener Note | A | Bildergalerie (Paket 4, Gruppe `held-note`); gilt ab der Erstbeurteilung. Farben aus dem Theme: UI `themeTests` |
| 10.8 | Fenster offen/zu: Klang gleich, CPU kaum höher | A | Neu: Host-Test rendert dieselbe Note mit offenem und ohne Editor, Ausgabe bitgleich (Oberfläche rührt das Audio nicht an). CPU: UI misst schon die Kosten pro Bild („cost: eight visible curves“, „cost of one mouse event“) und bekommt eine Obergrenze; der Vergleich in Lives Anzeige entfällt **Paket 2: `editorOpenTests`: dieselbe Notenfolge mit offenem Fenster (laufende Zeitgeber) und ohne: Ausgabe bitgleich; Audio-Zeit pro Block nur im Rauschen höher; ein Zeitgeber-Schritt und ein Kurvenbild messbar billig.** |
| 10.9 | Tempo 60/200: Punkt läuft nach Sekunden | A | UI „a held note … t seconds = t * 2 beats at the example tempo“ |
| 10.10a | Release- und Sustain-Griff ziehen | A | UI `curveDragSmoothTests` („release handle … one pixel at a time“, „sustain handle … exactly under the pointer“), ein Undo-Schritt in `curveTests`. Das Gefühl mit echtem Trackpad war Erstbeurteilung |
| 10.10b | Pendel-Amp, Taste lange halten | A | UI `curveTraceTests` („Amp: a slow pendulum in the held part“) |
| 10.11 | Linie scrollt am rechten Rand | A | UI „long held: the live line goes on …; at the right edge it scrolls“ |
| 10.12 | Loslassen: Linie folgt Release, „Ende“ | A | UI `curveTraceTests` „release: the voice ends where the Amp formula reaches 0“ |
| 10.13 | „Ende“ bei der Nullstelle | A | wie 10.12 (Amp `clamp(1 - t_off * 5, 0, 1)`: 0,2 s) |
| 10.14 | Mehrere Töne: neueste mit Linie | A | UI „several voices“. **Paket 1: der Test zählt die Punkte, prüft aber nicht, dass nur die neueste Stimme eine Linie hat** **Paket 2: `curveGapTests`: nur die neueste Stimme hat eine Linie, die drei älteren nur Punkte an ihrer echten Zeit und ihrem echten Wert.** |
| 10.15 | Note-Off-Marke ziehen | A | UI „the note-off marker: drag it along the time axis“ (Vorschau neu gerechnet, Achse wächst, für alle Kurven gespeichert) |
| 10.16 | Doppelklick zurück auf 3 Beats | A | UI (derselbe Abschnitt: „Double-click on the marker: back to three beats, also stored“) |
| 10.17 | „Kurven animieren“ aus: Vorschau und Marke bleiben | A | UI „the setting … off: no trace, no timer“, Marke weiter ziehbar |
| 10.18 | Tooltips über Kurve und Marke | A | UI (`collectMissingTooltips`, Tooltip der Kurve) |
| 10.19 | Drei Themes, Leuchten aus und voll | A | Bildergalerie (Paket 4, Gruppe `held-note`: drei Themes, Leuchten Aus und Voll); gilt ab der Erstbeurteilung |
| 10.20 | Live: Klang mit offenem/geschlossenem Fenster | A | wie 10.8 **Paket 2: wie 10.8 (`editorOpenTests`).** |

### 11 Slot an/aus

| Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 11.1 | Osc-Slot aus/an ohne Klick, abgeblendet | A | Kern `sqn_bypass_tests` (Überblendung, kein Klick); UI „slot on/off switch“ (`shownDimmed`) |
| 11.2 | Filter, Shaper, Gate, Pitch, Amp aus | A | Kern `sqn_bypass_tests` („neutral value per role“) |
| 11.3 | Amp aus, Stimme endet | A | Kern `sqn_bypass_tests` („voice end without a running Amp“) |
| 11.4 | Undo/Redo des Schalters | A | UI „one undo step“; Kern `sqn_bypass_tests` („command with undo“) |
| 11.5 | 800×500: Schalter sichtbar und treffbar | A | UI „in the header and in bounds at both sizes“; `collectSmallTargets` |
| 11.6 | Canvas: Slot aus, Knoten abgeblendet, Kabel bleiben | A | UI `canvasTests` um einen Fall erweitern (Knoten `dimmed`, Kabelanzahl unverändert) **Paket 2: `canvasGapTests`: Slot aus → Knoten sichtbar abgeblendet (Kontrast zum Grund fällt unter 85 %), Kabelanzahl gleich, wieder an → wie vorher.** |
| 11.7 | Live: „Slot 1 On“ automatisieren | D | **Paket 3 herabgestuft:** Zweite Hälfte („Schalten in der Oberfläche wird als Automation aufgenommen“) ließ sich in Live nicht prüfen: Eine Bewegung, die das Plugin selbst meldet (Geste), schreibt Live bei Automation-Arm und Session-Record nicht in die Hüllkurve des Clips (ausprobiert). Als „P2-11.7 (Teil)“ ohne Auto-Eintrag: „Slot 1 On“ bis „Slot 8 On“ in Lives Liste, Anzeige Off/On, „Slot 2 On“ per Hüllkurve: Klang an, dann aus, mit Überblendung (kein Knacken). IDs 100–107: `sqn_host_params_tests` |
| 11.8 | Speichern/Laden, kein Undo durch Parameter | A | Kern `sqn_bypass_tests` und `sqn_patch_tests` (Datei), Host `sqn_host_tests` (Zustandsrundlauf); UI „host parameter follows“ |
| 11.9 | Logic (AU): Parameterliste, Automation | D | Namen und Reihenfolge prüft Host (AU wird geladen, A). Logic selbst lässt sich nicht fernsteuern |

## 3. Phase 1: die noch von Hand gebliebenen Zeilen (gebündelt wie im Protokoll)

| Alte Nr | Titel | Kl. | Wie |
| --- | --- | --- | --- |
| 1.4 | Fenstergröße, Größenanzeige, nichts abgeschnitten | A | UI Fenster-Tests (jeder Tab, drei Größen, Mindestgröße); Größenanzeige beim Ziehen |
| 3.1–3.3 | `^ ( ) .` mit deutscher Tottaste, Leertaste im Feld | D | Echte Tastatur und Layout. Die Zeichen im Feld prüft UI „the keys of Phase 1 (rows 3.1-3.8)“; die Tottaste nur von Hand |
| 3.4 | Cmd+C/V/A, Rechtsklick-Menü im Host | D | Zwischenablage und Host-Tastatur. UI-Tests teilen sich die Zwischenablage und laufen seriell, darum nicht im Host nachstellen |
| 3.5–3.7 | Tippfehler, Fehler-ID, Hilfe-Ebene | A | UI „slot status marks“, Hilfe-Panel (UI), `sqn_markdown_tests` |
| 3.8 | Cmd+Z geht an die Patch-Historie, Live verschiebt nichts | D | Routing im Editor: UI (Cmd+Z bleibt bei der Historie). „Live verschiebt nichts“ nur im Host |
| 4.3 | Tooltips in Systemsprache | A | UI `languageTests` und Tooltip-Prüfung |
| 5.7 | Regler umbenennen, Name in Lives Parameterliste | A | UI `sqn_ui_tests` (`SQN_COVERS`: Doppelklick auf den Namen, Hostname folgt, leerer Name gibt „k1“). **Paket 3:** Live `run.py` (`P1-5.7`) über das Dev-Postfach (`rename`): Lives Liste zeigt „Cutoff“ statt „K1“, die aufgenommene Hüllkurve bleibt und läuft weiter, leerer Name gibt „K1“ zurück |
| 6.1–6.2 | `heavy.sqnpatch` laden, höchstens 8 Stimmen | A | Host `sqn_host_tests` („schweres Patch begrenzt Stimmen“) und Kern `sqn_voices_tests`; Datei laden im Editor-Test ohne Dateidialog (Paket 2) **Paket 2: Host `P1-6.1–6.2` (10 Noten: Ausgabe gleich der mit den letzten 8) und UI (gelbe Meldung `SQN-P034`, höchstens 8 Stimmen).** |
| 9.1–9.4 | Patch speichern/laden, kaputte Datei | A | Kern `sqn_patch_tests`, `sqn_error_catalog_tests` (SQN-F…), Fuzz-Korpus |
| 7.1–7.4, 10.9 | Mono, Legato, Gleiten, Filterarten | A | Kern `sqn_voices_tests`, `sqn_sound_tests` |
| 7.5–7.7 | Pitch-Bend ±2/12/24, 1 bis 32 Stimmen | A | Kern `sqn_voices_tests`, Host `sqn_host_tests` |
| 7.8 | Unison, Breite, Bass mittig | A | Kern `sqn_sound_tests` (Unison) |
| 8.1–8.4, 8.7 | Arp, Skalenwechsel | A | Host `sqn_host_tests` (Arp mit Skalenwechsel über den Zustand) |
| 8.5–8.6 | Transport gestoppt, interner Beat-Zähler | A | Host, UI `appTests` (Beat-Zähler) |
| 9.6 | Zwei Instanzen, verschiedene Presets | A | Host-Test mit zwei Prozessoren im selben Prozess, getrennte Klänge **Paket 2: Host: zwei Instanzen gleichzeitig, abwechselnd gerechnet; jede klingt bitgleich wie allein, A ≠ B, gespeicherte Zustände verschieden.** |
| 9.5 | Live-Set speichern und öffnen | B | `run.py --save-reopen` läuft für k1 (Tastatursteuerung von Lives Dialogen, Bedienungshilfen); um Name und Automation zu erweitern, fehlt noch die Absicherung gegen Fokus- und Dialogprobleme. Bleibt B (Paket 3 nicht gemacht, siehe Abschnitt 9) |
| 11.2 | AU in Live: 3.1 und 3.5 | D | Echte Tastatur im Host (wie 3.1) |
| Logic 12.13, 12.1, 12.4/12.6, 12.7, 12.11 | Logic: Prüfen, Laden, Tippen, Parameterreihenfolge, Speichern | D | Logic ist nicht fernsteuerbar. `auval` läuft im Zyklus (`cycle.sh`), die Parameterreihenfolge prüft der Host-Test für AU |
| Hörtest 10.x | Hörmappe | D | Nur Gehör. Bleibt (und die Entscheidungen sind gefallen) |

**Zu 3.4 (Phase 2, nok):** Der Test kann erst entstehen, wenn feststeht, *wo* „Automation ruht“ erscheinen soll. Vorschlag (von Maxx zu bestätigen): Der gesteuerte Regler zeigt einen kleinen Hinweis im Tooltip und eine abgeblendete Kante, genau wie der Griff der Kurve schon sagt, dass das Macro Vorrang hat. Sonst bleibt die Zeile bei „nur im VST sichtbar“, und der Test prüft nur das Verhalten (Automation ändert den Klang nicht).

## 4. Werkzeuge, nach Wirkung geordnet

Aufwand: **S** ≈ ein halber Tag, **M** ≈ ein bis zwei Tage, **L** ≈ drei bis fünf Tage (Entwicklung mit Claude, ohne Deine Zeit).

| Rang | Werkzeug | Entlastet | Aufwand |
| --- | --- | --- | --- |
| 1 | **(a) Zeilenkennung und Auto-Eintrag** | 92 Zeilen (alle A) | M |
| 2 | **(e) Lücken im Editor-Prozess und Render-Messungen** (Tests für die B-Zeilen ohne Live, inkl. Effekt-Messungen und eine Effekt-Hörmappe) | 18 Zeilen (B) | M |
| 3 | **(b) Live-Prüfungen über `run.py`** (Host-Zeilen: Automation, Bypass-Parameter, Morph, Effekte, Schwanz, Speichern) | 8 Zeilen (B) | M bis L |
| 4 | **(d) Bildergalerie mit Vergleichsbildern** | 5 Zeilen (C) als „nur Abweichungen ansehen“, und die Aussehens-Regression aller A-Zeilen | M bis L |
| 5 | **(c) Testmodus der Standalone-App** | 2 Zeilen (C), dazu Ende-zu-Ende-Sicherheit | L |
| 6 | **(f1) Dev-Fernsteuerung im Plugin** (Datei-Postfach, nur Entwickler-Build) | 1 Zeile (5.7), macht Live-Prüfungen mit festem Preset möglich | M |
| 7 | **(f2) Fenster- und Tastatursonde für Live** (Spike, Machbarkeit offen) | 1 sicher (9.8); bis zu 7 weitere (D: Tab/Esc/Fokus, Cmd+C/V, Cmd+Z in Live) | M als Spike |

### (a) Zeilenkennung und Auto-Eintrag

Idee in einfachen Worten: Jede Protokollzeile bekommt eine **feste Kennung** (z. B. `P2-4.9`). Ein Test sagt nach jeder Behauptung, zu welcher Zeile sie gehört: `ROW ("P2-4.9", legendOpens)`. Läuft `ctest`, sammelt ein kleines Werkzeug diese Meldungen. Es trägt in die Spalte „Ergebnis“ ein: `auto ok` oder `auto nok`, in die Notiz Datum und Testname. Die Zeile aus Deinem Handprotokoll bleibt dabei erhalten (Deine eigenen `ok`/`nok` überschreibt es nie, es setzt sie nur daneben).

- **Wie die Meldung entsteht:** Ein Makro `ROWCHECK(id, bedingung)` in einem gemeinsamen Header der Tests. Es zählt wie `CHECK`, schreibt aber zusätzlich `build/rows/<test>.jsonl` (Kennung, ok/nok, Testname, Datei:Zeile). Gilt nur in Tests, nicht in Produktcode.
- **Die Zuordnung** steht nicht im Testcode verstreut, sondern auch als Liste `tools/protocol/rows.json` (Kennung → erwartete Tests). So sieht man auf einen Blick: Zeile ohne Test = Lücke; Test ohne Zeile = ungenutzt.
- **Das Werkzeug** `tools/protocol/auto_fill.py` liest die `rows.jsonl`-Dateien und `rows.json`, schreibt die Ergebnisse in die Protokolldatei und druckt „Noch von Hand: N Zeilen“ mit ihrer Liste. Es erkennt veraltete Ergebnisse: Ein `auto ok` ist nur gültig, wenn es aus dem aktuellen Commit stammt (Notiz enthält den Commit).
- **Das Testfenster** (`TestWindow`, Entwickler-Build) zeigt Zeilen mit `auto ok` abgeblendet und blendet sie mit einem Schalter „nur offene“ ganz aus. `ProtocolFile` liest/schreibt die Spalte schon; die Werte `auto ok`/`auto nok` sind neu (Vorschlag: gleiche Spalte, damit sich die Tabelle nicht ändert).
- **Eindeutige Kennungen:** Phase 2 hat zwei Zeilen 10.10. Die neue Kennung `P2-10.10a`/`P2-10.10b` ist ein reines Etikett; die sichtbaren Nummern bleiben (Ergebnisse nachvollziehbar).
- **Aufwand:** Werkzeug und Makro S, aber das **Zuordnen von 92 Zeilen zu ihren Testabschnitten** ist die eigentliche Arbeit (M). Dabei fällt jede Lücke auf (siehe Abschnitt 0, Ehrlichkeit).
- **Regel für die Zukunft:** Jede neue Protokollzeile bekommt schon beim Schreiben eine Klasse A–D. Nur D-Zeilen gehen ohne Test in ein Protokoll.
- **Nicht ins Release:** Das Makro schreibt nur in Tests. Das `TestWindow` bleibt hinter `SQN_DEV_TOOLS` und unter dem Wächter `sqn_dev_tools_guard` (neue Marker-Texte dort eintragen).

### (e) Lücken im Editor-Prozess und Render-Messungen

- **Editor-Prozess (`sqn_ui_tests`):** 1.2, 2.2, 5.1, 5.2, 6.6, 8.10, 8.14, 9.9, 9.13, 11.6, P1 6.1–6.2. Alles klein, je ein Abschnitt im bestehenden Muster. Die UI-Tests teilen sich die Zwischenablage und laufen deshalb weiter **seriell** in einer Binärdatei; neue Tests kommen in diese Datei und nicht in parallel laufende.
- **Render und Messung (Kern):** 7.1 (Seitensignal, Bass mono), 7.3 (Echos wechseln den Kanal, dumpfer pro Echo), 7.6 (Preset-Wechsel mit Schwanz), 7.12 (Pegelsprung beim Einschalten), 10.8/10.20 (Ausgabe bitgleich mit und ohne Editor). Alle laufen ohne Fenster, deterministisch, wie `measure_tests`.
- **Effekt-Hörmappe:** eine zweite Seite wie `hoermappe` mit je 10 Sekunden Chorus, Delay, Hall (Qualität Niedrig/Normal/Hoch). So beurteilst Du 7.4 bei Bedarf in fünf Minuten, ohne Live zu starten.

### (b) Live-Prüfungen über `run.py`

Vorhanden: Plugin finden und laden, Note aufnehmen (Pegel, NaN, Knackser), Regler k1/m1 lesen und setzen, Clip-Hüllkurve auf einem Parameter, Zustand speichern und öffnen, Aufnahme der Summe über die Resampling-Spur (`record_resample`). Neu in `run.py` (jeweils ein Schritt im Bericht):

1. Effekt-Parameter („Chorus On“ … „Reverb Quality“): Namen und Reihenfolge in `device.params` (7.9), Hüllkurve auf „Reverb Mix“, Aufnahme ohne Knackser.
2. Schwanz: Reverb On, kurze Note, Aufnahme läuft weiter, Pegel nach dem Notenende messbar (7.8).
3. Delay-Tempo: `song.set` Tempo 120 → 90, Echoabstand in der Aufnahme messen (7.11).
4. Bypass: Hüllkurve auf „Slot 1 On“ (Parameter 100): Pegel schaltet ohne Knackser (11.7).
5. Morph: Hüllkurve auf dem Morph-Parameter, Aufnahme glatt (3.7).
6. Gebundener Regler: k1 an m1 binden (nur mit Dev-Fernsteuerung (f1) oder einem Patch-Zustand aus dem Rack), k1 automatisieren, Pegel folgt nicht (3.4).
7. `--save-reopen` erweitern: Effekt-Parameter und umbenannte Namen (7.10, P1 9.5).

Randbedingungen (Wiederholung aus dem Bestand): Live läuft nur bei entsperrtem Bildschirm; `cycle.sh` überspringt Live sonst. Dann steht im Protokoll **„nicht gelaufen (Live gesperrt)“**, nie `auto ok`. Live darf neu gestartet werden (Antwort „Nicht sichern“), siehe `restart_live.sh`. Die Racks „SQN Test VST3/AU“ konfigurieren nur Master, m1, k1: Für die Effekt- und Slot-Parameter müssen sie um diese Parameter erweitert werden (einmal von Hand: in Lives „Konfigurieren“ die Parameter anklicken und das Rack neu speichern, Schritte kommen in `docs/live-test.md`).

### (d) Bildergalerie mit Vergleichsbildern

Heute gilt in `ui_tests.cpp` bewusst „kein Vergleich mit Referenzbildern, weil Schriften auf jedem Rechner anders sind“. Das ist inzwischen anders: Schriften sind gebündelt (Theme-Paket), und es gibt nur Apple Silicon.

- **Aufnahme:** `sqn_ui_tests` schreibt schon Bilder jedes Zustands (`shot`). Neu: eine feste Liste von Zuständen mit festen Namen (Tab × Theme × Leuchten × Zoom/Dichte × Sprache), erzeugt im Software-Renderer.
- **Vergleich:** `tools/gallery/compare.py` (Python, nur Standardbibliothek plus Pillow falls vorhanden, sonst ein kleiner C++-Vergleicher im Test) vergleicht jedes Bild mit dem Vergleichsbild: pro Pixel Toleranz (z. B. Abweichung ≤ 4 von 255) und eine zulässige Zahl abweichender Pixel (z. B. 0,05 %). Alles darunter gilt als gleich.
- **Plattform:** Die Vergleichsbilder werden **je Plattform** gehalten (`tests/golden/macos-arm64/`); Windows kommt später mit eigenem Satz. Bei einem macOS-Update können Texte minimal anders gerendert werden: Dann bleibt der Lauf bei „abweichend“ und Du bestätigst per Knopf („Neue Bilder übernehmen“, wie `approve_renders` für die Klänge).
- **Ausgabe für Dich:** eine HTML-Seite `build/gallery/index.html` zeigt **nur die abweichenden Bilder**: alt, neu und Differenz nebeneinander, mit den Knöpfen „in Ordnung“ und „Fehler“. Alles Gleiche taucht nicht auf. So beurteilst Du das Aussehen in Minuten und nur, wenn sich etwas geändert hat.
- **Menge:** etwa 40 bis 60 PNG (je 20 bis 60 KB, also 1 bis 3 MB). Vorschlag: im Repo, nicht in Git LFS.
- **Grenze:** Die Galerie fängt Änderungen am Aussehen, nicht „sieht es gut aus“. Das erste Mal beurteilst Du die Bilder, danach nur noch Abweichungen.

### (c) Testmodus der Standalone-App (nur `SQN_DEV_TOOLS`)

Die App ist durch `appTests` im Prozess schon gut abgedeckt (22 von 26 Zeilen in Abschnitt 6 sind A). Der Testmodus bringt Ende-zu-Ende-Sicherheit für das, was nur die echte App tut: Gerät wählen, Einstellungen über einen Neustart, MIDI aus dem System, Aufnahme.

- **Start:** `Sine Qua Non --sqn-test-script <datei>` (nur im Entwickler-Build; Marker-Texte in `check_dev_tools_absent.py` eintragen). Das Skript ist eine Zeilenliste: `key a down`, `key a up`, `transport stop`, `record start`, `wait 2.0`, `record stop`, `measure rms > 0.01`, `quit`. Kein Netzwerk, kein Zugriff außerhalb von `SQN_USER_DIR` und dem Skriptordner.
- **Tasten:** über die vorhandene `KeyMap` (nicht über echte Tastenanschläge, die bräuchten Bedienungshilfen-Rechte).
- **MIDI ohne Hardware:** ein winziges Hilfsprogramm legt per CoreMIDI eine **virtuelle MIDI-Quelle** an (kein IAC-Treiber und keine Einstellung in „Audio MIDI Setup“ nötig), schickt Noten und CC, die App sieht sie als Eingangsgerät. Damit lassen sich MIDI-Learn (6.12) und Pedal/Modrad auch durch das System prüfen.
- **Aufnehmen und messen:** Die App schreibt die WAV (wie 6.15), das Skript misst Pegel, NaN, Knackser mit denselben Funktionen wie `wav_analysis.py`.
- **Audiogerät:** das eingebaute Gerät des Macs. Samplerate-Wechsel während der Aufnahme (6.17) schaltet das Skript über die Geräteeinstellung der App.
- **Läuft:** nur lokal (`cycle.sh --app`), nicht in CI (dort gibt es kein Audiogerät; die Rauchprobe `standalone_smoke.sh` bleibt).

### (f) Weiteres

1. **Dev-Fernsteuerung im Plugin (f1):** Live kann kein Preset im Plugin wählen und keinen Regler umbenennen. Vorschlag, nur mit `SQN_DEV_TOOLS` und ohne Netzwerk: Das Testfenster fragt alle 200 ms ein Postfach `SQN_USER_DIR/dev/commands/` ab (eine Befehlsdatei je Auftrag: Patch laden, Formel setzen, Regler umbenennen, Screenshot des Editors). `run.py` schreibt die Datei und wartet auf `results/`. Nicht in Releases (Wächter-Test). Das schaltet Live-Prüfungen mit festem Preset frei (Pad für die Effekte) und P1 5.7.
2. **Tastatur- und Fenstersonde für Live (f2, nur ein Spike):** `osascript`/Bedienungshilfen können Tasten an Live schicken und Fenstergrößen lesen. Das bräuchte die Freigabe „Bedienungshilfen“ für das Terminal (eine Systemeinstellung, die Du erteilen müsstest), entsperrten Bildschirm und ist von Natur aus empfindlich (Fokus, Tempo der Oberfläche). Erst ein Spike mit 9.8 (Fenstergröße) und 4.1 (Tab und Fokus). Fällt er schlecht aus, bleiben diese Zeilen von Hand.
3. **Ein Befehl für alles:** `tools/test-all.sh` (oder ein Schalter in `cycle.sh`): baut, `ctest`, Live-Lauf, Galerie, `auto_fill.py`, öffnet am Ende nur das Protokoll mit den offenen Zeilen und die Galerie-Seite. Das ist die Oberfläche der ganzen Automatik für Dich.
4. **Ältere Phase-1-Protokollzeilen mit aufnehmen:** `rows.json` bekommt auch die Phase-1-Kennungen, damit ein Lauf das Gate-Protokoll beider Phasen füllt.
5. **Prüfregel gegen stilles Veralten:** Ein Test, der prüft, dass jede Kennung in `rows.json` in einem Protokoll vorkommt und umgekehrt (läuft in `ctest`).

## 5. Was CLAUDE.md und die Plan-Regeln für die Werkzeuge bedeuten

- **Kein Netzwerk, keine Telemetrie.** Das Live-Skript bleibt auf `127.0.0.1` mit Token (wie heute). Das Postfach (f1) ist eine Datei, kein Socket.
- **Entwicklerwerkzeuge nie im Release.** Alles Neue im Plugin und in der App (Postfach, Testmodus, Zeilen-Makro im Plugincode, falls es eines gibt) hängt an `SQN_DEV_TOOLS`. Der Wächter `sqn_dev_tools_guard` bekommt die neuen Marker-Strings und läuft in beiden Richtungen (mit der Option an: Marker gefunden; ohne: nicht gefunden).
- **UI-Tests teilen sich die Zwischenablage und laufen seriell.** Neue UI-Tests gehören in `sqn_ui_tests`, nicht in ein zweites Programm, das parallel läuft. `RUN_SERIAL` bleibt.
- **Live nicht bei gesperrtem Bildschirm.** `cycle.sh` überspringt Live dann; der Auto-Eintrag muss das als „nicht gelaufen“ ausweisen und nicht als Erfolg.
- **Audio-Thread-Regeln gelten weiter.** Neue Messungen laufen offline im Testprozess und fassen den Audio-Pfad nicht an.
- **Gebaut und lokal getestet vor jedem Push.** Pakete 1 bis 3 ändern nur Tests und Werkzeuge. Fehler, die ein neuer Test findet (wie 1.2), werden in einem **eigenen** PR repariert, nicht im Testpaket.

## 6. Reihenfolge der Arbeitspakete

Jedes Paket ist ein PR in sinnvoller Größe. Der Anteil „von Hand“ ist der Rest von 149 Zeilen (B+C+D, später nur noch D und was nicht läuft). Er gilt, **wenn alle Pakete bis dahin fertig sind und die Zuordnung den A-Zeilen standhält** (siehe Ehrlichkeit in Abschnitt 0).

| Nr | Paket | Inhalt | Aufwand | Von Hand danach |
| --- | --- | --- | --- | --- |
| 0 | Fehler 1.2 beheben | Leuchten Voll → Schwach → Voll, mit dem Test aus Paket 2 zusammen oder davor als Fix | S | unverändert |
| 1 | **Zeilenkennung und Auto-Eintrag** (a) | `ROWCHECK`, `rows.json`, `auto_fill.py`, Testfenster „nur offene“, Zuordnung der 92 A-Zeilen, `test-all.sh` | M (Werkzeug S, Zuordnung M) | **57 von 149 (38 %)** |
| 2 | **Lücken im Editor-Prozess und Render-Messungen** (e) | 18 B-Zeilen ohne Live; Effekt-Hörmappe | M | **39 (26 %)** |
| 3 | **Live-Prüfungen** (b) und Dev-Postfach (f1) | 5 Zeilen in `run.py` (3.4, 3.7, 7.9, 7.11, P1 5.7), Rack-Bau, Postfach; 3 Zeilen herabgestuft | M bis L | **25 (17 %)** (Stand 22.12.: 25 D, 7 C, 1 B) |
| 4 | **Bildergalerie** (d) | Aufnahme, Vergleich, HTML „nur Abweichungen“ | M bis L | **25 (17 %)**, davon 5 als „nur bei Abweichung ansehen“ |
| 5 | **Testmodus Standalone** (c) | Skript, virtuelle MIDI-Quelle, Aufnahme und Messung | L | **23 (15 %)** |
| 6 | **Fenster- und Tastatursonde** (f2, Spike) | 9.8, vielleicht 4.1, 4.3, P1 3.x, 3.8, 11.2 | M | **22 (15 %)**, bei Erfolg des Spikes bis zu **15 (10 %)** |

Die 22 Zeilen am Ende sind echte D-Zeilen: Hören (7.4, Hörtest), echte Monitore (9.1–9.3, 9.5–9.7), echtes Trackpad (8.9), echte Hardware (6.4), Logic (11.9, 5 Zeilen aus Phase 1), Host-Tastatur und Fokus (4.1, 4.3, P1 3.1–3.4, 3.8, 11.2).

**Die drei wirksamsten Pakete** (nach entlasteten Zeilen): 1 (92 Zeilen, 62 %), 2 (18 Zeilen, 12 %), 3 (9 Zeilen, 6 %). Paket 4 bringt zwar nur 5 Zeilen, ist aber das einzige, das **Aussehensfehler** (wie 1.2) fängt, und wirkt auf alle A-Zeilen mit Aussehensanteil.

### Was Du entscheiden musst

**Entschieden (Maxx, 21.12.2026):** 1, 2, 3, 4, 7 und 8 wie vorgeschlagen. 5 ist zurückgestellt (Paket 6 wartet). 6 ist erledigt: Der Hinweis steht sichtbar am Regler („← M1 · Automation ruht“) und als Meldung in der Statuszeile, wenn die DAW einen gebundenen Regler bewegen will.

1. **Reihenfolge** wie in der Tabelle (zuerst Paket 1, dann 2 und 3, danach Galerie und Standalone-Modus, Spike zuletzt)?
2. **`auto ok` in dieselbe Spalte „Ergebnis“** (Deine `ok`/`nok` bleiben unberührt) oder eine eigene Spalte? Vorschlag: dieselbe Spalte, damit `ProtocolFile` und Testfenster nicht umgebaut werden müssen.
3. **Vergleichsbilder im Repo** (etwa 1 bis 3 MB) oder nur lokal bei Dir? Vorschlag: im Repo, je Plattform ein Ordner.
4. **Dev-Postfach im Plugin (f1)**: darf es im Entwickler-Build ein Verzeichnis `SQN_USER_DIR/dev/commands/` abfragen? (Nur Datei, kein Socket, nie im Release.) Ohne es entfallen P1 5.7 und Live-Prüfungen mit festem Preset.
5. **Spike Tastatur- und Fenstersonde (f2):** Willst Du dem Terminal die Freigabe „Bedienungshilfen“ in den Systemeinstellungen geben, damit der Spike laufen kann? Wenn nicht, entfällt Paket 6.
6. **3.4 „Automation ruht“:** Wo soll der Hinweis stehen (Vorschlag in Abschnitt 3 oben)? Ohne Entscheidung entsteht nur ein Verhaltenstest.
7. **Erstbeurteilungen:** Gilt der Grundsatz „Geschmack wird einmal beurteilt und danach nur bei Änderung (Hörmappe, Galerie)“? Er macht 7.1, 7.12 und die Texte der Legende zu Regression.
8. **Stichprobe:** Nach Paket 1 prüfst Du 5 bis 10 zufällige A-Zeilen von Hand gegen ihren Test (ich nenne sie Dir), um dem Mapping zu trauen.

## 7. Stand Paket 1: Zeilenkennung und Auto-Eintrag (22.12.2026)

**Gebaut** (Zweig `test/protocol-auto`):

- `tools/protocol/row_cover.h` (nur Tests): `SQN_COVERS ("P2-4.6", "P2-4.7");` in einem Test sagt: Alle `CHECK`s ab hier bis zum nächsten `SQN_COVERS` oder `SQN_COVERS_END ();` gehören zu diesen Zeilen. Eine Zeile steht immer in **einer** Zeile Quelltext, damit `grep SQN_COVERS` die ganze Zuordnung zeigt (es gibt keine zweite Liste, die veralten kann). Kennung = `P<Phase>-<Nr>`, doppelte Nummern bekommen `a`, `b` (`P2-10.10a`).
- Jedes Testprogramm schreibt `build/product/rows/<test>.jsonl` (eine Zeile je Abschnitt: Zeilen, Datei, Zeile, Zahl der Prüfungen und Fehler). Die UI-Tests tragen die Sprache im Namen (`sqn_ui_tests_de`, `_en`).
- `sqn_auto_fill` (`tools/protocol/auto_fill.cpp`, C++ auf `ProtocolFile`, also dieselben Lese- und Schreibregeln wie das Testfenster) liest die Quellen und die Ergebnisse und trägt in die Spalte „Ergebnis“ ein: `auto ok (Datum, Test)`, `auto nok (Datum, Test, Datei:Zeile)` oder `auto: nicht gelaufen (Test)`.
  - **Nur** in leere Zellen oder Zellen mit `auto …`. Ein `ok`, `nok` oder jeder andere Wert von Dir und die Spalte „Notiz“ werden nie angefasst (Entscheidung 2). Gibt es einen Widerspruch (Du `ok`, Automatik `nok` oder umgekehrt), steht er als `DIFFERS` in der Ausgabe.
  - `auto ok` nur, wenn **alle** Abschnitte der Zeile gelaufen sind (bei den UI-Tests in beiden Sprachen) und **ohne** Fehler. Ein Testprogramm, das nicht lief (Live gesperrt, Entwickler-Build nur für 6.20, Abbruch), ergibt `auto: nicht gelaufen`, nie `auto ok`.
  - Schreiben ist atomar, mit demselben Zusammenführen wie das Testfenster, wenn jemand die Datei dazwischen ändert.
- `tools/live-test/cycle.sh`: letzter Schritt „protocol entries“, standardmäßig an, `--no-protocol` schaltet ihn ab. Er läuft nur nach einem Bauen mit `ctest` (die Ergebnisse sind frisch, `build/product/rows` wird vorher geleert) und druckt die Zusammenfassung. Live-Ergebnisse gehen seit Paket 3 in dieselben Dateien (Abschnitt 9).
- Neue `ctest`-Prüfungen: `sqn_auto_fill_tests` (Regeln, Beispiele) und `sqn_row_ids` (jede Kennung in den Quellen gibt es in einem Protokoll, ein Tippfehler deckte sonst still nichts ab; das war schon der erste Fund: siehe unten).
- **Fund beim Bauen:** Die Tabelle „10. Live-Marker“ im Protokoll hatte die Kopfzeile „Nr.“ (mit Punkt). `ProtocolFile` kannte nur „Nr“, darum fehlten 21 Zeilen (10.1 bis 10.20) im Testfenster. Behoben (beides gilt jetzt), mit Test.

**Zuordnung:** 77 der 78 A-Zeilen aus Phase 2 haben jetzt Abschnitte, dazu 6 neue Zeilen (7.13 bis 7.18, Macros auf Effekte, noch nicht im ersten Plan) und 6 Zeilen aus Phase 1 (1.4 zweite, 3.5–3.7, 4.3, 7.5–7.7, 7.8, 9.1–9.4). Die 3 anderen A-Zeilen aus Phase 1 (7.1–7.4/10.9, 8.1–8.4/8.7, 8.5–8.6) hängen an Host-Tests und Stimmen-Tests; die Zuordnung fehlt noch (Paket 2). Die eine A-Zeile aus Phase 2 ohne Kennung ist 6.5 (Skript). Welche Abschnitte zu welcher Zeile gehören, zeigt `grep -rn SQN_COVERS core/tests src`.

**Heraufgestuft:** 2.2, 7.6, 9.9, 6.17 (Test gab es schon) und 1.2 (Fix und Test kamen mit PR #104). **Herabgestuft von A auf B** (der Test deckt die Behauptung nicht): 1.3, 6.18, 6.19, 6.24, 8.1, 10.1, 10.6, 10.14, 10.17, 10.18. Die Gründe stehen in der Tabelle in Abschnitt 2. Zu 8.10 und 8.14 (bleiben B): `canvasTests` prüft das Verschieben mit Leertaste und dass der Canvas im verborgenen Zustand nicht läuft, aber nicht das Ziehen der leeren Fläche und nicht den Timer nach einem Tab-Wechsel.

**Ehrlich zur Tiefe:** Eine Zeile gilt als abgedeckt, wenn ein Abschnitt Prüfungen enthält, die die Behauptungen der Zeile prüfen. Ob „kein Knacken“ oder „klingt gleich“ wirklich so gemessen wird, wie Du es hören würdest, ist damit nicht bewiesen. Dort stehen Tests wie `maxJump` im Kern (größter Sprung zwischen Samples). Die Stichprobe unten soll genau das prüfen.

**Zahlen eines vollen Laufs** (`ctest`, Produkt-Build wie in CI, 22.12.2026): Auf einer Kopie der Protokolle ohne Deine Einträge: 87 Zeilen `auto ok` (81 aus Phase 2, 6 aus Phase 1), 0 `auto nok`, 1 `auto: nicht gelaufen` (6.20, das Testfenster gibt es nur im Entwickler-Build), 81 Zeilen von Hand. Mit Deinen Einträgen: nur die 6 leeren Zeilen 7.13–7.18 werden gefüllt, Deine 82 Einträge zu zugeordneten Zeilen bleiben unberührt, und es gibt keinen einzigen Widerspruch zwischen Deinen `ok` und der Automatik.

### Stichprobe für Dich (Entscheidung 8)

Bitte lies bei diesen 8 zufällig gezogenen Zeilen den Erwartet-Text und den genannten Testabschnitt nebeneinander und sag mir, ob der Test die Behauptung wirklich prüft:

| Zeile | Testabschnitt |
| --- | --- |
| 1.1 Theme wechseln, alles ändert sich | `ui_tests.cpp` bei „Switching: everything restyles“ und „Background and decoration“ (`themeTests`) |
| 6.25 Panik-Knopf bei 800×500 und 960×600 | `ui_tests.cpp` bei „The button: present, in the header“ (`panicTests`) |
| 7.5 Hall-Qualität umschalten, kein Knacken | `effects_tests.cpp`, `testSwitching` (Zeile „reverb quality“) |
| 8.6 Auf grauen Eingang loslassen | `ui_tests.cpp`, `canvasTests` Abschnitt „b) cables on a small patch“ |
| 9.10 Zoom 200 % auf kleinem Bildschirm | `ui_tests.cpp`, `windowTests` Abschnitt „the zoom: stored globally …“ |
| 10.15 Note-Off-Marke ziehen | `ui_tests.cpp`, `curveTraceTests` Abschnitt „the note-off marker: drag it …“ |
| 11.3 Amp aus, Stimme endet | `bypass_tests.cpp`, `voiceEndTest` |
| 11.8 Speichern/Laden, kein Undo durch Parameter | `bypass_tests.cpp`, `fileTest`, dazu `ui_tests.cpp` Abschnitt „slot on/off switch“ |

**Ergebnis (Maxx, 22.12.2026):** 1.1 und 9.10 reichen so. Die anderen sechs Lücken sind geschlossen:

| Zeile | Dazugekommen |
| --- | --- |
| 6.25 | Der Test war richtig, der Erwartet-Text ungenau: nur das Symbol gibt es in Fenstern schmaler als 1100 Punkte, also auch bei 960×600. Text berichtigt, Test prüft 1099 und 1100. |
| 7.5 | `testReverbQuality`: alle sechs Wechsel zwischen Niedrig, Normal, Hoch bei gehaltener Note und mitten im Ausklang (gemessen an dessen eigenem Pegel), das Ausblenden in 30 ms und „Hoch klingt dichter“ (Echodichte der Impulsantwort). **Fund:** Beim Wechsel mit gehaltener Note knackte der neue, leere Hall (Sprünge bis zum 8-Fachen); behoben, sein Eingang blendet jetzt mit ein. |
| 8.6 | Der Grund muss sichtbar sein (leer gilt nicht mehr), auch nach dem Auffrischen; dazu ein zweiter Grund (falscher Signaltyp). |
| 10.15 | Mehrere Zugschritte mit neu gerechneter Vorschau, bis 16 Beats, und der gespeicherte Wert kommt wie nach einem Neustart aus `settings.xml`. Ein Zug reicht nur bis zum Ende der Achse (Haltezeit + 1 Beat); für 8 oder 16 Beats fasst man die Marke mehrmals an. |
| 11.3 | Das Stimmenende wird in Millisekunden gemessen (höchstens 40) und klingt Sample für Sample wie ein Patch ohne Amp. |
| 11.8 | Host-Test (VST3 und AU): Projekt speichern und neu laden, anderen Patch laden, „Slot n On“ stimmt jeweils. UI-Test: dabei kein Undo-Eintrag durch die Parameter. |

**Regel ab jetzt:** Jede neue Protokollzeile bekommt beim Schreiben eine Klasse A bis D. Für A gehört ein `SQN_COVERS` in den Test; ohne ihn zeigt das Werkzeug die Zeile als „von Hand“, und `sqn_row_ids` fängt Tippfehler in den Kennungen.

## 8. Stand Paket 2: Lücken im Editor-Prozess und Render-Messungen (22.12.2026)

**Neu von B auf A** (je mit `SQN_COVERS`, die Spalte „Wie“ nennt den Test): Phase 2: 1.3, 5.1, 5.2, 6.6, 6.18, 6.19, 6.24, 7.1, 7.3, 7.12, 8.1, 8.10, 8.14, 9.13, 10.1, 10.6, 10.8, 10.14, 10.20, 11.6 (und 10.17, 10.18, die die Tabelle schon als A führte, haben jetzt Prüfungen, die ihren Erwartet-Text wirklich treffen: Vorschau und Marke bei ausgeschalteter Animation, Tooltips). Phase 1: 6.1–6.2 und 9.6; die schon als A geführten Zeilen 7.1–7.4/10.9, 8.1–8.4/8.7 und 8.5–8.6 haben jetzt ihre Kennung (Kern `sqn_sound_tests`, `sqn_voices_tests`, `sqn_measure_tests` und Host). **Neue Zählung: 111 A, 8 B, 8 C, 22 D.** Übrig als B: 3.4 (offene Spezifikationsfrage), 3.7 (Automation in Live), 7.8–7.11 und 11.7 (Live, Paket 3), 9.5 (Live-Set).

**Neue Werkzeuge und Tests**
- `sqn_ui_tests` (`gapTests`): echter Tastaturfokus im Testfenster, Tasten durch den Fensterpeer (6.6, 6.24); Rad und Klick auf Auswahlboxen (5.1, 5.2); Bildpunkt-Prüfungen für Legende, Halo und Abblendung (8.1, 10.6, 11.6); Zeitgeber-Prüfungen (8.14); bitgleiches Audio mit offenem Fenster und Zeit pro Block (10.8, 10.20). Nur die Auswahllisten (Popup) lassen sich im Testprozess nicht lange offen halten (der Prozess ist nicht im Vordergrund; das System schließt sie): geprüft wird, dass sie aufgehen und dass eine Auswahl wirkt.
- `ui::win::keepOnDisplays` (`WindowLayout.h`): die Regel „Fenster auf vorhandene Anzeigen setzen“, bisher im App-Fenster (`StandaloneApp.cpp`) eingebaut, jetzt eine reine Funktion, die dort aufgerufen wird. Dieselbe Regel wie vorher, nur testbar.
- **Hörmappe** (`sqn_fx_hoermappe`, ctest und Ziel `hoermappe_effekte`): rendert die Effekte mit Standardwerten auf Werks-Presets in WAV-Dateien nach `<build>/hoermappe-effekte/` (nicht im Repo), dazu `index.md` (deutsch) mit Messwerten. Sie prüft Pegelsprung beim Einschalten (< 1 dB), Klicks beim Einschalten bei gehaltenem Akkord, Hallschwanz, Delay-Echo, kein NaN. Damit sind 7.1 und 7.12 Regression, sobald Du die Klänge einmal beurteilt hast.
- Messungen im Kern: Chorus (Seitensignal, Wobbel-Frequenz, Bass mono), Delay (Ping-Pong, dumpfer pro Echo, Grenze), Filtertyp-Wechsel (kein Klick, neue Noten nehmen den neuen Typ), Arp mit vier Skalen (Tonhöhen, Gate, Akkord = Summe).

**Fund (eigener Fix-PR, nicht hier):** Schaltet man das Delay bei einem gehaltenen Ton ein, setzt das erste Echo hart nach 250 ms ein (Sprung 0,089 gegenüber 0,009 davor): Die Verzögerungsleitung wird nicht mit dem Einblenden gespeist. Hörbar als kleiner Knacks. Die Hörmappe meldet den Wert in `index.md` unter „Bekannte Befunde“, beurteilt ihn aber nicht.

**Erstbeurteilung Effekte (Maxx, 22.12.2026, Hörmappe als HTML-Seite):** Chorus, Delay, Hall-Menge passen; Hall natürlich (7.4); Qualität Normal als Standard; kein Pegelsprung (7.12). Damit sind 7.1 und 7.12 ab jetzt Regression: `sqn_fx_hoermappe` und die Kern-Messungen schlagen an, wenn sich Pegel, Klicks oder Schwänze ändern. Neu hören erst, wenn ein Standardwert absichtlich geändert wird.

## 9. Stand Paket 3: Live über `run.py` und Dev-Postfach (22.12.2026)

**Gebaut** (Zweig `test/package-3`):

- **Ergebnis je Zeile aus Live.** `tools/live-test/rowcover.py` ist das Python-Gegenstück zu `row_cover.h`: `SQN_COVERS ("P2-7.9")` am Zeilenanfang, `check (...)`, dieselben JSON-Zeilen in `build/product/rows/sqn_live_tests.jsonl`. `sqn_auto_fill` liest jetzt auch `*.py` (die Zeilennummer des Aufrufs ist die Kennung; der Name steht als Kommentar `# define SQN_ROWCOVER_NAME`). Eine Zeile ist nur `auto ok`, wenn ihre Prüfung lief und bestand: Lief Live nicht (Bildschirm gesperrt, kein Rack, kein Postfach), hat der Abschnitt keine Prüfung, und die Zeile steht auf `auto: nicht gelaufen`. Bricht eine Prüfung in der Mitte ab, zählt der ganze Abschnitt als nicht gelaufen (`SQN_COVERS_ABORT`), damit die schon bestandenen Prüfungen die Zeile nicht auf ok ziehen.
- **Dev-Postfach (Entscheidung 4).** `src/plugin/DevMailbox.{h,cpp}`, nur mit `SQN_DEV_TOOLS`: Der 30-Hz-Zeitgeber des Prozessors fragt alle 200 ms `<Nutzerordner>/dev/commands/*.json` ab (nur wenn der Ordner existiert; `run.py` legt ihn an) und antwortet nach `dev/results/`. Nur Dateien, kein Socket. Befehle: `ping`, `state`, `clear_ignored`, `host_param`, `set_param`, `load_patch` (nur Dateien in `dev/` oder im Repository), `bind`, `bind_fx`, `unbind`, `rename`. Der Audio-Thread berührt es nicht; die einzige Verbindung ist der schon vorhandene Zähler für ignorierte Automation, den der Zeitgeber auswertet. `sqn_dev_tools_guard` kennt jetzt zwei Marker und verlangt mit der Option beide, ohne sie keinen. `sqn_ui_tests` (`devMailboxTests`) prüft die Befehle, die Dateiabfrage und die Meldung ignorierter Automation. Fund: Der Nutzerordner liegt auf dem Mac unter `~/Library/Klirrwerk/SQN` (JUCEs `userApplicationDataDirectory`), nicht unter „Application Support“, wie der Kommentar in `UserSettings.h` sagt.
- **Rack mit Effekt-Reglern.** `tools/live-test/make_racks.py` baut aus Deinem Rack „SQN Test VST3“ das Rack „SQN Test FX VST3“ (daneben in der User Library): Die konfigurierte Parameterliste bekommt die 19 Effekt-Regler und „Slot 1 bis 8 On“ (VST3-ID = Hash der Host-ID, 31 Bit; an den IDs von m1, k1, xy_x, xy_y im gespeicherten Rack geprüft). Live nimmt die Datei an (34 Parameter in der LOM).
- **Neue Operationen im Remote Script `SQN_Test`:** `clip.envelope_info`, `track.duplicate`, `song.set` mit `automation_arm` und `session_record`. `cycle.sh` baut das Rack vor dem Live-Schritt, hält den Bildschirm mit `caffeinate` wach und meldet „Live N nok, M skipped“.

**Neu von B/C auf A:** 3.4, 3.7, 7.9, 7.11 (Phase 2) und 5.7 (Phase 1), Wie-Spalte siehe Tabelle. **Herabgestuft von B auf D** (mit dem Grund in der Tabelle; die prüfbaren Teile laufen als „(Teil)“ im Report, ohne Auto-Eintrag): 7.8 (Export-Dialog), 7.10 (Set-Datei und Neustart), 11.7 (Bedienung im Fenster als Automation aufnehmen). **Neue Zählung: 116 A, 1 B, 7 C, 25 D.** Übrig als B: Phase 1 9.5 (Set speichern und öffnen mit Name und Automation).

**Zu 3.4:** Die Zeile bekommt Test und Live-Prüfung, bleibt aber bei Maxx' `nok` stehen (nur er ändert es). Das Dev-Postfach prüft die Meldung auf Prozessor-Ebene (Live hat das Plugin-Fenster nicht offen); den Text und die Stelle in der Statuszeile prüft `sqn_ui_tests`.

## 10. Stand Paket 4: Bildergalerie mit Vergleichsbildern (22.12.2026)

**Gebaut** (Zweig `test/package-4-gallery`):

- **Aufnahme.** `tools/gallery/gallery.cpp` ist Teil von `sqn_ui_tests` (kein zweites Programm, keine zweite Übersetzung): `sqn_ui_tests <Repo> <Ausgabe> --gallery`, Sprache über `SQN_LANG`. Jedes Bild entsteht in einem frischen Prozessor mit frischem Editor, im Software-Renderer (`SoftwareImageType`, eigene Glyphen-Rasterung), mit festen gebündelten Schriften. **Bestimmt:** keine Animation, keine Echtzeit (die Live-Linie läuft über Audioblöcke, die Uhr der Kurven wird mit `setClockForTests` gesetzt), kein echtes Audio, kein Pumpen nach dem Audio (der Pegelzeiger fällt sonst mit der Wanduhr). **Jedes Bild wird zweimal gerendert**, beide müssen Pixel für Pixel gleich sein; sonst meldet die Galerie „nicht reproduzierbar“ und `ctest` schlägt fehl (das ist die einzige Art, wie die Galerie `ctest` rot macht).
- **Vergleich** (in C++, keine Python-Abhängigkeit): ein Pixel weicht ab, wenn ein Farbkanal um mehr als 6 von 255 abweicht; ein Bild weicht ab, wenn mehr als 0,02 % der Pixel (mindestens 12) abweichen. Das fängt eine Wort- oder Farbänderung (hunderte Pixel), nicht die Kantenrauschen der Schrift zwischen zwei Macs mit demselben Betriebssystem. Die Zahlen stehen in `gallery.cpp` (`kPixelTolerance`, `kMaxFraction`, `kMinPixels`) und auf der Seite. Eine andere Bildgröße gilt immer als abweichend.
- **Vergleichsbilder:** `tests/golden/macos-arm64/<de|en>/<id>.png`, im Repo (Entscheidung 4), kein Git LFS. **Plattform:** nur macOS auf Apple Silicon vergleicht; `ctest` führt die Galerie nur auf dem Mac aus (`if(APPLE)`), auf Linux und Windows gibt es sie nicht (Windows-Tests bleiben ohnehin zurückgestellt). Ein Bild gilt als **gleich**, **abweichend** oder **neu** (kein angenommenes Vergleichsbild: Erstbeurteilung offen).
- **Ausgabe:** `build/product/gallery/index.html` (Hörmappen-Muster, offline, kein Netzwerk). Je Ansicht ein Abschnitt (Gruppe), je Sprache darin: zu beurteilen sind nur **neue** und **abweichende** Bilder, Gleiche stehen eingeklappt. Abweichend: neu, Vergleichsbild und Abweichung (rosa) nebeneinander; Klick wechselt zwischen neu und alt. Je zu beurteilendem Bild „passt“ / „passt nicht“ und ein Notizfeld, gespeichert in `localStorage` (zum Bild gehört sein Inhalt: ändert sich das Bild, ist die Auswahl weg). „Ergebnis kopieren“ gibt Markdown mit den Listen „passt nicht“, „passt, übernehmen“ und „offen“. Daneben liegen `<lang>/new`, `/ref`, `/diff`.
- **Übernehmen (nie automatisch):** `python3 tools/gallery/accept.py --from-markdown ergebnis.md` übernimmt alle Zeilen `- passt: <lang>/<id>@<hash>`; ein Bild, das sich nach Deiner Beurteilung geändert hat (anderer Hash), wird abgelehnt. Weitere Formen: `all-new`, `all`, einzelne Namen, `--prune` (verwaiste Vergleichsbilder), `--dry-run`. Die PNG werden dabei verlustfrei neu gepackt (zlib 9, spart etwa 10 %). `cycle.sh` und `ctest` schreiben nie nach `tests/golden`.
- **Aufruf:** `cmake --build build/product --target gallery` (beide Sprachen, schreibt die Seite) oder `ctest -R sqn_gallery` (läuft auch im normalen `ctest`). `tools/live-test/cycle.sh --gallery`: rendert die Galerie neu, druckt die Zusammenfassung und öffnet die Seite, wenn es etwas zu beurteilen gibt.
- **Protokollzeilen:** `SQN_COVERS` in `gallery.cpp` (Test `sqn_gallery`, Varianten `de` und `en`, `defaultVariants` kennt ihn; Test in `auto_fill_test`). Eine Zeile ist nur `auto ok`, wenn **alle** Bilder ihrer Gruppen in beiden Sprachen gleich ihrem angenommenen Vergleichsbild sind. Ein Bild ohne angenommenes Vergleichsbild setzt die Gruppe auf „nicht gelaufen“ (`auto: nicht gelaufen (sqn_gallery)`), nie auf ok; ein abweichendes Bild ist `auto nok` mit `gallery.cpp:<Zeile>`. Abgedeckt: 8.13, 9.14, 9.15, 10.7, 10.19. Die A-Zeilen mit Aussehensanteil (zum Beispiel 10.21, 10.22, 4.13/4.14, 1.1) tragen **keine** Galerie-Kennung (sonst würden sie ohne Galerielauf auf „nicht gelaufen“ fallen), ihre Bilder stehen aber in der Galerie und fangen jede Änderung.

### Die Matrix

**Zusammen 66 Bilder** (52 deutsch, 14 englisch), **8,5 MB** wie gerendert, etwa **7,5 MB** nach dem Neupacken beim Übernehmen. Das ist mehr als die Schätzung von 1 bis 3 MB für 40 bis 60 Bilder oben in Abschnitt 4 (d): Die Bilder sind Vollbilder mit Leuchten und feiner Schrift (100 bis 230 KB), die Legenden-Liste in voller Höhe hat allein 1 MB, und 9.14 verlangt sechs Bilder mit 1600×1000 Pixeln. Wenn Dir das zu viel ist: Legenden-Liste und die 1400×900-Bilder sind die ersten Kandidaten zum Streichen. Ein Lauf rendert alle Bilder doppelt und braucht etwa 12 s (de) plus 3 s (en).

Deutsch ist die volle Matrix, Englisch nur, was Text trägt (jede Gruppe mit Protokollzeile hat mindestens ein englisches Bild). Gleiche Bilder in zwei Gruppen werden nur einmal gerendert. Industrial hat kein Leuchten (Stärke 0): ein Bild je Ansicht. Pixelmaßstab = Zoom (100 % = 1 Pixel je Punkt); eine Gruppe prüft zusätzlich 2 Pixel je Punkt (Retina).

| Gruppe | Zeilen | Bilder (de / en) | Inhalt |
| --- | --- | --- | --- |
| `tabs` | | 12 / 3 | alle 6 Reiter in Neon Cyber, Klang, Effekte und Canvas in Industrial und Oszilloskop; 960×600, 100 %, Leuchten Voll |
| `canvas-themes` | 8.13 | 3 / 2 | Canvas in den drei Themes (dieselben Bilder wie in `tabs`) |
| `sizes` | | 5 / 1 | 800×500 (Klang, Effekte, Canvas), 1400×900 (Klang, Canvas) |
| `small-200` | 9.14 | 6 / 2 | alle 6 Reiter bei 800×500 und 200 % (1600×1000 Pixel) |
| `zoom-steps` | | 2 / 0 | Klang und Canvas bei 800×500 und 150 % |
| `zoom150-glow` | 9.15 | 5 / 1 | Klang bei 150 %: Neon Cyber und Oszilloskop mit Leuchten Schwach und Voll, Industrial |
| `held-note` | 10.7, 10.19 | 5 / 1 | gehaltene Note (Live-Linie, abgedunkelte Vorschau, Marke) in den drei Themes, Leuchten Voll und Aus (Industrial ohne Leuchten: ein Bild) |
| `envelope` | | 3 / 0 | dieselbe Hüllkurve ohne Note |
| `curves` | | 4 / 1 | die größere Kurve in allen acht Rollen (Liste in voller Höhe, Fenster 800×500 und 960×600) |
| `legend` | | 4 / 1 | Legenden aller Rollen (Liste in voller Höhe nur Deutsch), Fenster mit Legenden |
| `overlays` | | 5 / 3 | Startauswahl, Hilfeseite, Fehlermeldung |
| `retina` | | 1 / 0 | Klang mit 2 Pixeln je Punkt |

Nicht dabei: Menüs und Auswahllisten (Popup-Fenster des Systems lassen sich im Testprozess nicht still rendern), das Dialogfenster „Über“ und die Audio-Einstellungen der App (nur im Standalone, Paket 5). Die Zeile 9.14 prüft das Layout schon `windowTests`; die Galerie fügt „scharf, lesbar“ hinzu.

### Erstbeurteilung und was jetzt offen ist

**Erstbeurteilung (Maxx, 22.12.2026):** Alle 66 Bilder passen und sind als Vergleichsbilder im Repo (etwa 7,5 MB, von Maxx freigegeben). Ablauf für neue oder geänderte Bilder: `cmake --build build/product --target gallery`, Seite öffnen, beurteilen, „Ergebnis kopieren“, in eine Datei, `accept.py --from-markdown`, Bilder in den Zweig committen.

## Stand: Klanglücken aus der Durchsicht (22.12.2026)

Zweig `test/audio-gaps`. Aus dem Vergleich „Erwartet“ gegen Tests die Zeilen, bei denen der Klang nicht gemessen war. Jede neue Prüfung ist einmal mit einem absichtlich eingebauten Fehler rot geworden.

| Zeile | Neu gemessen |
| --- | --- |
| P2-7.7 | Effekt bei gehaltenem Ton **einschalten** (Hall in allen drei Qualitäten und Chorus, Mix 100 % und Standard) |
| P2-11.2 | Filter, Shaper, Gate, Amp, Pitch und Note-Index bei gehaltener Note aus **und** wieder ein. Bei Pitch und Note-Index zählt der Knick (zweite Differenz): ein harter Tonhöhenwechsel springt nicht |
| P2-7.13, 7.15 | „Reverb Mix“ am Macro: bei 0 / 0,5 / 1 klingt es wie der fest eingestellte Mix |
| P2-7.16 | „Reverb On“ und „Delay Note“ über den Macro-Weg: kein Knacken, Echos bleiben bei 220 Hz |
| P2-7.2 | Notenwert wechseln ändert die Echo-Tonhöhe nicht; 1/8 und 1/4. bei 120 und 90 BPM |
| P2-7.17 | Speichern und Laden (Macro-Werte, Bindungen, gleicher Klang); Patch-Wechsel mit anderen Bindungen bei klingender Note |
| 2.8 (Live-Skript) | Master und K1 stehen für die Pegelmessung auf den Werten von „Init“, danach wieder wie im Rack. **In Live noch nicht gelaufen**, nur gegen die Attrappe |

**Befunde (behoben):**

1. **Hall und Chorus knackten beim Einschalten** bei gehaltenem Ton: größter Sprung bis 8,3-fach (Hall Niedrig, Mix 100 %) und 7,9-fach (Chorus) gegenüber dem Ton selbst, bei Standard-Mix 1,5- bis 3-fach. Jetzt 0,9- bis 1,1-fach. Ursache: Der leere Effekt gab sein erstes Echo erst nach der Blende aus. Jetzt blendet bei allen drei Effekten der Eingang mit ein (wie zuvor nur beim Delay).
2. **Preset-Wechsel, das einen Effekt ausschaltet:** Der Eingang wurde hart abgeschnitten, der Schnitt kam aus den Puffern als Knacken zurück. Jetzt blendet er in 50 ms aus (SPEC-effekte Abschnitt 5 angepasst, **bitte bestätigen**).
3. **Preset-Wechsel zurück, solange der Effekt noch ausklingt:** Das trockene Signal sprang von voller Lautstärke auf den Mix-Wert. Jetzt geht es weich.

Der eingeschwungene Klang ist in allen drei Fällen unverändert; die Referenz-Prüfsummen bleiben gleich. **Grenze der Messung:** Beim Patch-Wechsel erlaubt die Prüfung den kleinen Knick, mit dem der 20-ms-Glätter von Mix und trockenem Signal ohnehin anfängt (bis etwa 2,3-fach eines sauberen Sinus; die Fehler oben lagen bei 76- bis 550-fach).

## Stand: Oberflächenlücken aus der Durchsicht (22.12.2026)

Eine Durchsicht hat die Protokollzeilen („Erwartet“) mit den Tests verglichen, die sie laut `SQN_COVERS` belegen. Hier stehen die Zeilen an der Oberfläche (Zweig `test/ui-gaps`); die Audio- und Effektzeilen laufen getrennt. Die Spalten „Ergebnis“ und „Notiz“ der Protokolle sind unverändert.

| Zeile | Neu geprüft |
| --- | --- |
| P1-9.1–9.4 | Speichern und Laden ab der Datei, die der Dialog liefert: Inhalt lesbar, Endung, geladener Patch klingt wie gespeichert, ein Rückgängig bringt Kick; kaputte, halbe, zu große und fehlende Datei melden sich im Editor, der Patch bleibt; ein gescheitertes Schreiben (Ordner gesperrt, „Platte voll“) lässt die alte Datei stehen (nur macOS/Linux). |
| P1-3.5–3.7 | Roter Unterstrich: Zeichenbereich und gezeichnete Linie, nach der Korrektur weg. |
| P2-2.1 | Tooltips (Kopfzeile, Regler, Macro) wechseln sofort in beiden offenen Editoren. |
| P2-3.7 | Morph-Regler und XY-Punkt folgen den Host-Parametern; ein Sprung der Automation macht keinen Sprung im Audio. |
| P2-6.15 | Standardordner `Sine Qua Non` im Musikordner (nur gelesen) und Dateiname `SQN <Datum> <Zeit>.wav`. |
| P2-6.16 | Menüeintrag, Übernehmen des gewählten Ordners, nächste Aufnahme dorthin, abgebrochener Dialog, Knopf in den Einstellungen. |
| P2-7.14 | Ein Zug ist **genau** ein Rückgängig-Schritt; Enden und ganzer Balken auch mit Mausereignissen. |
| P2-9.12 | Die gezogene Größe wird von selbst gespeichert (Timer und Schließen); ein Anpassen an den Bildschirm nicht. |
| P2-9.13 | App-Fenster: Position und Größe über Schließen und Öffnen, und zurück auf den Bildschirm, wenn der Monitor fehlt. |
| P2-10.9 | Mit einem Host bei 60 und 200 BPM steht der Punkt nach gleich vielen Sekunden an derselben Stelle. |
| P2-10.19 | Neue Galerie-Gruppe `ended-note` (5 deutsche, 1 englisches Bild): fertige Linie und Ende-Marke. |
| P2-9.14 | Galerie-Gruppe `small-200` um Hilfe, Vervollständigung, Vorlagenwahl und App (Leiste, Klaviatur) erweitert. |
| P2-10.21 | Kennung aus `SQN_COVERS` genommen: „gut einstellbar“ und „lesbar“ beurteilt Maxx. Die Prüfungen bleiben. |

**Gefundene Fehler (behoben):** (1) Lief das Speichern einer Patch-Datei mitten im Schreiben gegen eine volle Platte, ersetzte die abgeschnittene Datei die alte (`File::replaceWithData`). (2) Die Audio-Einstellungen der App zeigten nach „Ordner wählen“ weiter den alten Aufnahme-Ordner.

**Testbar gemacht:** Laden und Speichern nehmen eine Datei entgegen, der Ordner-Dialog der Aufnahme ist austauschbar, das App-Fenster steht in `src/plugin/AppWindow.h`.

**Bleibt unbewiesen:** die System-Dateidialoge selbst (auch, dass die Menüeinträge sie öffnen), Beenden und Neustart der echten App (`SqnStandaloneApp` ruft das Speichern auf), Automation durch Live selbst (Live-Skript), Aussehen und Lesbarkeit der neuen Bilder, bis Maxx sie beurteilt hat.

### Die kleinen Lücken (23.12.2026)

Die zurückgestellten Zeilen sind abgearbeitet (Zweig `test/small-gaps`). „Belegt“ heißt: eine neue Prüfung, die bei einem eingebauten Fehler rot wird.

| Zeile | Ergebnis |
| --- | --- |
| P2-6.8 | War schon belegt: `sustain()` liest den Zustand des Knopfs „Halten“. Keine neue Prüfung. |
| P1-1.4b | Belegt: Text der Größen-Einblendung beim Ändern, sie wird gezeichnet; das Fenster muss dafür sichtbar sein. |
| P2-10.12 | Belegt: die fertige Linie ist abgedunkelt, an der Ende-Marke steht das Wort (Pixel). |
| P2-10.5 | Belegt: ein neuer `ThemeManager` liest „Kurven animieren: aus“ wieder ein. |
| P2-8.2 | Belegt: Tastaturfokus im Formelfeld des doppelt geklickten Slots, das Feld ist sichtbar. |
| P2-8.4 | Belegt: mit dem Kabel ändert sich der Pegel. |
| P2-8.5 | Belegt: nach dem Löschen bringt genau ein Rückgängig Formel und Kabel zurück. |
| P2-8.7 | Belegt: die Auswahlbox „Tonhöhe von“ der Slot-Zeile folgt. |
| P2-8.10 | Belegt: bei gehaltener Leertaste verschiebt ein Zug auf einem Knoten die Ansicht (Tastaturzustand ersetzt, die echte Taste nicht). |
| P2-8.13 | Neue Galerie-Gruppe `canvas-selected` (gewählter Knoten; Industrial mit Streifen). Die Bilder beurteilt Maxx; die angenommene Gruppe ist unverändert. |
| P2-4.10 | Belegt: Folge Osc → Shaper → Amp, Ausgangstext je Rolle. |
| P2-4.11 | Belegt: die Begründung hinter „keine“ (erster Slot, Note-Index). |
| P2-4.9 | Belegt: die Überschriften „Eingänge“ und „Ausgang“. |
| P2-5.2 | **Nicht umgesetzt:** Der Klick in die aufgeklappte Liste läuft über ein System-Fenster, das im Testprozess sofort wieder zugeht. Öffnen der Liste und die Wirkung der Wahl sind geprüft, das Wählen selbst ist JUCE. |
| P2-6.2 | Belegt: der Knopf wird gedrückt und öffnet die Einstellungen. |
| P2-6.7 | Belegt: Text der Oktav-Anzeige, Schalter „Computertastatur“ aus und an. |
| P2-6.9 | Belegt: der Pegel folgt dem Mod-Schieber. |
| P2-6.13 | Belegt: nach dem Löschen bewegt der alte Controller nichts mehr. |
| P2-6.19 | Belegt: die neu geöffnete Vorlagenwahl ist in der neuen Sprache. |
| P2-6.22 | Belegt: Statuszeile nach Panik; im Kern ist es schon nach 40 ms unter -68 dB. |
| P2-7.15 | Belegt im Audio: Schreiben des gebundenen Werts ändert nichts, nach dem Lösen wirkt er. |
| P2-7.18 | Belegt: bei der angezeigten Hz-Zahl sind die Echos um 3 dB leiser, MIDI-Learn an beiden Grenzfrequenzen, feste Endwerte. |
| P2-9.4 | Belegt: die vier Auflösungen bei 100, 150 und 200 % (an gesetzter Bildschirmfläche, nicht an echten Monitoren). |
| P2-10.4 | Belegt: leiser Ton leuchtet weniger, ohne Ton ist die Kurve wie vorher. |
| P2-10.8 | Belegt: Fenster bei gehaltenen Noten geschlossen und wieder geöffnet, das Audio ist Sample für Sample gleich. |
| P2-10.10a | Belegt: der Pegel folgt schon während des Ziehens am Sustain-Griff. |
| P2-10.10b | Belegt: die Live-Linie ist in allen drei Themes in der Akzentfarbe. |
| P2-10.18 | Belegt: Haupttext und Zusatz zur Live-Linie, das „oder“ ist weg. |
| P2-10.22 | Belegt: ein Griff lässt sich während des Abdunkelns ziehen. |
| P2-11.1 | Belegt: die Formel bleibt beim Ausschalten stehen. |
| P1-6.1–6.2 | Belegt: beim neunten Ton entsteht im Audio kein größerer Sprung als vorher (schweres Patch). |
| P1-7.5–7.7 | Belegt: Polyphonie 32 und 1 mit mehr Tasten als Stimmen. |

Weiterhin nicht automatisch belegbar: die echte Leertaste, echte Monitore und Skalierungen, die Liste einer Auswahlbox, Aussehen und Lesbarkeit der neuen Bilder.
