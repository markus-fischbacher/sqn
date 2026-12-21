# Testprotokoll Phase 2: Sine Qua Non – Formel-Synthesizer

Stand: 21.12.2026. Handtests der Phase 2 „Morph und Oberfläche“ (`docs/PLAN-phase2.md`). Zuerst **Ableton Live** (VST3), am Ende der Phase **Logic Pro** (AU) und die Standalone-App. Apple Silicon, kein Windows.
Die Tabellen haben dieselben Spalten wie im Protokoll von Phase 1. Trage das Ergebnis in „Ergebnis“ ein (`ok` oder `nok`), Auffälligkeiten in „Notiz“. Bei `nok` bitte Schritt, Host und was Du gesehen oder gehört hast notieren.

**Mit dem Testfenster:** Im Entwickler-Build (`SQN_DEV_TOOLS=ON`, setzt `tools/live-test/cycle.sh`) öffnet Zahnrad-Menü, „Testfenster öffnen“ ein kleines Fenster, das vor dem Plugin bleibt. Es zeigt diese Zeilen mit `ok` / `nok` und Notiz und schreibt in diese Datei zurück. Von Hand in der Datei geht weiterhin.

## Was automatisch läuft (nicht von Hand)

| Prüfung | Wo |
| --- | --- |
| Sustain-Pedal (CC 64) und Modulationsrad (CC 1), CC 120, 121, 123 | `sqn_host_tests` und Kern-Tests. Maxx hat keine Hardware dafür; von Hand nur in der Standalone-App (Paket 10, Schieber und Schalter) |
| Layout 800×500 bis 960×600, Texte in Deutsch und Englisch, Theme-Wechsel, Sprachwahl im Zahnrad-Menü (Logik), Makro-Bindung, Vorlagenwahl, Slot-Status, Morph-Regler, Formel-Vervollständigung (Logik) | `sqn_ui_tests`, Bilder als CI-Artefakt `ui-shots` |
| Parameter-IDs, Morph und XY-Pad im Host geladen; 19 Effekt-Regler (Namen, Schalter, Texte), Schwanzlänge, Hall klingt nach dem Notenende, gleiche Samples für jede Blockgröße, Tab „Effekte“ | `sqn_host_tests`, `sqn_effects_tests`, `sqn_ui_tests` |

| Fenster (Paket 9): kompaktes Layout mit Umschaltpunkt und Hysterese, alle sechs Tabs bei 800×500, 960×600 und 1280×800 mit Zoom 100, 150 und 200 % (nichts überlappt, nichts abgeschnitten, Mindestgröße der Bedienelemente), Zoom speichern und wiederherstellen, kleiner Monitor begrenzt Zoom und Größe und gibt sie auf einem großen wieder frei, Fenstergröße speichern und wiederherstellen, Glow-Bild in der Pixeldichte 1, 1,5 und 2 und neu beim Wechsel, Hilfe, Vervollständigung, Vorlagenwahl und App-Leiste in der kompakten Größe | `sqn_ui_tests`, Bilder (alle Tabs bei 800×500 mit 100, 150 und 200 % Monitor-Skalierung, in drei Themes und zwei Sprachen) als CI-Artefakt `ui-shots` |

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
| 3.4 | Gebundenen Regler automatisieren (Live) | Hinweis „Automation ruht, solange M1 steuert.“ steht sichtbar unter der Zeile des Reglers; bewegt die Automation den Regler, erscheint zusätzlich (höchstens alle 2 s) die Meldung „K1: Automation ruht, solange M1 steuert.“ in der Statuszeile (gilt auch für gebundene Effekt-Regler) | | |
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
| 4.9 | Slot-Kopfzeile: Schalter „Legende“ klicken (Live, VST3; ebenso Standalone-App) | Unter der Formel erscheint eine Tafel „Eingänge“ und „Ausgang“; der Slot wird höher, die Slots darunter rücken nach; zweiter Klick versteckt sie wieder | | |
| 4.10 | Die Rolle eines Slots wechseln, solange die Legende offen ist (Osc → Shaper → Amp) | Die Tafel ändert sich sofort: `ph` nur bei Osc, `x` nur beim Shaper, der Ausgangstext passt zur Rolle | | |
| 4.11 | Legende im dritten oder vierten Slot öffnen | Eine Zeile je Slot davor (`s1`, `s2` …) mit Rolle und Name; im ersten Slot steht „keine“; im Note-Index-Slot ebenfalls „keine“ mit Grund | | |
| 4.12 | In der Legende auf einen Namen klicken (z. B. `freq`), danach Cmd+Z | Der Name steht an der Cursor-Stelle in der Formel; Rückgängig nimmt ihn mit einem Schritt wieder heraus | | |
| 4.13 | Zahnrad-Menü: „Legenden immer zeigen“ einschalten, dann bei einem Slot „Legende“ ausschalten, Fenster schließen und neu öffnen | Alle Slots zeigen die Legende, der eine bleibt versteckt; nach dem Neuöffnen zeigen wieder alle die Legende (Haken im Menü bleibt) | | |
| 4.14 | Fenster auf 800×500 ziehen, Legenden aller Slots offen, Deutsch und Englisch | Nichts abgeschnitten oder überlappt, die Liste scrollt, die Texte sind für Dich (ohne Synth-Wissen) verständlich | | |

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
| 6.10 | Tempo auf 100 BPM stellen; (App läuft schon) „Stopp“ drücken, dann „Start“ | App öffnet mit laufendem Beat; „Stopp“ friert die Beat-Anzeige und das Arpeggio ein; „Start“ zählt wieder ab 0 im Tempo; ein Arpeggio-Preset folgt dem Tempo | | |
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
| 6.21 | **Panik (Standalone-App):** Amp-Formel auf `1` stellen (das hat die Testperson gemacht), ein paar Tasten spielen und loslassen | Statuszeile zeigt die gelbe Warnung SQN-P040 („Amp fällt nach dem Loslassen nicht ab …“), Knopf „?“ öffnet die Hilfeseite; die Noten klingen weiter und stapeln sich (so gewollt, das ist die Ursache) | | |
| 6.22 | Kopfzeile, Knopf „Panik“ (Rechteck-Symbol): klicken, während Noten hängen, Hall und Delay an | Alle Noten sind sofort still (kein Knacken), der Hall- und Delay-Schwanz ist nach etwa 30 ms weg; Statuszeile „Panik: alle Noten und Effekt-Schwänze gestoppt.“ | | |
| 6.23 | Computertasten gedrückt halten (A), Leertaste (Halten an), dann Esc | Wie 6.22; das Halten-Symbol geht aus; die noch gedrückte Taste startet nach dem Loslassen nichts neu; danach spielen die Tasten normal | | |
| 6.24 | Ins Formelfeld klicken, Esc drücken | Esc löst **keine** Panik aus (gilt im Feld); erst nach Klick außerhalb des Felds wirkt Esc als Panik | | |
| 6.25 | Panik-Knopf bei 800×500 und 960×600 ansehen, jeweils mit dem Zeiger darüber | Knopf sichtbar, mindestens 18 Punkte groß, nichts überlappt (der Master-Regler wird schmaler); Tooltip erklärt, dass Noten und Effekt-Schwänze sofort stoppen; unter 960×600 nur das Symbol | | |
| 6.26 | Plugin (Live, VST3): Amp `1`, Noten spielen, „Panik“ klicken; Esc drücken | Alles still; **Esc tut im Plugin nichts** (die Tasten gehören Live) | | |

## 7. Effekte (Paket 11)

Hören entscheidet über die Standardwerte (`SPEC-effekte-v1.0.md`, Abschnitt 3; alle sind Vorschläge). Preset „Pad“ oder „Pluck“ laden, Tab „Effekte“.

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 7.1 | Chorus an (Standard: Mix 30 %, 0,6 Hz, Tiefe 50 %), Akkord halten | Klang wird breiter, kein Rauschen, keine Tonhöhen-Sprünge; Tiefe und Rate hörbar; der Bass bleibt mittig | | |
| 7.2 | Delay an, Tempo-synchron 1/8, dann 1/4., dann „Frei“ 350 ms | Echos im Takt der DAW, Wechsel des Notenwerts knackt nicht und springt nicht in der Tonhöhe | | |
| 7.3 | Delay: Rückkopplung bis zum Anschlag, Ping-Pong an, Tief- und Hochschnitt bewegen | Echos hüpfen links und rechts, schwingen nie auf (Rückkopplung bleibt unter 100 %), die Echos werden mit jeder Wiederholung dumpfer | | |
| 7.4 | Hall an (Standard: Mix 20 %, 2 s, Dämpfung 50 %), eine kurze Note spielen | Der Hall klingt nach dem Loslassen aus, nicht metallisch, nicht schwebend; Nachhallzeit und Dämpfung hörbar | | |
| 7.5 | Hall-Qualität Niedrig, Normal, Hoch im Wechsel (mitten im Schwanz) | Wechsel blendet kurz aus und ein, kein Knacken; Hoch klingt dichter; Unterschied Niedrig zu Hoch beurteilen | | |
| 7.6 | Preset wechseln, während der Hall und das Delay klingen: (a) das neue Preset hat die Effekte aus, (b) es hat sie an mit anderen Werten | (a) Die Schwänze klingen natürlich aus, nichts wird abgeschnitten, kein Knacken; (b) der Schwanz geht ohne Unterbrechung in die neuen Werte über | | |
| 7.7 | Alle drei Effekte mit ihren eigenen Ein/Aus-Schaltern ausschalten, während sie klingen | Schwanz blendet in etwa 50 ms aus (Vorschlag), kein Knacken; „Aus“ im Leerlauf zeigt keine CPU in Live | | |
| 7.8 | Live: Clip mit kurzer Note, Export (Bounce) mit Hall, Rückkopplung 0,9 | Der Hall und die Echos sind im Export bis zum Ende zu hören (Schwanzlänge wird gemeldet), Exportzeit ändert sich nicht | | |
| 7.9 | Live: Effekt-Regler im Parameterfenster (nach „Konfigurieren“) automatisieren (z. B. Reverb Mix, Delay Feedback) | Die Parameter heißen „Chorus On“ … „Reverb Quality“, stehen am Ende der Liste, Automation folgt ohne Knacken, Schalter sind Aus/An | | |
| 7.10 | Live: Projekt mit Effekten speichern, Live neu starten, laden | Effekte und Regler sind wie gespeichert; ein altes Projekt aus Phase 1 klingt wie vorher (Effekte aus) | | |
| 7.11 | Delay-Tempo: Live-Tempo ändern, bei laufender Wiedergabe | Echos folgen dem Tempo, überblenden ohne Knacken | | |
| 7.12 | Standardwerte beurteilen: Chorus 30 %, Delay 25 % / 35 %, Hall 20 % / 2 s | Pegel passen zum trockenen Klang (kein Lautstärkesprung beim Einschalten), Werte notieren, wenn nicht | | |
| 7.13 | Rechtsklick auf „Reverb Mix“ im Tab „Effekte“ → „Mit Macro verbinden“ → M1. Dann M1 (Tab „Klang“) von 0 bis 1 ziehen, bei gespielter Note | Der Hall-Anteil folgt dem Macro, der Schieber im Tab „Effekte“ ist gesperrt und läuft mit, rechts steht „← M1“, unter der Zeile ein Balken mit Marke; Tooltip: „Automation ruht, solange M1 steuert.“ | | |
| 7.14 | Bereichsbalken des gebundenen Reglers ziehen (Enden und ganzer Balken); Rückgängig | Das Macro überstreicht den neuen Bereich; ein Zug ist ein Rückgängig-Schritt | | |
| 7.15 | Live (oder App): „Reverb Mix“ in der DAW automatisieren, während M1 bindet | Die Automation ändert den Klang **nicht**, solange die Bindung besteht (Macro hat Vorrang); nach „Verbindung lösen“ wirkt wieder der eigene Wert | | |
| 7.16 | Macro an einen Schalter binden („Reverb On“ → M2) und an eine Auswahl („Delay Note“ → M3, ganzer Bereich); die Macros langsam durchfahren | Der Schalter kippt bei der Mitte des Macros, kein Knacken (50-ms-Blende); der Notenwert rastet Stufe für Stufe, Echos ohne Tonhöhensprung | | |
| 7.17 | Patch mit Macro-Bindung an Effekt-Regler speichern, Live neu starten, laden; außerdem ein Preset mit solcher Bindung wechseln | Bindungen, Bereiche und Macro-Werte sind wie gespeichert; beim Presetwechsel nimmt das neue Preset seine Bindungen mit, die alten fallen weg, nichts knackt | | |
| 7.18 | „Delay HighCut“ und „Delay LowCut“ (Tab „Effekte“) mit der Maus ziehen, dann in Live/App automatisieren oder per MIDI-Learn bewegen | Der Weg fühlt sich gleichmäßig an (gleich viel Weg je Oktave); 0 ist der Anfang des Bereichs (20 Hz / 1 kHz), 1 das Ende (1 kHz / 20 kHz); die Anzeige in Hz stimmt mit dem Klang überein; eine Macro-Bindung dieser Regler läuft ebenso gleichmäßig durch | | |

## 8. Patch-Canvas (Paket 8)

Tab „Canvas“. Die Tests in `sqn_ui_tests` prüfen Logik, Maße und Bilder; von Hand bleiben Zeigerführung, Trackpad und Aussehen.

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 8.1 | Tab „Canvas“ öffnen (Preset „Kick“) | Knoten für alle Slots von links nach rechts, Macros oben, XY-Pad unten, Ausgang rechts; Kabel mit Linienstil und Anschlussform je Signaltyp (Legende oben rechts) | | |
| 8.2 | Doppelklick auf einen Slot | Wechsel zur Slot-Liste, Cursor steht in der Formel des Slots | | |
| 8.3 | Von der rechten Seite eines Slots ziehen | Nur passende Eingänge leuchten, die Eingänge von Slots mit gleicher oder kleinerer Nummer sind grau, unten steht „Ein Slot liest nur Slots mit kleinerer Nummer.“ | | |
| 8.4 | Auf einen leuchtenden Eingang loslassen | Kabel erscheint und ist gewählt, die Formel des Ziels liest den Slot (im Tab „Klang“ prüfen), Klang ändert sich, ein Rückgängig stellt alles her | | |
| 8.5 | Kabel anklicken, Entf oder Rückschritt | Kabel verschwindet, Formel ohne den Term, ein Rückgängig bringt es zurück | | |
| 8.6 | Auf einen grauen Eingang loslassen | Nichts ändert sich, Grund bleibt sichtbar | | |
| 8.7 | Pitch-Slot auf den Tonhöhen-Eingang eines Osc ziehen, wieder lösen | Tonhöhenquelle im Slot-Eintrag folgt | | |
| 8.8 | Knoten ziehen, loslassen, Rückgängig | Knoten bleibt an der Stelle, ein Rückgängig ist ein Schritt und setzt ihn zurück; Patch speichern und laden: Lage bleibt | | |
| 8.9 | Zwei Finger auf dem Trackpad ziehen; zusammenziehen; Cmd + Mausrad | Verschieben; Zoomen um die Zeigerstelle; Zoomen | | |
| 8.10 | Leertaste halten und ziehen; leere Fläche ziehen | Ansicht verschiebt sich; nichts verlangt die mittlere Maustaste | | |
| 8.11 | „Alles zeigen“, Knoten anklicken, „Auf Auswahl zoomen“ | Alle Knoten sichtbar; gewählter Knoten groß | | |
| 8.12 | Morph-Preset oder -Patch (Tab „Morph“ anlegen): Kabel auf Morph-Eingang ziehen; Entf auf einem Morph-Eingang; Entf auf dem Morph-Knoten | Eingang wird ersetzt; Entf auf dem Eingang meldet den Grund; Entf auf dem Knoten entfernt ihn (Rückgängig bringt ihn) | | |
| 8.13 | Themes wechseln (Neon Cyber, Industrial, Oszilloskop) | Knotenköpfe, Kabelenden, Hintergrund und Leuchten wechseln; Industrial mit gelben Köpfen und Streifen unter dem gewählten Knoten | | |
| 8.14 | Fenster auf 800×500 verkleinern; Canvas in anderem Tab verstecken | Nichts abgeschnitten; die Punkte auf den Kabeln laufen nur, wenn das Canvas sichtbar ist (CPU in der Aktivitätsanzeige prüfen) | | |

## 9. Fenster, HiDPI und Monitorwechsel (Paket 9)

Die Tests in `sqn_ui_tests` prüfen Maße, Zoom und gespeicherte Werte und rendern Bilder mit 100, 150 und 200 % Pixeldichte. Ein echter Monitor mit anderer Skalierung und das Ziehen des Fensters zwischen zwei Monitoren lassen sich nur von Hand prüfen. Zum Vergleich: Systemeinstellungen, Displays, „Skaliert“ (macOS) bzw. Anzeige, Skalierung (Windows, aufgeschoben).

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 9.1 | Live (VST3): Plugin öffnen, Fenster auf einem Monitor mit 100 % (nicht Retina, falls vorhanden) und auf einem Retina-Monitor ansehen: Schrift, Linien, Kurven, Leuchten | Alles scharf, nichts verschwommen oder gepixelt, Linien nicht dicker oder dünner als auf dem anderen Monitor | | |
| 9.2 | Live (AU): dasselbe | wie 9.1 | | |
| 9.3 | Standalone-App: dasselbe | wie 9.1 | | |
| 9.4 | macOS auf „Mehr Fläche“ (kleinere Punkte) und „Größerer Text“ stellen, Fenster neu öffnen: bei 100, 150 und 200 % wirksamer Skalierung (Anzeige mit Auflösung 1920×1080, 1512×982, 1280×800 und 1024×640 durchprobieren, soweit angeboten) | Fenster passt auf den Monitor; Kopfzeile, Tabs, Regler, Statuszeile vollständig sichtbar; bei sehr kleiner Auflösung begrenzt SQN den Zoom und sagt es in der Statuszeile | | |
| 9.5 | Fenster mit der Maus von einem Monitor auf einen mit anderer Skalierung ziehen (VST3 in Live) | Beim Überqueren und Loslassen springt das Fenster nicht in der Größe, nach dem Loslassen ist alles scharf (auch die Leuchten an Meter und Lampe), kein verschwommenes Bild bleibt stehen | | |
| 9.6 | Dasselbe zurück, und dasselbe mit AU in Live | wie 9.5 | | |
| 9.7 | Standalone-App: Fenster zwischen den Monitoren ziehen | wie 9.5; die App merkt sich Monitor und Lage (9.12) | | |
| 9.8 | Kopfzeile, Knopf „100 %“: nacheinander 75, 125, 150, 175, 200 % wählen (Live, VST3) | Das Plugin-Fenster in Live wächst und schrumpft mit; alles bleibt scharf und vollständig; kein Element verschwindet | | |
| 9.9 | Zoom 150 %, Plugin schließen und in einem zweiten Live-Set (oder einer zweiten Instanz) öffnen; Cmd + Plus, Cmd + Minus, Cmd + 0 | Zoom gilt global; die Tasten ändern ihn in Schritten, falls Live sie nicht abfängt (sonst Knopf benutzen und notieren) | | |
| 9.10 | Zoom 200 % auf dem kleinen Notebook-Bildschirm (oder Auflösung so klein stellen) | Zoom wird begrenzt, Statuszeile nennt den Wert, Fenster ragt nicht aus dem Bild; auf dem großen Monitor ist wieder 200 % | | |
| 9.11 | Fenster auf 800×500 ziehen; auf 959×599 und wieder auf 981×621 | Unter 960×600 Symbole statt Beschriftungen in der Kopfzeile (Tooltips sagen, was sie tun); beim Ziehen um die Grenze kein Flackern (20 Punkte Abstand); in allen Tabs nichts abgeschnitten, Tab „Regler“ bis „Canvas“ lesbar | | |
| 9.12 | Plugin-Fenster in Live auf andere Größe ziehen, schließen, neu öffnen; danach ein zweites Mal in einem neuen Set | Die zuletzt gewählte Größe kommt wieder; ein kaputter Wert (Datei `settings.xml` von Hand ändern) ergibt 960×600 | | |
| 9.13 | Standalone-App: Fenster verschieben und vergrößern, beenden, starten; dann Monitor abziehen, den das Fenster zuletzt hatte, und starten | Position und Größe wie zuletzt; ohne den Monitor liegt das Fenster vollständig auf dem vorhandenen | | |
| 9.14 | Alle Ansichten bei 800×500 und Zoom 200 % auf einem Retina-Monitor durchsehen: Klang, Regler, Morph, Funktionen, Effekte, Canvas, Hilfe, Vervollständigung, Vorlagenwahl (neue Instanz), App-Leiste und Klaviatur | Nichts abgeschnitten oder überlappend, Canvas und Kurven scharf, Texte lesbar | | |
| 9.15 | Alle drei Themes bei 150 % (Leuchten voll) | Leuchten scharf und ohne Rand-Artefakte; Industrial ohne Leuchten | | |

## 10. Live-Marker auf den Kurven (Paket 7, Nachtrag)

| Nr. | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 10.1 | Patch mit Pitch, Amp (mit Release), Gate und Note-Index laden, in der Standalone-App eine Taste halten | Auf Pitch, Amp, Gate und Note-Index läuft ein leuchtender Punkt mit kurzem Schweif von links nach rechts und bleibt bei Beat 3 stehen, solange die Taste gehalten wird | | |
| 10.2 | Taste loslassen | Der Punkt springt in den Release-Teil (ab Beat 3) und folgt der Kurve; hinter Beat 4 verschwindet er | | |
| 10.3 | Akkord mit 6 Tönen nacheinander anschlagen | Höchstens 4 Punkte je Kurve, der neueste am hellsten, ältere dunkler | | |
| 10.4 | Osc-, Shaper- und Filter-Kurve beobachten, während Noten klingen | Keine Punkte; die ganze Kurve leuchtet heller, je lauter die Stimme (folgt dem Amp-Pegel); ohne Ton wieder normal | | |
| 10.5 | Zahnrad: „Kurven animieren“ ausschalten | Alle Punkte und das Leuchten sind weg, die Kurven bleiben; Schalter ist wieder an nach Wiedereinschalten und bleibt nach Neustart erhalten (gilt für alle Instanzen) | | |
| 10.6 | Theme-Menü, Glow „Aus“, dann eine Note halten | Einfacher Punkt ohne Leuchten und ohne Halo; die Kurve wird beim Klingen nur heller | | |
| 10.7 | Alle drei Themes mit gehaltener Note ansehen | Farben kommen aus dem Theme, nichts wirkt fremd; Industrial ohne Glow lesbar | | |
| 10.8 | Plugin-Fenster in Live schließen und öffnen, Note spielen; Live-Spur bei geschlossenem Fenster | Kein Knacksen, Klang unverändert, CPU-Last des Plugins mit offenem Fenster nur wenig höher als ohne Animation | | |
| 10.9 | Tempo im Host auf 60 und 200 BPM, Note halten | Der Punkt läuft nach **Sekunden** (Kurve zeigt 4 Beats bei 120 BPM), nicht nach dem Host-Tempo; Abweichung zur Kurve ist erwartet | | |
| 10.10 | Standalone, Preset „Init“ (oder „Bass“), Amp-Kurve: den Release-Griff und den Sustain-Griff langsam, dann schnell mit Maus und mit Trackpad ziehen, dabei eine Note halten | Der Griff bleibt vom ersten Pixel an unter dem Zeiger (auch wenn Du ihn am Rand packst, kein Sprung), der Wert folgt jeder Bewegung glatt ohne Ruckeln, Kurve und Klang gehen mit; Loslassen und Cmd+Z macht die ganze Bewegung in einem Schritt rückgängig | | |

**Nachtrag 21.12.2026: Live-Aufzeichnung (EKG) und Note-Off-Marke** (Weg A, Spezifikation „Live-Aufzeichnung“). Der Punkt aus 10.1 und 10.2 ist durch die Live-Linie ersetzt; 10.3 bis 10.9 gelten weiter.

| Nr. | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 10.10 | Patch mit Amp `(0.6 + 0.4 * sin(t * 2.0)) * (...Release...)`, Taste länger als 3 Beats halten (mehr als 1,5 s) | Die Vorschau bleibt stehen. Eine zweite Linie in anderer Farbe läuft ab dem Anschlag nach rechts, pendelt weiter (auch nach Beat 3, wo die Vorschau schon fällt) und endet in einem leuchtenden Punkt | | |
| 10.11 | Weiter halten, bis die Linie den rechten Rand erreicht | Die Linie scrollt wie ein EKG nach links, der Punkt bleibt am rechten Rand, die Vorschau bleibt fest | | |
| 10.12 | Taste loslassen und warten, bis der Ton endet | Die Linie folgt dem echten Release, bleibt stehen, an der Stelle steht „Ende“; abgedunkelt bleibt sie bis zur nächsten Note, höchstens etwa 2 s | | |
| 10.13 | Amp-Formel mit Nullstelle im Release (z. B. `clamp(1.0 - t_off * 5.0, 0.0, 1.0)`), Taste kurz spielen | „Ende“ steht bei der Nullstelle (0,2 s nach Loslassen), nicht am Rand der Achse | | |
| 10.14 | Mehrere Töne nacheinander anschlagen | Neueste Stimme mit Linie und Punkt, die älteren (bis zu 3) nur als Punkte an ihrem echten Wert und ihrer Zeit | | |
| 10.15 | Gestrichelte Note-Off-Marke auf einer Zeitkurve nach rechts ziehen (bis 8 oder 16 Beats), loslassen | Die Vorschau wird laufend neu gerechnet, die Achse wächst, alle Zeitkurven zeigen dieselbe Marke; Wert bleibt nach Neustart erhalten | | |
| 10.16 | Doppelklick auf die Marke | Zurück auf 3 Beats | | |
| 10.17 | „Kurven animieren“ aus | Keine Live-Linie, kein Punkt, keine Ende-Marke; Vorschau und Marke bleiben, Marke lässt sich weiter ziehen | | |
| 10.18 | Tooltip über Kurve und über der Marke | Erklärt Vorschau und Live-Linie bzw. die Marke (Ziehen, Doppelklick, gilt für alle Kurven) | | |
| 10.19 | Drei Themes, Glow aus und voll | Live-Linie, Marke und Ende-Text lesbar und aus Theme-Farben; ohne Glow keine Halos | | |
| 10.20 | In Live: Klang mit offenem Fenster und Live-Linie gegen geschlossenes Fenster | Klang unverändert, keine Aussetzer, CPU nur wenig höher | | |

## 11. Slot an/aus (Bypass)

Schalter in der Kopfzeile jedes Slots und die Host-Parameter „Slot 1 On“ bis „Slot 8 On“. Die Tests in `sqn_bypass_tests`, `sqn_ui_tests` und `sqn_host_tests` prüfen Werte, Überblendung, Maße und die Parameter; von Hand bleiben Gehör, Zeigerführung und die Host-Automation.

| Nr | Schritt | Erwartet | Ergebnis | Notiz |
| --- | --- | --- | --- | --- |
| 11.1 | Experte-Ansicht, Preset „Pad“, Taste halten, den Schalter des Osc-Slots aus- und einschalten | Der Klang blendet in wenigen Millisekunden aus und ein, **kein Klick**; Kopfzeile, Formel und Kurve des Slots sind abgeblendet, die Formel bleibt | | |
| 11.2 | Nacheinander Filter-, Shaper-, Gate-, Pitch- und Amp-Slot ausschalten (Taste gehalten) | Filter: Signal ungefiltert; Shaper: kein Verzerren; Gate: keine Gate-Hüllkurve; Pitch: reine Note; Amp: konstante Lautstärke; immer ohne Klick | | |
| 11.3 | Amp ausschalten, Taste loslassen | Die Stimme endet nach ein paar Millisekunden (wie ein Patch ohne Amp), nichts hängt | | |
| 11.4 | Strg/Cmd+Z und Umschalt+Strg/Cmd+Z nach dem Umschalten | Ein Schritt macht den Schalter rückgängig, ein Schritt stellt ihn wieder her | | |
| 11.5 | Fenster auf 800×500: der Schalter ist in jedem Slot sichtbar und gut zu treffen; Tooltip nennt den Zustand | Nichts verdeckt oder abgeschnitten | | |
| 11.6 | Canvas: Slot ausschalten | Knoten abgeblendet, Kabel bleiben | | |
| 11.7 | Live (VST3): „Slot 1 On“ in der Parameterliste suchen (nach „Effekt“-Reglern, 100 bis 107), automatisieren und abspielen | Schalter schaltet mit Überblendung; Schalten in der Oberfläche wird als Automation aufgenommen | | |
| 11.8 | Patch mit ausgeschaltetem Slot speichern, Projekt neu laden; einen anderen Patch laden | „Slot n On“ zeigt jeweils den Zustand des Patches, kein Undo-Eintrag durch die Parameter | | |
| 11.9 | Logic (AU): dieselbe Parameterliste, „Slot 1 On“ bis „Slot 8 On“ am Ende | Namen und Reihenfolge stimmen, Schalter lässt sich automatisieren | | |
