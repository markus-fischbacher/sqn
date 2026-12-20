# Einfache Oberfläche (Phase 1, Paket 8)

Stand der Oberfläche vor dem Canvas (Phase 2). Das ist die Beschreibung für Dich zum Prüfen und Testen.

## Aufbau (960×600, Minimum 800×500, frei skalierbar)

- **Kopfzeile:** Name und „Formel-Synthesizer“, Preset-Menü (Init, Kick, Bass, Arp, Pad, Patch laden, Patch speichern), Zurück/Wieder, Master-Regler, Pegelanzeige mit Spitzenhalt und Clip-Lampe (Klick löscht sie).
- **Links, Slot-Liste:** Ein Block je Slot, von oben nach unten in Slot-Reihenfolge. Je Slot: Rolle, Name, Formelfeld (mehrzeilig), bei Osc die Tonhöhen-Quelle, bei Shaper Überabtastung (Automatisch, Aus, 2×, 4×, 8×) und ADAA, Pfeile zum Verschieben, Entfernen. Darunter „Slot hinzufügen“.
- **Fehler am Slot:** Alltagstext aus dem Fehlerkatalog (Deutsch oder Englisch), Position als roter Unterstrich im Text und „bei Zeichen N“, Fehler-ID, Knopf „Hilfe“ öffnet die Hilfeseite als Ebene innerhalb des Plugin-Fensters (kein eigenes Fenster, das der Host verdecken könnte). Die Ebene stellt das Markdown dar (Überschriften, Absätze, Listen, Code, Tabellen, fett/kursiv, Links); interne Links öffnen die Seite in derselben Ebene, Zurück/Vor-Knöpfe, Esc oder „Schließen“ schließt. Externe Links erscheinen nur als Text. Der Leser liegt JUCE-frei in `core/src/markdown.cpp`, die Darstellung in `src/plugin/HelpPanel.cpp`. **Text markieren und kopieren:** Mit der Maus über den Text ziehen markiert ihn (über Zeilen und Absätze hinweg, auch in Tabellen und Codeblöcken), Doppelklick markiert ein Wort, Cmd+A (Windows: Strg+A) markiert die ganze Seite, Cmd+C kopiert als reinen Text in die Zwischenablage (Listenpunkte mit „- “ bzw. „1. “, Tabellenzeilen mit Tabulator zwischen den Zellen, Code unverändert). Ein Klick ohne Ziehen auf einen Link öffnet ihn; zieht man vom Link aus, wird markiert. Rechtsklick öffnet ein Menü „Kopieren“ / „Alles auswählen“. Hinweis zum Host: Manche Hosts (Live) fangen Tastenkürzel ab, solange das Plugin keinen Tastaturfokus hat. Die Ebene holt sich den Fokus beim Mausklick; falls Cmd+C trotzdem nicht ankommt, geht das Rechtsklick-Menü immer. Gleiches gilt für Referenz → Übersicht und die Funktionsseiten. Ein Tippfehler lässt den letzten funktionierenden Klang stehen und sagt das dazu.
- **Rechts, Tab „Klang“:** Macros M1–M8, Stimmen-Modus, Stimmen, Gleiten, Pitch-Bend-Bereich, A4, Filtertyp, Resonanz, Unison (Stimmen, Verstimmung, Breite).
- **Rechts, Tab „Regler“:** nur die Regler k1–k64, die eine Formel liest oder an die eine Konstante gebunden ist, mit Name, Wert, Bereich. Doppelklick auf den Namen benennt um (leer = zurück auf „k3“).
- **Statuszeile:** Formelzustand (grün „alles in Ordnung“, rot bei Fehlern, Patch-Fehler mit Hilfe-Knopf). Rechts steht der reservierte gelbe Platz für die Kostenregel (`SqnEditor::costMessage()`, noch leer).

Alle Änderungen laufen über `Session`-Befehle. Reglerzüge sind Host-Gesten (`beginEdit`/`endEdit`). Formeln werden nach einer Tippause (350 ms) und beim Fokuswechsel übernommen, ein Tippschub ist ein Rückgängig-Schritt. Preset-Wechsel und „Patch laden“ sind rückgängig machbar. Sprache: Systemsprache, `SQN_LANG=de|en` überschreibt sie.

## Tastatur

Das Formelfeld ist ein gewöhnliches JUCE-`TextEditor`. Der Host-Test in Live (19.12.2026) hat gezeigt, dass dafür nichts Besonderes nötig ist: `^ ( ) .`, Leertaste und Buchstaben kommen an, auch mit eingeschalteter Computer-Tastatur-Klaviatur; Cmd+C/V/A und das Rechtsklick-Menü gehen. Was die Oberfläche zusätzlich tut:

- Cmd/Strg+Z und Umschalt+Cmd/Strg+Z (auch Cmd/Strg+Y) gehen im Formelfeld und im Editor an die Patch-Historie, nicht an den Textverlauf des Feldes. Vorher wird eine wartende Eingabe übernommen.
- Offene Eingaben gehen beim Schließen des Fensters nicht verloren.
- Was die Plugin-Schnittstellen nicht erlauben: Hosts können Tasten abfangen, bevor das Plugin sie sieht (Live: bei eingeschalteter Klaviatur sind das bekannte Fälle, im Test aber nicht aufgetreten). Das bleibt ein Testpunkt für Live und Logic.

## Init („Sofort Ton“)

Eine neue Instanz lädt `sqn::initDocument()` (`core/src/ui_logic.cpp`): Slot 1 Amp `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * k3))`, Slot 2 Osc `k1 * (sin(tau * ph) + k2 * sin(2 * tau * ph))`. k1 = 0.6 (Pegel), k2 = 0.3 (zweite Harmonische), k3 = 12 (Ausklingen). Gemessen: Spitze −12,3 dBFS bei Velocity 1 und Master −6 dB (Test `sqn_ui_logic_tests`). Die endgültigen Pegelziele entscheidest Du (Paket 9).
