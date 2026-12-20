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
