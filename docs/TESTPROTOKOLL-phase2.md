# Testprotokoll Phase 2: Sine Qua Non – Formel-Synthesizer

Stand: 20.12.2026. Handtests der Phase 2 „Morph und Oberfläche“ (`docs/PLAN-phase2.md`). Zuerst **Ableton Live** (VST3), am Ende der Phase **Logic Pro** (AU) und die Standalone-App. Apple Silicon, kein Windows.
Die Tabellen haben dieselben Spalten wie im Protokoll von Phase 1. Trage das Ergebnis in „Ergebnis“ ein (`ok` oder `nok`), Auffälligkeiten in „Notiz“. Bei `nok` bitte Schritt, Host und was Du gesehen oder gehört hast notieren.

**Mit dem Testfenster:** Im Entwickler-Build (`SQN_DEV_TOOLS=ON`, setzt `tools/live-test/cycle.sh`) öffnet Zahnrad-Menü, „Testfenster öffnen“ ein kleines Fenster, das vor dem Plugin bleibt. Es zeigt diese Zeilen mit `ok` / `nok` und Notiz und schreibt in diese Datei zurück. Von Hand in der Datei geht weiterhin.

## Was automatisch läuft (nicht von Hand)

| Prüfung | Wo |
| --- | --- |
| Sustain-Pedal (CC 64) und Modulationsrad (CC 1), CC 120, 121, 123 | `sqn_host_tests` und Kern-Tests. Maxx hat keine Hardware dafür; von Hand nur in der Standalone-App (Paket 10, Schieber und Schalter) |
| Layout 800×500 bis 960×600, Texte in Deutsch und Englisch, Theme-Wechsel, Sprachwahl im Zahnrad-Menü (Logik), Makro-Bindung, Vorlagenwahl, Slot-Status, Morph-Regler, Formel-Vervollständigung (Logik) | `sqn_ui_tests`, Bilder als CI-Artefakt `ui-shots` |
| Parameter-IDs, Morph und XY-Pad im Host geladen | `sqn_host_tests` |

Was die Tests nicht erreichen: echtes Aussehen, Tastatur und Fokus im Host, Maus und Mausrad, Hören.

## 1. Themes und Leuchten (Paket 3)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 1.1 | Kopfzeile, Theme-Menü: nacheinander Neon Cyber, Industrial, Oszilloskop wählen | Farben, Schrift und Formen wechseln sofort im ganzen Fenster, nichts bleibt in den alten Farben | | |
| 1.2 | Theme-Menü, Leuchten: Aus, Schwach, Voll | Leuchten an Reglern und Kurven ändert sich, bei „Aus“ ist nichts mehr zu sehen; die Wahl gilt für alle Themes | | |
| 1.3 | Fenster schließen und wieder öffnen, Live neu starten | Theme und Leuchten sind wie zuletzt gewählt | | |

## 2. Sprache (Paket 4)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 2.1 | Zahnrad-Menü: Deutsch, English, System | Alle Texte wechseln sofort, auch Tooltips und Hinweise; „System“ nimmt die Systemsprache | | |
| 2.2 | Zweite Instanz öffnen, Sprache in der ersten ändern | Die zweite Instanz übernimmt die Sprache (gilt für alle Instanzen) | | |

## 3. Einfach-Ansicht (Paket 5)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 3.1 | Rechtsklick auf einen Regler, an ein Macro binden | Regler ist gebunden, die Bindung ist sichtbar | | |
| 3.2 | Macro-Lernen: Regler wählen, dann Macro bewegen | Der Regler wird an das bewegte Macro gebunden | | |
| 3.3 | Gebundenen Regler ansehen | Bereichsbalken zeigt den Bereich; Hinweis zum gesteuerten Regler (das Macro hat Vorrang) | | |
| 3.4 | Gebundenen Regler automatisieren (Live) | Hinweis „Automation ruht“ erscheint | | |
| 3.5 | Leerer Start: Vorlagen-Auswahl | Vorlage wählen lädt den passenden Patch, Klang ist sofort da | | |
| 3.6 | Statusanzeige je Slot, Formel mit Fehler tippen und beheben | Status wechselt zwischen ok und Fehler, Fehler mit ID und Hilfeseite | | |
| 3.7 | Tab „Morph“: Morph-Regler und XY-Pad bewegen, Automation in Live | Klang ändert sich glatt, kein Knacken, Regler folgt der Automation | | |
| 3.8 | Knöpfe „Zurück“ und „Wieder“ in der Kopfzeile | Rückgängig und Wiederholen wirken wie Cmd+Z | | |

## 4. Formeleditor (Paket 6)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 4.1 | Im Formelfeld `si` tippen, mit **Tab** übernehmen (Live, VST3) | Vorschlag wird übernommen, der Fokus bleibt im Formelfeld und springt nicht zu Live (Fix PR #80) | ok | Maxx, 20.12.2026, nach PR #80 |
| 4.2 | Vorschlag mit **Enter** übernehmen (Live) | Vorschlag wird übernommen, kein Zeilenumbruch | | |
| 4.3 | Vorschlagsliste mit **Esc** schließen | Liste verschwindet, Text bleibt, Esc geht nicht an Live | | |
| 4.4 | Hinter einem Funktionsnamen die Klammer öffnen, z. B. `clamp(` | Argument-Hinweis zeigt die Argumente, das aktuelle ist hervorgehoben | | |
| 4.5 | Mauszeiger über einen Funktionsnamen | Hinweis mit Einheit und „Cmd-Klick oder F1 öffnet die Hilfeseite“ | | |
| 4.6 | **Cmd-Klick** auf einen Funktionsnamen | Hilfeseite der Funktion öffnet | ok | Maxx, 20.12.2026, Live |
| 4.7 | Cursor im Funktionsnamen, **F1** | Hilfeseite der Funktion öffnet | ok | Maxx, 20.12.2026, Live |
| 4.8 | Tab „Funktionen“: suchen, Zeile anklicken | Liste filtert, Klick fügt die Funktion in die Formel ein; Funktionen, die für die Rolle nicht gelten, sind abgesetzt | | |

## 5. Bedienung (Paket 13)

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 5.1 | Mauszeiger über eine Auswahlbox (z. B. Modus), Mausrad drehen | Die Auswahl ändert sich **nicht**, das Rad scrollt das Fenster | | |
| 5.2 | Auswahlbox anklicken und eine Zeile wählen | Funktioniert wie gewohnt | | |

## 6. Standalone-App (Paket 10)

Die App liegt im Build unter `src/plugin/sqn_plugin_artefacts/Release/Standalone/Sine Qua Non.app`. Mit `SQN_DEV_TOOLS=ON` gebaut hat sie auch das Testfenster (Zahnrad-Menü).

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 6.1 | App starten, ohne Anleitung: Ausgang wählen, auf der Computertastatur spielen (A S D F G H J K L, W E T Z U) | Beim ersten Start erscheint die Vorlagen-Auswahl, Tasten klingen sofort, die Bildschirm-Klaviatur leuchtet mit | | |
| 6.2 | App mit abgezogenem Audiogerät oder ohne MIDI-Gerät starten | Kein Absturz; Knopf „Kein Audioausgang gewählt“ führt zu den Einstellungen | | |
| 6.3 | Audio und MIDI öffnen: Ausgang, Samplerate, Puffergröße wählen, App beenden und neu starten | Auswahl bleibt erhalten; die Texte des Dialogs sind in der gewählten Sprache | | |
| 6.4 | Kopfhörer oder USB-Interface im Betrieb abziehen und wieder anstecken | Kein Absturz, Meldung in der Statuszeile; nach dem Anstecken wieder Ton oder Weg über „Audio und MIDI“ | | |
| 6.5 | Beim ersten Start prüfen, ob macOS nach dem Mikrofon fragt | Es fragt nicht | | |
| 6.6 | Tippen in einem Formelfeld (z. B. `a`, `s`, `d`) | Es erscheinen Buchstaben, es klingt kein Ton; danach Klick auf den Hintergrund, Tasten spielen wieder | | |
| 6.7 | Y und X drücken; Schalter „Computertastatur“ aus und an | Oktave ändert sich (Anzeige); aus: Tasten spielen nicht mehr | | |
| 6.8 | Leertaste drücken, Taste spielen und loslassen, Leertaste noch mal | Ton hält, solange „Halten“ an ist; Schalter folgt der Leertaste | | |
| 6.9 | Mod-Schieber ziehen (mit einem Patch, der `modwheel` liest); Pitch-Rad ziehen und loslassen | Klang folgt dem Schieber; Pitch federt zurück | | |
| 6.10 | Tempo auf 100 BPM stellen, „Start“ drücken, später „Stopp“ | Beat-Anzeige zählt bei Start ab 0 im Tempo, bleibt nach Stopp nicht stehen; ein Arpeggio-Preset folgt dem Tempo | | |
| 6.11 | Fünfmal im Takt auf „Tap“ klicken | Tempo übernimmt den Takt; nach 2 s Pause beginnt eine neue Reihe | | |
| 6.12 | Rechtsklick auf Macro M1: „MIDI-Learn“, dann Regler am Controller bewegen | Statuszeile nennt den Controller; Macro folgt dem Regler; nach Neustart gilt die Zuordnung noch | | |
| 6.13 | Rechtsklick auf M1: „MIDI-Zuordnung löschen“; Zahnrad: „Alle MIDI-Zuordnungen löschen“ | Regler bewegt das Macro nicht mehr | | |
| 6.14 | Esc während MIDI-Learn | „MIDI-Learn abgebrochen“, nichts zugeordnet | | |
| 6.15 | „Aufnehmen“, spielen, „Aufnahme stoppen“ | Datei `SQN …wav` in `~/Musik/Sine Qua Non`; Name in der Statuszeile; in einem Audioprogramm 24 Bit, stereo, klingt wie gehört | | |
| 6.16 | Aufnahme-Ordner im Zahnrad-Menü ändern, erneut aufnehmen | Datei liegt im gewählten Ordner | | |
| 6.17 | Samplerate im Dialog „Audio und MIDI“ während der Aufnahme ändern | Aufnahme endet mit Meldung, Datei ist abspielbar | | |
| 6.18 | Zahnrad: „Über Sine Qua Non …“ | Name, Version, Commit, Quellcode-Link, Lizenz | | |
| 6.19 | Sprache auf English stellen | Leiste, Klaviatur, Menüs und Auswahldialog wechseln sofort (Dialog beim nächsten Öffnen) | | |
| 6.20 | Entwickler-Build: Zahnrad-Menü „Testfenster“ öffnen | Testfenster erscheint vor der App und schreibt ins Protokoll | | |
