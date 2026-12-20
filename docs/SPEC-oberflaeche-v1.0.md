# Spezifikation Oberfläche v1.0 (Phase 2)

**Status:** Entwurf, Review durch Maxx ausstehend.
**Gilt für:** Plugin (VST3, AU) und Standalone-App auf macOS Apple Silicon. Windows bleibt Ziel, ist aber zurückgestellt (19.12.2026).
**Quellen:** `PLAN.md` (Abschnitte „Oberfläche: Patch-Canvas, Formeleditor, HiDPI“, „Bedienung für Einsteiger“, „Bedienung und Oberfläche“, „Dokumentation und Texte“, „Effekte und Standalone-App“, „Teststrategie und Abnahme“), `PLAN-phase2.md`, `UI-einfach.md` (Stand Phase 1). Farben, Schriften und Formen stehen in `SPEC-themes-v1.0.md`, nicht hier.

Diese Spec erfindet keine Produktentscheidungen. Wo `PLAN.md` etwas offen lässt, steht ein Vorschlag mit Kennzeichnung „Vorschlag“ und ein Eintrag in „Offene Fragen für Maxx“.

**Spalte „Paket“** nennt das Arbeitspaket aus `PLAN-phase2.md`, das die Regel umsetzt. Pakete: 3 Themes, 4 Texte und Sprache, 5 Einfach-Ansicht, 6 Formeleditor, 7 Kurvenanzeige, 8 Patch-Canvas, 9 Fenster, 10 Standalone-App, 11 Effekte, 12 Testfenster.

## 1. Grundregeln für alles

| Regel | Warum | Paket |
| --- | --- | --- |
| Keine festen Farben, Schriften oder Maße für das Aussehen im Code. Jede Komponente liest sie aus dem aktuellen Theme. | Sonst lässt sich ein Theme nie vollständig wechseln, und jede Ausnahme ist ein Fehler, den man erst beim dritten Theme findet. | 3 |
| Jeder Text kommt aus der Texttabelle (Deutsch und Englisch), nie als `tr(de, en)` im Code. Texte aus dem Fehlerkatalog und aus `functions.json` werden nicht noch einmal geschrieben. | Eine Quelle pro Text, damit Oberfläche, Hilfe und MCP sich nicht widersprechen. | 4 |
| Der Patch wird von allen Ansichten als derselbe Graph gezeigt. Jede Änderung läuft als Befehl durch `Session` (Undo, Redo, Host-Gesten). | Einfach-Ansicht, Slot-Liste und Canvas dürfen nie verschiedene Wahrheiten haben. Ein Befehlsweg macht Rückgängig und MCP-Änderungen gleich. | 5–8 |
| Begriffe wie in der Begriffstabelle in `PLAN.md`. Für die Rechenrate steht in der Oberfläche „Rechenrate: schnell/langsam“, nie „Takt“. | Takt ist der musikalische Takt; ein Wort darf nur eine Sache heißen. | 4 |
| Anrede „Du“, Fehlermeldungen in der Reihenfolge Was, Wo, Was tun, ohne Vorwurf. | Stilregeln aus dem Review „Dokumentation und Texte“. | 4 |
| Das Fenster zeichnet nur, wenn es sichtbar ist: 60 Bilder pro Sekunde bei Fokus, etwa 20 ohne Fokus, bei verdecktem oder minimiertem Fenster gar nicht, und der Audio-Thread liefert dann keine Anzeigedaten. | Zeichnen darf dem Klang keine Rechenzeit nehmen, besonders auf dem günstigen Notebook. | 7, 9 |
| Alle Bedienelemente sind per Tab erreichbar, haben einen sichtbaren Fokusrahmen, Pfeiltasten ändern Regler. Screenreader sind kein Ziel von Version 1. | Maus-only schließt Menschen aus und erschwert das Testen. | 5, 9 |
| Tooltips: ein Satz, höchstens etwa 80 Zeichen, Verb am Anfang, bei Reglern mit Einheit und Bereich. Alles, was ein Tooltip zeigt, ist auch per Tastatur lesbar. | Nicht jeder Host reicht Mausbewegungen zuverlässig durch. | 4, 5 |

## 2. Ansichten und Kopfzeile

- **Einfach (Standard):** Preset-Auswahl, Macros, Klang-Regler, Effekte, Pegelanzeige, Rückgängig und Wiederholen. Keine Formeln, keine Slots. Beim leeren Start die Vorlagen-Auswahl (Abschnitt 3).
- **Experte:** Slot-Liste, Formeleditor mit Kurve und Funktionspanel, Regler-Liste mit Macro-Verbindungen. Das Canvas (Abschnitt 6) ist eine Erweiterung dieser Ansicht, kein dritter Modus.
- **Kopfzeile (immer da):** Name mit Zusatz „Formel-Synthesizer“, Preset-Menü, Rückgängig und Wiederholen, Ansichtswechsel, Theme-Auswahl, Master-Regler, Pegelanzeige mit Clip-Lampe, Einstellungen (Sprache). CPU-Anzeige, MIDI-Lampe und MCP-Anzeige sind laut Review vorgesehen, gehören aber zu späteren Phasen (MCP: Phase 4) und werden in Phase 2 nur als Platz in der Kopfzeile freigehalten.

**Warum der Wechsel Einfach/Experte bleibt:** Der Einsteiger-Test (Abnahme) misst die Einfach-Ansicht. Der Experte darf alles zeigen, ohne diesen Test zu verschlechtern.

## 3. Einfach-Ansicht

| Thema | Regel | Warum | Paket |
| --- | --- | --- | --- |
| **Macro per Rechtsklick binden** | Rechtsklick auf einen Regler öffnet ein Menü mit „Mit Macro verbinden“ → M1 bis M8 und „Verbindung lösen“. Der Regler zeigt einen Ring mit dem Bereich, den das Macro überstreicht. Der Ring lässt sich ziehen. Eine Liste in „Regler“ zeigt alle Verbindungen. Macros sind je Preset umbenennbar. | Macros an Regler zu binden ist die wichtigste Bedienung der Einfach-Ansicht; ohne sie bleiben die acht Macros leer. | 5 |
| **Macro-Lernmodus** | Macro anklicken, dann den Regler bewegen: Beide sind verbunden. Der Modus endet mit Esc oder zweitem Klick. Ob der Lernmodus in Phase 2 oder später kommt, ist offen (Frage 1). | Zweiter Weg aus dem Review; für manche natürlicher als ein Menü. | 5 |
| **Vorlagen-Auswahl beim leeren Start** | Eine neue Instanz zeigt zuerst eine Auswahl: die zehn Vorlagen-Formeln, einige Instrumenttypen, „Leer“. Jede Vorlage klingt sofort. Das Plugin öffnet nie mit einem stummen Patch. Ein geladener Host-Zustand überspringt die Auswahl. | Ein leeres oder stummes Plugin wirkt kaputt. | 5 |
| **Statusanzeige je Slot** | Ein kleiner Punkt je Slot: grün (in Ordnung), gelb (Warnung, Klang läuft), rot (Fehler, letzter gültiger Klang läuft weiter). Klick zeigt die Meldung in einfachen Worten mit Fehler-ID und „Hilfe“. Die Rechenrate des Slots (schnell/langsam) steht im Experten-Kopf des Slots, mit dem Grund, wenn sie angehoben wurde. Die Farbe wird nie allein genutzt: Punkt, Haken (✓), Dreieck (!) und Kreuz (✕) unterscheiden die Zustände zusätzlich. | Warnungen aus den Mathe-Regeln brauchen einen Platz, sonst bleiben sie unsichtbar; Farbe allein reicht nicht bei Rot-Grün-Schwäche. | 5 |
| **Rückgängig und Wiederholen** | Zwei Knöpfe in der Kopfzeile, grau wenn nichts zu tun ist. Tasten (Cmd/Strg+Z, Umschalt+Cmd/Strg+Z, Cmd/Strg+Y) wirken nur im Plugin-Fenster mit Fokus. Ein Tippschub im Formelfeld ist ein Schritt. Preset-Wechsel und „Patch laden“ sind ein Schritt. Die Hilfe sagt, dass der Verlauf pro Plugin-Instanz gilt und nicht der des Hosts ist. | Hosts fangen Tasten oft ab; Knöpfe gehen immer. | 5 |
| **Wann klingt eine Änderung** | Eine gültige Formel wird nach 400 ms ohne Tippen übernommen (Anzeige „übernommen“). Fehler erscheinen erst nach etwa 800 ms; davor nur eine neutrale Markierung. Bis dahin spielt der letzte gültige Klang. | Unfertiger Text soll nicht klingen, und rote Fehler beim Tippen schrecken Einsteiger ab. Der Stand aus Phase 1 nutzt 350 ms; die Spec setzt die Review-Werte. | 5, 6 |
| **Eine Wahrheit für Konstanten** | Die Zahl im Text ist der Standardwert, der Regler der aktuelle Wert, der Kurvengriff bewegt den Regler. Weicht der Regler ab, steht ein Punkt neben der Zahl; „Wert in Formel übernehmen“ gleicht den Text an. Ändert man die Zahl im Text, springt der Regler auf den neuen Standard. | Sonst weiß man nicht, was gespeichert wird. | 5, 6, 7 |

## 4. Formeleditor

Alle Funktions-, Eingangs-, Regler- und Konstantendaten kommen aus `core/reference/functions.json` (Arten `function`, `stateful`, `input`, `constant`, Gruppen und Rollen dort). Im Editor steht kein einziger Funktionsname und kein Beschreibungstext, der nicht aus dieser Datei stammt. **Warum:** Eine Quelle für Referenz, Tooltips, Editor und MCP.

| Teil | Regel | Paket |
| --- | --- | --- |
| **Syntaxfarben** | Eigene Farbe je Art: Funktion, Zustandsoperator (`stateful`), Eingang (`freq`, `s1` …), Regler (`k1`–`k64`, `m1`–`m8`), Konstante, Zahl, Operator und Klammer, Kommentar. Die Farben sind Theme-Token (`syntax*`). Fehlerstelle: roter Unterstrich plus Symbol am Rand, nicht nur Farbe. | 3, 6 |
| **Vervollständigung** | Nach zwei Buchstaben erscheint eine Liste der passenden Funktionen, Eingänge, Regler und Konstanten, **gefiltert nach der Rolle des Slots** (Note-Index ohne `freq` und `s1`–`s8`). Jede Zeile zeigt den Einzeiler aus der Referenz. Pfeiltasten wählen, Tab oder Enter übernimmt und setzt bei Funktionen die Klammern, Esc schließt. Die Liste öffnet sich nicht in Kommentaren und nicht mitten in Zahlen. | 6 |
| **Hinweis zu den Argumenten** | In einer offenen Klammer steht die Signatur (`sig` aus der Referenz), etwa `clamp(x, lo, hi)`, das fällige Argument fett. Bei verschachtelten Klammern gilt die innerste offene. | 6 |
| **Hilfe beim Überfahren** | Ein Funktionsname zeigt nach kurzer Verzögerung Signatur, Einheit und Einzeiler. **Cmd-Klick** (Windows: Strg-Klick) öffnet die Hilfeseite der Funktion in der Hilfe-Ebene im Fenster. Ohne Maus: Cursor auf den Namen, Tastenkürzel (Vorschlag: F1) zeigt dasselbe. | 6 |
| **Panel „Funktionen“** | Suchfeld, Liste nach Rolle und Gruppe sortiert. Klick fügt an der Schreibmarke ein, Hovern zeigt dieselbe Zeile wie die Vervollständigung. Funktionen, die für die Rolle des Slots nicht gelten, sind ausgegraut mit Grund. | 6 |
| **Fehler** | Wie in Phase 1: Alltagstext aus dem Fehlerkatalog, Position als Unterstrich und „bei Zeichen N“, Fehler-ID, Knopf „Hilfe“. | 6 |

## 5. Kurvenanzeige je Rolle

| Rolle | Zeigt | Einheit der Achsen |
| --- | --- | --- |
| Osc | eine Periode der Wellenform | Umdrehungen (0–1) waagerecht, Pegel senkrecht |
| Pitch | Verlauf über die Zählzeit | Halbtöne senkrecht |
| Amp | Verlauf über die Zählzeit | linear senkrecht |
| Filter, Shaper | Übertragungskurve oder Wirkung auf eine Beispielwelle (Vorschlag, Frage 3) | linear |
| Gate | Pulse | Ein/Aus |
| Note-Index | Stufen | Stufennummer |

Die Zählzeit ist die Zeit seit Notenbeginn in Beats, nicht „Takt“. **Warum je Rolle:** Eine Kurve „der Formel“ gibt es nicht; ein Oszillator ist eine Periode, eine Hüllkurve läuft über Zeit.

- **Griffe:** Eine Konstante, die als Regler im Pool liegt und sich einer Kurvenstelle zuordnen lässt, bekommt einen Griff. Ziehen bewegt den **Regler**, nicht den Text (Abschnitt 3, „Eine Wahrheit“). Während des Ziehens ist es eine Host-Geste. Griffgröße mindestens 12 logische Punkte Trefferfläche.
- **Daten:** Aus dem Audio-Thread über eine lock-free Warteschlange, gezeichnet mit etwa 60 Bildern pro Sekunde (Abschnitt 1). Kein Griff verändert den Audio-Thread direkt.
- **Beschriftung:** Slot, Rolle und Einheit stehen in der Kurve („S2 · y(t)“ wie im Mockup).

Paket: 7.

## 6. Patch-Canvas, Etappen a bis c

Entscheidung 20.12.2026: In Phase 2 nur a bis c. Auto-Layout, Knoten auf ein Kabel ziehen (Einschalten), Rechtsklick-Menü mit allen Funktionen, Mini-Kurve im Knoten und Bausteine-Bibliothek kommen später. **Warum:** Das Canvas ist der größte Einzelposten; die Etappen halten das Gate erreichbar.

| Etappe | Inhalt | Paket |
| --- | --- | --- |
| **a) Graph anzeigen** | Knoten für alle Slots, Kabel für jede Verkettung. Knoten stehen von links nach rechts in der Reihenfolge der Slot-Nummer. Der Knoten zeigt Nummer, Rolle, Name, Statuspunkt und die Ein-/Ausgänge. Doppelklick öffnet den Formeleditor des Slots. Das Canvas liest denselben Graphen wie die Slot-Liste. | 8 |
| **b) Kabel mit Typprüfung** | Kabel ziehen vom Ausgang zum Eingang. Beim Ziehen leuchten nur passende Eingänge auf. Nur vorwärts: Beim Ziehen von Slot m sind die Eingänge aller Slots mit Nummer m oder kleiner ausgegraut, ein Hinweis nennt den Grund („Ein Slot liest nur Slots mit kleinerer Nummer“). Eine falsche Verbindung ist unmöglich, nicht nur verboten. Kabel lösen: auswählen, Entf oder Rückschritt. Alles ist ein Undo-Schritt. | 8 |
| **c) Knoten ziehen, Zoom, Pan** | Knoten frei verschiebbar; die Slot-Nummer bleibt sichtbar, und die Reihenfolge links nach rechts ist ein Hinweis, kein Zwang. Die Lage wird im Patch gespeichert (Frage 4). Zwei-Finger-Scrollen verschiebt, Zusammenziehen oder Cmd/Strg plus Rad zoomt, Leertaste plus Ziehen verschiebt. Knöpfe „Alles zeigen“ und „Auf Auswahl zoomen“. Nichts verlangt die mittlere Maustaste. | 8 |

**Signaltypen** (Audio, Tonhöhe, Steuerung) unterscheiden sich nie nur durch die Farbe:

| Signaltyp | Linienstil (Vorschlag) | Port-Form (Vorschlag) |
| --- | --- | --- |
| Audio | durchgezogen | Kreis |
| Tonhöhe | gestrichelt | Raute |
| Steuerung | gepunktet | Quadrat |

**Warum:** Rund jeder zwölfte Mann hat eine Rot-Grün-Schwäche; Leuchteffekte machen Farben schwer zu trennen. Die Mockups zeigen gestrichelte Linien bereits.

## 7. Regler

| Geste | Wirkung |
| --- | --- |
| Senkrecht ziehen | Wert ändern; der Wert steht beim Ziehen groß neben dem Regler |
| Umschalt beim Ziehen | fein |
| Doppelklick | Wert eintippen |
| Alt/Opt plus Klick | auf Standardwert zurück |
| Mausrad | nur bei gedrückter Taste (Vorschlag: Cmd/Strg) |
| Pfeiltasten (mit Fokus) | Wert ändern |
| Rechtsklick | Menü: Macro verbinden, MIDI-Learn (Standalone, Abschnitt 10), Standardwert |

**Warum:** Ohne feste Regeln bedient jeder Regler anders. Das Mausrad nur mit Taste, damit Scrollen in Panels keine Regler verstellt (Phase-1-Rest: Comboboxen ohne Mausrad, Paket 13). Jeder Reglerzug ist eine Host-Geste (`beginEdit`/`endEdit`), damit die Automation verlustfrei aufnimmt. Pakete: 5, 9.

## 8. Fenster

| Thema | Regel | Warum | Paket |
| --- | --- | --- | --- |
| Größe | Standard 960×600 logische Punkte, Minimum 800×500, frei skalierbar. Beim Öffnen wird die Größe auf den Monitor begrenzt. | Ein günstiges Notebook hat wenig Platz (rund 1093×614 nutzbar bei 1366×768 und 125 %). | 9 |
| Kompaktes Layout | Unter 960×600 (Breite oder Höhe) wechselt das Layout: rechte Spalte als Tabs statt Nebeneinander, Kopfzeile ohne Beschriftungen (nur Symbole mit Tooltip), Slot-Liste einspaltig. Die Einfach-Ansicht ist im Minimum 800×500 vollständig nutzbar; der Experte darf dort scrollen. Der Wechsel hat 20 Punkte Hysterese gegen Flackern. | Kein Bedienelement darf außerhalb liegen. | 9 |
| HiDPI | 100, 150 und 200 Prozent: Linien, Kurven, Glow und Text bleiben scharf, Linienstärken aus den Theme-Token sind logische Punkte. Zusätzlich gibt es eine Zoomfunktion in der Kopfzeile (Vorschlag: 75–200 %, gespeichert global). | Gate-Kriterium. Die Mockups zeigen „150 %“ und „HiDPI“ in der Kopfzeile. | 9 |
| Monitorwechsel | Zieht man das Fenster auf einen Monitor mit anderer Skalierung (oder ändert man sie), werden Glow-Zwischenspeicher, Schriften und Bitmaps neu erzeugt, ohne dass das Fenster springt oder verschwommen bleibt. | Gate-Kriterium. Glow ist ein Zwischenspeicher und hängt an der Pixeldichte. | 3, 9 |
| Hilfe-Ebene | Die Hilfe öffnet innerhalb des Plugin-Fensters, nie als eigenes Fenster. | Hosts können Zusatzfenster verdecken. Bleibt wie in Phase 1. | 6 |

## 9. Sprachauswahl

- **Auswahl:** „System“ (Standard), „Deutsch“, „Englisch“, in den Plugin-Einstellungen (Zahnrad in der Kopfzeile). „System“ nimmt die erste Sprache aus den macOS-Einstellungen; andere Sprachen als Deutsch gehen auf Englisch.
- **Gilt global:** Eine Benutzereinstellung auf der Festplatte, für alle Instanzen und die Standalone-App, **nicht im Patch und nicht im Host-Zustand**. Zwei geöffnete Instanzen wechseln gemeinsam.
- **Wechsel im Betrieb:** Alle Texte aktualisieren sich sofort ohne Neuöffnen. Die Hilfe-Ebene lädt die Seite in der neuen Sprache neu.
- **Umgebungsvariable** `SQN_LANG=de|en` bleibt für Tests und Screenshots und hat Vorrang.
- **Warum nicht im Patch:** Ein Preset von einem englischen Kollegen darf Deine Oberfläche nicht umstellen. **Warum eine Auswahl:** Viele Produzenten haben ein englisches System und wollen trotzdem Deutsch (Entscheidung 20.12.2026).
- Paket: 4. Neue Texte kommen nur in die Tabelle; ein Test prüft, dass jeder Eintrag beide Sprachen hat.

## 10. Standalone-App

Aus demselben Code wie das Plugin. Pakete: 10 (Bedienung), 11 (Effekte), 12 (Testfenster, nur Entwickler-Build). Entscheidung: Die Phase-2-Testperson nutzt die Standalone-App und hat keine DAW, also muss alles unten vor dem Test fertig sein.

| Bildschirm / Funktion | Regel |
| --- | --- |
| **Start** | Öffnet ohne Audiogerät und ohne MIDI-Gerät, ohne Absturz, mit Hinweis „Kein Audioausgang gewählt“ und Weg zu den Einstellungen. Die App fragt nicht nach dem Mikrofon (kein Audio-Eingang). Beim ersten Start erscheint die Vorlagen-Auswahl (Abschnitt 3), und es klingt sofort. |
| **Audio und MIDI** | Treiber, Ausgang, Samplerate, Puffergröße, MIDI-Eingang. Die Wahl wird gespeichert. Gerätewechsel im Betrieb (Kopfhörer abziehen) geht ohne Absturz; die App meldet ihn kurz in der Statuszeile. |
| **Klaviatur** | Bildschirm-Klaviatur unten, einblendbar. Computertastatur als Klaviatur (ein Schalter, Standard an in der App), Oktave mit Y/X (Vorschlag, Frage 5). Nur in der App; im Plugin gehört die Tastatur dem Host. |
| **Tempo** | Eigenes Tempo mit Start, Stopp und Tap in der Kopfzeile. Stoppt es, läuft der interne Beat-Zähler weiter (Regel aus `CLAUDE.md`), die Anzeige sagt „Beat“. |
| **MIDI-Learn** | Regler per Rechtsklick „MIDI-Learn“ anklicken, am Controller bewegen, Zuordnung gespeichert und wieder löschbar. Gilt auch für Macros. |
| **Aufnahme** | Knopf „Aufnehmen“ mit Zeitanzeige, schreibt WAV 24 Bit in einen gewählten Ordner. Der Dateiname steht nach dem Stopp in der Statuszeile. |
| **Effekte** | Chorus, Delay, Hall, je Dry/Wet und Ein/Aus, im Bereich „Klang“ der Einfach-Ansicht. Reihenfolge fest, wie im Plan. |
| **Einstellungen** | Audio/MIDI, Sprache (Abschnitt 9), Theme (global), Ordner für Aufnahmen, Über-Dialog (Version, Commit, Quellcode-Link, Lizenzen). |
| **Testfenster** (nur Entwickler-Build) | Eigenes kleines Fenster, immer vor dem Plugin, zeigt die Zeilen des Testprotokolls mit „ok“/„nok“ und Kommentar, schreibt in die Protokolldatei zurück. Nur mit CMake-Schalter gebaut, in CI-Artefakten und Releases aus. Kein Overlay, weil es die getestete Oberfläche verdecken würde. Paket 12. |

## 11. Nicht in Phase 2

Warp-Morph, Canvas-Auto-Layout, Knoten auf Kabel ziehen, Theme-Editor in der App, MCP-Anzeige und Aktivitätsprotokoll (Phase 4), Würfel (Phase 3), Screenreader.

## Offene Fragen für Maxx

1. **Macro-Lernmodus in Phase 2?** Empfehlung: Ja, das Menü im Paket 5 und der Lernmodus teilen sich fast den ganzen Code, und der Lernmodus ist für die Testperson ohne DAW der schnellere Weg.
2. **Entscheidungspunkt Zoom in der Kopfzeile:** Zusätzlich zur HiDPI-Skalierung ein eigener Zoom (75–200 %)? Der Plan sagt „frei skalierbar mit Zoomfunktion“, nennt aber keinen Bereich. Empfehlung: 75–200 %, global gespeichert.
3. **Kurve für Filter und Shaper:** Der Review nennt nur Osc, Pitch, Amp, Gate, Note-Index. Empfehlung: Shaper zeigt die Übertragungskurve (Eingang gegen Ausgang), Filter die Reaktion auf einen Beispielton; wenn Dir das für Phase 2 zu viel ist, bleibt die Kurve dort leer mit Hinweis.
4. **Knotenlage im Patch speichern?** Das Patchformat 1.0 kennt nur Slots. Empfehlung: Lage im Patchformat 1.1 ablegen (passt zur Migration in Paket 2), sonst springen die Knoten bei jedem Laden zurück.
5. **Tasten der Computer-Klaviatur in der App:** Empfehlung: Reihe A–L als weiße, W E T Z U als schwarze Tasten, Y/X für die Oktave (deutsche Belegung). Die Tasten gehören nur der App.
6. **Linienstil und Port-Form je Signaltyp** (Abschnitt 6) sind mein Vorschlag, `PLAN.md` legt sie nicht fest. Empfehlung: so übernehmen.
7. **Platzhalter in der Kopfzeile** für CPU, MIDI und MCP schon in Phase 2? Empfehlung: Nur die CPU-Anzeige jetzt (Messung läuft ohnehin), MIDI-Lampe in der App, MCP erst in Phase 4.
8. **Hilfe per Tastatur (F1):** Hosts fangen Funktionstasten ab. Empfehlung: F1 versuchen und zusätzlich ein Symbol „?“ im Tooltip; kein eigenes Kürzel erfinden, bis der Live-Test es zeigt.
