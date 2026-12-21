# Spezifikation Oberfläche v1.0 (Phase 2)

**Status:** Entwurf, Review durch Maxx ausstehend.
**Gilt für:** Plugin (VST3, AU) und Standalone-App auf macOS Apple Silicon. Windows bleibt Ziel, ist aber zurückgestellt (19.12.2026).
**Quellen:** `PLAN.md` (Abschnitte „Oberfläche: Patch-Canvas, Formeleditor, HiDPI“, „Bedienung für Einsteiger“, „Bedienung und Oberfläche“, „Dokumentation und Texte“, „Effekte und Standalone-App“, „Teststrategie und Abnahme“), `PLAN-phase2.md`, `UI-einfach.md` (Stand Phase 1). Farben, Schriften und Formen stehen in `SPEC-themes-v1.0.md`, nicht hier.

Diese Spec erfindet keine Produktentscheidungen. Wo `PLAN.md` etwas offen lässt, steht die Festlegung von Maxx in „Entscheidungen“; die früheren Vorschläge sind am 20.12.2026 freigegeben.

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
- **Kopfzeile (immer da):** Name mit Zusatz „Formel-Synthesizer“, Preset-Menü, Rückgängig und Wiederholen, Ansichtswechsel, Theme-Auswahl, Master-Regler, Pegelanzeige mit Clip-Lampe, Einstellungen (Sprache), **Panik** (siehe unten). CPU-Anzeige, MIDI-Lampe und MCP-Anzeige sind laut Review vorgesehen, gehören aber zu späteren Phasen (MCP: Phase 4) und werden in Phase 2 nur als Platz in der Kopfzeile freigehalten.

**Panik (neu, 21.12.2026; Anlass: Die Testperson trug als Amp `1` ein, losgelassene Noten fallen nie ab und stapeln sich).** Knopf „Panik“ (en „Panic“) in der Kopfzeile, in Plugin **und** App, in der normalen Kopfzeile mit Beschriftung, in der kompakten (unter 960×600) als Symbol (gefülltes Rechteck, mindestens 18 Punkte, Tooltip erklärt ihn). Er wirkt auf dem Audio-Thread ohne Sperre (ein atomarer Zähler, nie blockierend, keine Speicheranforderung): alle Stimmen blenden in 2 ms aus (wie CC 120), das Sustain-Pedal geht hoch, gehaltene Computer- und Bildschirmtasten der App werden losgelassen (damit nichts neu startet), und die Effekt-Schwänze (Chorus, Delay, Hall) blenden in etwa 30 ms linear aus und werden danach gelöscht. **Vorschlag, von Maxx zu bestätigen (21.12.2026):** Panik löscht auch die Schwänze, anders als CC 120 (Effekte-Spec Abschnitt 5). **Grund:** Wer Panik drückt, will Ruhe; ein Hall, der noch 6 Sekunden nachklingt, wäre eine Überraschung. Ein Rest unter −80 dB (das 5-Hz-Filter der Ausgangsstufe, kein Hall) klingt noch einige 10 ms ab. Tastenkürzel **nur in der Standalone-App: Esc**, und nur wenn kein Textfeld den Fokus hat; im Plugin gibt es kein Kürzel (die Tasten gehören dem Host). Der Knopf nimmt keinen Tastaturfokus an (die Leertaste bleibt das Halten-Pedal der App).

**Hinweis zur Ursache (SQN-P040, Warnung, kein Fehler):** Liest die Amp-Formel nichts, das sich nach dem Loslassen ändert (nur Zahlen, Konstanten, `note`, `vel`, `freq`, `sr`, `modwheel`, Regler und Macros, keine Zeit, kein `gate`, kein `t_off`, keine Slots, keine Funktionen mit Gedächtnis), zeigt die Statuszeile in Gelb „Amp fällt nach dem Loslassen nicht ab: Noten klingen bis zu 30 s weiter. Tipp: mit gate oder t_off multiplizieren.“ mit Hilfeseite. Die Prüfung ist absichtlich vorsichtig: ein unbekannter Name zählt als „kann fallen“, es gibt keine Warnung bei Werks-Presets und Vorlagen (getestet).

**Warum der Wechsel Einfach/Experte bleibt:** Der Einsteiger-Test (Abnahme) misst die Einfach-Ansicht. Der Experte darf alles zeigen, ohne diesen Test zu verschlechtern.

## 3. Einfach-Ansicht

| Thema | Regel | Warum | Paket |
| --- | --- | --- | --- |
| **Macro per Rechtsklick binden** | Rechtsklick auf einen Regler öffnet ein Menü mit „Mit Macro verbinden“ → M1 bis M8 und „Verbindung lösen“. Der Regler zeigt einen Ring mit dem Bereich, den das Macro überstreicht. Der Ring lässt sich ziehen. Eine Liste in „Regler“ zeigt alle Verbindungen. Macros sind je Preset umbenennbar. | Macros an Regler zu binden ist die wichtigste Bedienung der Einfach-Ansicht; ohne sie bleiben die acht Macros leer. | 5 |
| **Macro hat Vorrang vor Automation** | Ist ein Regler an ein Macro gebunden, steuert das Macro und die eigene Host-Automation des Reglers wird ignoriert. Die Zeile zeigt dazu einen Hinweis (Tooltip an Regler, Ring und Bereichsanzeige): „Automation ruht, solange M1 steuert.“ (Maxx, 20.12.2026) | Sonst wüsste man nicht, warum eine automatisierte Bewegung nichts bewirkt. | 5, 6 |
| **Macro-Lernmodus** | Macro anklicken, dann den Regler bewegen: Beide sind verbunden. Der Modus endet mit Esc oder zweitem Klick. Der Lernmodus kommt in Phase 2. | Zweiter Weg aus dem Review; für manche natürlicher als ein Menü. | 5 |
| **Vorlagen-Auswahl beim leeren Start** | Eine neue Instanz zeigt zuerst eine Auswahl: die zehn Vorlagen-Formeln, einige Instrumenttypen, „Leer“. Jede Vorlage klingt sofort. Das Plugin öffnet nie mit einem stummen Patch. Ein geladener Host-Zustand überspringt die Auswahl. | Ein leeres oder stummes Plugin wirkt kaputt. | 5 |
| **Slot an/aus (Bypass)** | In der Kopfzeile jedes Slots, rechts neben dem Statuspunkt, ein Schalter (Symbol Ein/Aus, mindestens 26 × 26, also über 18 pt; auch bei 800 × 500). Aus: Die Formel bleibt, der Slot wirkt wie nicht da (neutrale Werte: SPEC-formelsprache „Slot aus (Bypass)“); Kopfzeile, Formel und Kurve sind abgeblendet (Deckkraft 55 %), der Schalter und die Zeilenknöpfe bleiben voll lesbar. Der Zustand steckt auch in der Form (Ring mit Strich = an, Ring mit Querstrich = aus), nicht nur in der Helligkeit. Tooltip nennt den Zustand und was ein Klick tut. Ein Klick ist ein Undo-Schritt. Im Canvas wird ein ausgeschalteter Knoten abgeblendet gezeichnet, seine Kabel bleiben. Derselbe Schalter ist der Host-Parameter „Slot n On“ (nach Position). **Entschieden (Maxx, 21.12.2026):** Schalter, abgeblendete Darstellung, Host-Parameter. *Vorschlag, von Maxx zu bestätigen (21.12.2026): Deckkraft 55 % im Slot-Panel, 45 % im Canvas, Platz rechts neben dem Statuspunkt.* | Ein Slot probeweise stumm zu schalten, ohne die Formel zu verlieren, ist der häufigste Handgriff beim Klangbau. Die Abblendung zeigt auf einen Blick, was gerade nicht klingt. | 2 |
| **Statusanzeige je Slot** | Ein kleiner Punkt je Slot: grün (in Ordnung), gelb (Warnung, Klang läuft), rot (Fehler, letzter gültiger Klang läuft weiter). Klick zeigt die Meldung in einfachen Worten mit Fehler-ID und „Hilfe“. Die Rechenrate des Slots (schnell/langsam) steht im Experten-Kopf des Slots, mit dem Grund, wenn sie angehoben wurde. Die Farbe wird nie allein genutzt: Punkt, Haken (✓), Dreieck (!) und Kreuz (✕) unterscheiden die Zustände zusätzlich. | Warnungen aus den Mathe-Regeln brauchen einen Platz, sonst bleiben sie unsichtbar; Farbe allein reicht nicht bei Rot-Grün-Schwäche. | 5 |
| **Rückgängig und Wiederholen** | Zwei Knöpfe in der Kopfzeile, grau wenn nichts zu tun ist. Tasten (Cmd/Strg+Z, Umschalt+Cmd/Strg+Z, Cmd/Strg+Y) wirken nur im Plugin-Fenster mit Fokus. Ein Tippschub im Formelfeld ist ein Schritt. Preset-Wechsel und „Patch laden“ sind ein Schritt. Die Hilfe sagt, dass der Verlauf pro Plugin-Instanz gilt und nicht der des Hosts ist. | Hosts fangen Tasten oft ab; Knöpfe gehen immer. | 5 |
| **Wann klingt eine Änderung** | Eine gültige Formel wird nach 400 ms ohne Tippen übernommen (Anzeige „übernommen“). Fehler erscheinen erst nach etwa 800 ms; davor nur eine neutrale Markierung. Bis dahin spielt der letzte gültige Klang. | Unfertiger Text soll nicht klingen, und rote Fehler beim Tippen schrecken Einsteiger ab. Umgesetzt in Paket 4 (`SlotRow::kCommitPauseMs` und `kErrorDelayMs` in `src/plugin/SlotPanel.h`); die Statuszeile zeigt in der Wartezeit ebenfalls nichts Rotes. | 5, 6 |
| **Eine Wahrheit für Konstanten** | Die Zahl im Text ist der Standardwert, der Regler der aktuelle Wert, der Kurvengriff bewegt den Regler. Weicht der Regler ab, steht ein Punkt neben der Zahl; „Wert in Formel übernehmen“ gleicht den Text an. Ändert man die Zahl im Text, springt der Regler auf den neuen Standard. | Sonst weiß man nicht, was gespeichert wird. | 5, 6, 7 |

## 4. Formeleditor

Alle Funktions-, Eingangs-, Regler- und Konstantendaten kommen aus `core/reference/functions.json` (Arten `function`, `stateful`, `input`, `constant`, Gruppen und Rollen dort). Im Editor steht kein einziger Funktionsname und kein Beschreibungstext, der nicht aus dieser Datei stammt. **Warum:** Eine Quelle für Referenz, Tooltips, Editor und MCP.

| Teil | Regel | Paket |
| --- | --- | --- |
| **Syntaxfarben** | Eigene Farbe je Art: Funktion, Zustandsoperator (`stateful`), Eingang (`freq`, `s1` …), Regler (`k1`–`k64`, `m1`–`m8`), Konstante, Zahl, Operator und Klammer, Kommentar. Die Farben sind Theme-Token (`syntax*`). Fehlerstelle: roter Unterstrich plus Symbol am Rand, nicht nur Farbe. | 3, 6 |
| **Vervollständigung** | Nach zwei Buchstaben erscheint eine Liste der passenden Funktionen, Eingänge, Regler und Konstanten, **gefiltert nach der Rolle des Slots** (Note-Index ohne `freq` und `s1`–`s8`). Jede Zeile zeigt den Einzeiler aus der Referenz. Pfeiltasten wählen, Tab oder Enter übernimmt und setzt bei Funktionen die Klammern, Esc schließt. Die Liste öffnet sich nicht in Kommentaren und nicht mitten in Zahlen. | 6 |
| **Hinweis zu den Argumenten** | In einer offenen Klammer steht die Signatur (`sig` aus der Referenz), etwa `clamp(x, lo, hi)`, das fällige Argument fett. Bei verschachtelten Klammern gilt die innerste offene. | 6 |
| **Hilfe beim Überfahren** | Ein Funktionsname zeigt nach kurzer Verzögerung Signatur, Einheit und Einzeiler. **Cmd-Klick** (Windows: Strg-Klick) öffnet die Hilfeseite der Funktion in der Hilfe-Ebene im Fenster. Ohne Maus: Cursor auf den Namen, Tastenkürzel (F1) zeigt dasselbe. | 6 |
| **Panel „Funktionen“** | Suchfeld, Liste nach Rolle und Gruppe sortiert. Klick fügt an der Schreibmarke ein, Hovern zeigt dieselbe Zeile wie die Vervollständigung. Funktionen, die für die Rolle des Slots nicht gelten, sind ausgegraut mit Grund. | 6 |
| **Umsetzung Paket 6** | Abweichungen und Auslegung: (1) Die Sprache kennt in Version 1 keine Kommentare; die Farbe `syntaxComment` bleibt für später, und es gibt keine Sonderregel „nicht in Kommentaren“. (2) Der Argumenthinweis nimmt die innerste offene Klammer, die zu einer Funktion gehört; einfache Gruppierungsklammern werden übersprungen, damit `clamp(x * (1 + ` weiter `clamp` zeigt. (3) F1 öffnet die Hilfeseite des Namens an der Schreibmarke (oder des Aufrufs, in dem sie steht); ob das Kürzel im Host ankommt, zeigt der Live-Test. (4) Die Vervollständigung bietet `s1` bis `s<n-1>` nur für Slots darunter, `k1`–`k64`, `m1`–`m8`, `morph1`–`morph4` einzeln an. (5) Das Panel „Funktionen“ ist ein vierter Reiter rechts neben „Klang“, „Regler“ und „Morph“. | Festgehalten, damit die Spec den Code beschreibt. | 6 |
| **Fehler** | Wie in Phase 1: Alltagstext aus dem Fehlerkatalog, Position als Unterstrich und „bei Zeichen N“, Fehler-ID, Knopf „Hilfe“. | 6 |

### Legende am Slot (21.12.2026)

Jeder Slot hat in der Kopfzeile einen Schalter „Legende“ (mindestens 18 Punkt hoch, ebenso im kompakten Layout). Er zeigt oder versteckt unter der Formel eine kleine Tafel für die **aktuelle Rolle** des Slots. Die Tafel folgt einem Rollenwechsel sofort. Wünsche der Testperson (ohne Synthesizer-Wissen, mag Mathe): Sie soll an jedem Slot sehen, was die Formel lesen darf und was ihr Wert bedeutet, ohne die Referenz zu öffnen.

| Teil | Regel | Warum |
| --- | --- | --- |
| **Eingänge** | Eine Zeile je Eingang, den die Rolle lesen darf: Name, Einzeiler, Einheit in eckigen Klammern (alles aus `functions.json`, Arten `input`, Spalte `roles`). `k1`–`k64` und `m1`–`m8` je eine Zeile. `s1` bis `s(n−1)`: eine Zeile je Slot **davor** mit Rolle, Name und Einheit seines Ausgangs; beim ersten Slot und beim Note-Index-Slot (läuft vor allen anderen) steht „keine“ mit Grund. `morph1`–`morph4` und `xy` stehen nur, wenn der Knoten existiert und seine Eingänge unter diesem Slot liegen (dieselbe Regel wie bei den Kabeln, `SQN-P037`). | Die Liste ist genau das, was der Prüfer zulässt: dieselbe Quelle wie Vervollständigung und Referenz |
| **Ausgang** | Name der Rolle, Einheit und Wertebereich fett, darunter der Text, was der Wert bewirkt und wie er begrenzt wird. Die Texte stehen unter `role_outputs` in `functions.json` (Deutsch und Englisch), daraus entstehen auch der Katalog und die Referenzseite `reference/roles.md`. Nichts davon steht im UI-Code | Eine Quelle für Referenz, Tooltips, Editor und MCP |
| **Klick auf einen Namen** | Schreibt den Namen an der Cursor-Stelle in die Formel, wie Tippen (eine Rückgängig-Stufe nach der Tipp-Pause). `k1–k64` fügt `k1` ein, `m1–m8` fügt `m1` ein | Weniger Tippfehler, und die Testperson lernt die Namen |
| **Höhe** | Die Tafel bricht Zeilen um und macht die Slot-Zeile entsprechend höher; die Liste scrollt. Geprüft bei 960×600 und 800×500, 100 % Zoom, Deutsch und Englisch | Nichts abgeschnitten |
| **Voreinstellung** | Versteckt. Zahnrad-Menü „Legenden immer zeigen“ (gespeichert in `settings.xml`, Schlüssel `slot_legends`) setzt die Voreinstellung für alle Slots und hebt frühere Einzelwahlen auf. Der Schalter am Slot gilt danach nur für diese Sitzung | **Vorschlag, von Maxx zu bestätigen (21.12.2026)** |
| **Weitere offene Punkte** | (1) Zwei Spalten bei breitem Fenster statt einer langen Liste. (2) Konstanten (`pi`, `tau`, `phi`, `e`) stehen nicht in der Tafel, nur in der Referenz. (3) Der Name der Rolle im Ausgang nutzt den Namen aus dem Rollen-Menü | **Vorschlag, von Maxx zu bestätigen (21.12.2026)** |

## 5. Kurvenanzeige je Rolle

| Rolle | Zeigt | Einheit der Achsen |
| --- | --- | --- |
| Osc | eine Periode der Wellenform | Umdrehungen (0–1) waagerecht, Pegel senkrecht |
| Pitch | Verlauf über die Zählzeit | Halbtöne senkrecht |
| Amp | Verlauf über die Zählzeit | linear senkrecht |
| Filter, Shaper | Übertragungskurve oder Wirkung auf eine Beispielwelle | linear |
| Gate | Pulse | Ein/Aus |
| Note-Index | Stufen | Stufennummer |

Die Zählzeit ist die Zeit seit Notenbeginn in Beats, nicht „Takt“. **Warum je Rolle:** Eine Kurve „der Formel“ gibt es nicht; ein Oszillator ist eine Periode, eine Hüllkurve läuft über Zeit.

- **Griffe:** Eine Konstante, die als Regler im Pool liegt und sich einer Kurvenstelle zuordnen lässt, bekommt einen Griff. Ziehen bewegt den **Regler**, nicht den Text (Abschnitt 3, „Eine Wahrheit“). Während des Ziehens ist es eine Host-Geste. Griffgröße mindestens 12 logische Punkte Trefferfläche.
- **Daten:** Aus dem Audio-Thread über eine lock-free Warteschlange, gezeichnet mit etwa 60 Bildern pro Sekunde (Abschnitt 1). Kein Griff verändert den Audio-Thread direkt.
- **Beschriftung:** Slot, Rolle und Einheit stehen in der Kurve („S2 · y(t)“ wie im Mockup).

**Umsetzung Paket 7:** Freigegeben (Maxx, 20.12.2026). Die Live-Marke der laufenden Stimme kam danach (siehe unten). (1) **Daten:** Die Kurve wird auf dem Message-Thread aus der kompilierten Formel gerechnet (eigener Auswerter, gleiche Bytecodes und eigene Mathe-Bibliothek), nicht aus dem Audio-Thread. Eine Vorschau hängt nur vom Patch ab; so gibt es weder Warteschlange noch Sperre, und der Audio-Thread bleibt unberührt. Eine Live-Marke der laufenden Stimme bräuchte die Warteschlange und ist nicht Teil dieses Pakets. (2) **Bilder:** Gezeichnet wird nur, was sichtbar ist (JUCE fasst Neuzeichnen auf höchstens ein Bild pro Bildschirmwechsel, etwa 60 pro Sekunde, zusammen); eine verdeckte Kurve rechnet und zeichnet nichts. (3) **Beispielnote:** A4, 120 BPM, Taste drei Beats gehalten, dann losgelassen; die Zeitachse zeigt vier Beats. (4) **Filter:** Frequenzgang in dB über Hz (logarithmisch) für die Cutoff-Formel bei Notenbeginn, Strich beim Beispielton A4, schwache Linie = ein Beat später. dB statt „linear“, weil die Resonanzspitze sonst nicht lesbar ist. (5) **Griffe:** Jeder Regler, den die Formel liest und der die Kurve bewegt, bekommt einen Griff an der Stelle, an der die Kurve am stärksten reagiert (Filter: ein Griff auf dem Cutoff). Ist der Regler an ein Macro gebunden, hat das Macro Vorrang: der Griff ist hohl, bewegt nichts und sagt im Tooltip warum. Doppelklick setzt den Standardwert. (6) Delay-Speicher gibt es in der Vorschau nicht (ein `delay` liefert 0); Morph-Ausgänge sind 0.

**Live-Marker (Entscheidung Maxx 21.12.2026: Kurven animieren).** (1) **Zeitkurven** (Pitch, Amp, Gate, Note-Index): ein leuchtender Punkt mit kurzem Schweif (8 Punkte, 30 ms Abstand) läuft an der echten Stelle der Stimme entlang. Gehalten bleibt er bei Beat 3 stehen (dort beginnt der Release der Beispielkurve), nach Note-Off wandert er in den Release-Teil. Das y des Punktes ist der Kurvenwert an dieser Stelle aus den Daten, die die Anzeige schon hat; der Audio-Thread rechnet nichts. (2) **Kurven über eine Periode oder einen Pegel** (Osc, Shaper): kein Punkt, die ganze Kurve leuchtet, solange eine Stimme klingt, Helligkeit nach dem Amp-Pegel der lautesten Stimme. (3) **Mehrere Stimmen:** ein Punkt je klingender Stimme, höchstens 4, neueste am hellsten; Unisono-Stimmen einer Note zählen als eine. Stimmen, die gerade wegen Stimmenklau ausblenden, fehlen. (4) Farben und Leuchten nur aus Theme-Token; Glow „Aus“ gibt einen einfachen Punkt ohne Halo. (5) Schalter im Zahnrad-Menü „Kurven animieren“, Standard an, global in `settings.xml` (`animateCurves`). (6) **Datenweg:** Der Audio-Thread schreibt pro `process()`-Aufruf je Stimme Zeit seit Note-On, seit Note-Off, Amp-Pegel, Gate, Note und Startzähler in einen festen Zwischenspeicher ohne Sperre (`core/include/sqn/live.h`, ein Schreiber, Leser wiederholt bei Überschneidung). Der Oberflächen-Thread liest mit 30 Hz, nur solange die Kurve sichtbar und der Schalter an ist; neu gezeichnet wird nur die Kurve.

*Vorschlag, von Maxx zu bestätigen (21.12.2026):* (a) **Filter:** Die Filter-Kurve hat die Frequenz auf der x-Achse, keine Zeit; ein laufender Punkt wäre irreführend. Sie leuchtet deshalb wie Osc und Shaper als Ganzes (in der Entscheidung stand der Filter bei den Zeitkurven). (b) **Shaper-Punkt am Eingangspegel x** entfällt: der Eingang liegt nur im Stimmenpuffer und wäre nur mit zusätzlichem Kopieren im Audio-Thread zu haben; es gibt nur das Leuchten. (c) **Zeitachse:** Die Kurve zeigt 4 Beats bei 120 BPM; der Punkt läuft nach echten Sekunden (2 Beats je Sekunde), nicht nach dem Host-Tempo. Eine Stimme, die länger als 1,5 s gehalten wird, steht bei Beat 3; ein früher Release springt nach Beat 3. (d) **Leuchten ohne Glow:** Bei Glow „Aus“ wird die Kurve beim Klingen nur heller (kein Halo). (e) Der Tooltip der Kurve nennt die Live-Marke, wenn die Animation an ist.

Paket: 7.

## 6. Patch-Canvas, Etappen a bis c

Entscheidung 20.12.2026: In Phase 2 nur a bis c. Auto-Layout, Knoten auf ein Kabel ziehen (Einschalten), Rechtsklick-Menü mit allen Funktionen, Mini-Kurve im Knoten und Bausteine-Bibliothek kommen später. **Warum:** Das Canvas ist der größte Einzelposten; die Etappen halten das Gate erreichbar.

| Etappe | Inhalt | Paket |
| --- | --- | --- |
| **a) Graph anzeigen** | Knoten für alle Slots, Kabel für jede Verkettung. Knoten stehen von links nach rechts in der Reihenfolge der Slot-Nummer. Der Knoten zeigt Nummer, Rolle, Name, Statuspunkt und die Ein-/Ausgänge. Doppelklick öffnet den Formeleditor des Slots. Das Canvas liest denselben Graphen wie die Slot-Liste. | 8 |
| **b) Kabel mit Typprüfung** | Kabel ziehen vom Ausgang zum Eingang. Beim Ziehen leuchten nur passende Eingänge auf. Nur vorwärts: Beim Ziehen von Slot m sind die Eingänge aller Slots mit Nummer m oder kleiner ausgegraut, ein Hinweis nennt den Grund („Ein Slot liest nur Slots mit kleinerer Nummer“). Eine falsche Verbindung ist unmöglich, nicht nur verboten. Kabel lösen: auswählen, Entf oder Rückschritt. Alles ist ein Undo-Schritt. | 8 |
| **c) Knoten ziehen, Zoom, Pan** | Knoten frei verschiebbar; die Slot-Nummer bleibt sichtbar, und die Reihenfolge links nach rechts ist ein Hinweis, kein Zwang. Die Lage wird im Patch gespeichert. Zwei-Finger-Scrollen verschiebt, Zusammenziehen oder Cmd/Strg plus Rad zoomt, Leertaste plus Ziehen verschiebt. Knöpfe „Alles zeigen“ und „Auf Auswahl zoomen“. Nichts verlangt die mittlere Maustaste. | 8 |

**Umsetzung Paket 8 (21.12.2026, Etappen a bis c):** (1) **Ort:** eigener Tab „Canvas“; er nimmt die ganze Breite und ersetzt die Slot-Liste, solange er offen ist (die Tab-Leiste bleibt, um zurückzukommen). Doppelklick auf einen Slot wechselt zur Slot-Liste und setzt den Cursor in seine Formel. (2) **Knoten:** die Slots, die vorhandenen Morph-Knoten, das XY-Pad, die acht Macros und der Ausgang. **Kabel** sind das, was der Patch wirklich liest: `sN`, `mN`, `morphN`, `xy`, `xy_x`/`xy_y` in einer Formel, die Tonhöhenquelle eines Osc, die Eingänge eines Morph-Knotens und die Ecken des Pads; abgeleitet (nicht auf dem Canvas änderbar) sind Macro → Regler → Formel, was eine Steuerformel liest, und die Kabel zum Ausgang. (3) **Ziehen:** nur von einem Ausgang (rechts) zu einem Eingang (links). Passende Eingänge leuchten, die übrigen werden grau, der Grund steht unten; ein Ablegen auf einen grauen Eingang tut nichts. Regeln: nur vorwärts, Pitch-Eingang nur Pitch-Slots, Morph-Knoten und Pad nur gleiche Einheit, Note-Index liest nur Macros und die Pad-Lage, das Pad braucht erst alle vier Ecken (Tab „Morph“). (4) **Kabel zu Formelbearbeitung** (Freigegeben (Maxx, 21.12.2026)): ein neues Lese-Kabel hängt ` + sN` an die Formel des Ziels (eine leere oder `0`-Formel wird `sN`); Entf auf einem Kabel nimmt den Term heraus, oder die Zahl wird zu `0`, wenn das Lesen mitten in einem Ausdruck steht, damit die Formel gültig bleibt; ein Eingang eines Morph-Knotens oder Pad-Ecke wird ersetzt, nicht gelöst (Entf auf dem Knoten löscht einen Morph-Knoten). Alles ist ein Undo-Schritt. (5) **Ansicht:** Zwei-Finger-Scrollen verschiebt, Cmd/Strg + Rad und Zusammenziehen zoomen (0,35 bis 2,5, der Punkt unter dem Zeiger bleibt), Leertaste + Ziehen und Ziehen auf der leeren Fläche verschieben; „Alles zeigen“ und „Auf Auswahl zoomen“ in der Kopfzeile des Canvas. Zoom und Ausschnitt gehören nicht zum Patch. (6) **Timer:** die wandernden Signalpunkte (Theme `signalDots`) laufen nur, solange das Canvas sichtbar ist. (7) Die Lage steht im Patch (`SPEC-patchformat` 3b), ein Ziehen ist ein Undo-Schritt.

**Signaltypen** (Audio, Tonhöhe, Steuerung) unterscheiden sich nie nur durch die Farbe:

| Signaltyp | Linienstil | Port-Form |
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
| Mausrad | nur bei gedrückter Taste (Cmd/Strg) |
| Pfeiltasten (mit Fokus) | Wert ändern |
| Rechtsklick | Menü: Macro verbinden, MIDI-Learn (Standalone, Abschnitt 10), Standardwert |

**Warum:** Ohne feste Regeln bedient jeder Regler anders. Das Mausrad nur mit Taste, damit Scrollen in Panels keine Regler verstellt (Phase-1-Rest: Comboboxen ohne Mausrad, Paket 13). Jeder Reglerzug ist eine Host-Geste (`beginEdit`/`endEdit`), damit die Automation verlustfrei aufnimmt. Pakete: 5, 9.

## 8. Fenster

| Thema | Regel | Warum | Paket |
| --- | --- | --- | --- |
| Größe | Standard 960×600 logische Punkte, Minimum 800×500, frei skalierbar. Beim Öffnen wird die Größe auf den Monitor begrenzt. | Ein günstiges Notebook hat wenig Platz (rund 1093×614 nutzbar bei 1366×768 und 125 %). | 9 |
| Kompaktes Layout | Unter 960×600 (Breite oder Höhe) wechselt das Layout: rechte Spalte als Tabs statt Nebeneinander, Kopfzeile ohne Beschriftungen (nur Symbole mit Tooltip), Slot-Liste einspaltig. Die Einfach-Ansicht ist im Minimum 800×500 vollständig nutzbar; der Experte darf dort scrollen. Der Wechsel hat 20 Punkte Hysterese gegen Flackern. | Kein Bedienelement darf außerhalb liegen. | 9 |
| HiDPI | 100, 150 und 200 Prozent: Linien, Kurven, Glow und Text bleiben scharf, Linienstärken aus den Theme-Token sind logische Punkte. Zusätzlich gibt es eine Zoomfunktion in der Kopfzeile (75–200 %, global gespeichert). | Gate-Kriterium. Die Mockups zeigen „150 %“ und „HiDPI“ in der Kopfzeile. | 9 |
| Monitorwechsel | Zieht man das Fenster auf einen Monitor mit anderer Skalierung (oder ändert man sie), werden Glow-Zwischenspeicher, Schriften und Bitmaps neu erzeugt, ohne dass das Fenster springt oder verschwommen bleibt. | Gate-Kriterium. Glow ist ein Zwischenspeicher und hängt an der Pixeldichte. | 3, 9 |
| Hilfe-Ebene | Die Hilfe öffnet innerhalb des Plugin-Fensters, nie als eigenes Fenster. | Hosts können Zusatzfenster verdecken. Bleibt wie in Phase 1. | 6 |

**Umsetzung Paket 9 (21.12.2026):** (1) **Zwei Skalierungen, getrennt:** die **Zoom-Einstellung** (75 bis 200 % in Schritten von 25, Knopf „100 %“ in der Kopfzeile, Menü; auch Cmd/Strg + Plus, Minus, 0) ist der eigene Maßstab des Editors (`setScaleFactor`); Breite und Höhe des Editors bleiben logische Punkte, das Fenster ist so groß wie Punkte mal Zoom. Die **HiDPI-Skalierung des Betriebssystems** (100, 150, 200 %) kommt dazu, ohne dass der Code sie kennt: JUCE gibt jedem Zeichnen die Pixeldichte mit. Gespeichert wird nur der Zoom, global in `settings.xml` (Schlüssel `zoom`, Prozent). (2) **Kompakt** unter 960×600 (Breite oder Höhe, zurück erst ab 980×620): Kopfzeile ohne Beschriftungen, Rückgängig, Wiederholen, Referenz und Theme als gezeichnete Symbole (Pfeile, „f(x)“, drei Punkte) mit Tooltip. Die rechte Spalte ist schon seit Phase 1 ein Tab-Feld und die Slot-Liste einspaltig; sie ändern sich nicht. Tab-Leiste: Schrift 13 Punkte (kompakt 12), jeder Tab so breit wie sein Text; der Tab „Regler k1–k64“ heißt jetzt nur „Regler“, weil sonst sechs Tabs nicht nebeneinander passten (Fund der Bilder dieses Pakets; auch bei 960×600). Die rechte Spalte ist mindestens 360 Punkte breit. (3) **Monitor:** die nutzbare Fläche des Monitors, auf dem das Fenster liegt (ohne Menüleiste, Dock, Taskleiste), begrenzt den Zoom so, dass 800×500 plus 40 Punkte Fensterrahmen noch hineinpassen (ein Notebook mit 1093×614 zeigt 200 % als 114 %, die Statuszeile sagt es), und die Größe des Editors auf das, was passt. Der gewählte Zoom bleibt gespeichert und kehrt auf einem größeren Monitor zurück. Der Editor fragt 30-mal pro Sekunde, welcher Monitor es ist und welche Dichte er hat, und passt sich an; Glow-Zwischenspeicher bauen sich beim nächsten Zeichnen mit der neuen Dichte selbst neu. (4) **Größe merken:** ein Plugin-Fenster merkt sich die letzte Größe in logischen Punkten global (`window_size`, „BreitexHöhe“, ein Moment nach der letzten Änderung und beim Schließen); beim Öffnen wird sie auf den Monitor begrenzt; kaputte Werte werden ignoriert. Die Standalone-App speichert stattdessen Lage und Größe ihres Fensters (`app_window`, JUCE-Fensterzustand, auch „maximiert“) und prüft beim Start, dass es auf einem vorhandenen Monitor liegt und hineinpasst. In der App ist der Zoom der Maßstab des Inhalts im Fenster; das Fenster behält seine Pixelgröße und wächst nur, wenn 800×500 mal Zoom sonst nicht hineinpasste. (5) **Freigegeben (Maxx, 21.12.2026):** Zoomschritte 75, 100, 125, 150, 175, 200; der Rahmen von 40 Punkten für Titelleiste und Host-Leiste; Mindestgröße jedes Bedienelements 18 Punkte (13,5 Pixel bei 75 %), im Test geprüft; die Kopfzeilen-Symbole; der Tab „Regler“ ohne „k1–k64“; Zoom-Tasten Cmd/Strg + Plus, Minus, 0. (6) **Grenzen:** unter Windows setzt der VST3-Rahmen die Host-Skalierung mit demselben `setScaleFactor`; sie überschreibt dann den eigenen Zoom (Windows-Test ist aufgeschoben). Das Testfenster des Entwickler-Builds (Paket 12) ist ein eigenes kleines Fenster und folgt nur der HiDPI-Skalierung, nicht dem Zoom.

## 9. Sprachauswahl

- **Auswahl:** „System“ (Standard), „Deutsch“, „English“ (Sprachnamen in der eigenen Sprache, damit man sie in jeder Oberfläche findet), in den Plugin-Einstellungen (Zahnrad in der Kopfzeile). „System“ nimmt die erste Sprache aus den macOS-Einstellungen; andere Sprachen als Deutsch gehen auf Englisch.
- **Gilt global:** Eine Benutzereinstellung auf der Festplatte, für alle Instanzen und die Standalone-App, **nicht im Patch und nicht im Host-Zustand**. Zwei geöffnete Instanzen wechseln gemeinsam.
- **Wechsel im Betrieb:** Alle Texte aktualisieren sich sofort ohne Neuöffnen. Die Hilfe-Ebene lädt die Seite in der neuen Sprache neu.
- **Umgebungsvariable** `SQN_LANG=de|en` bleibt für Tests und Screenshots und hat Vorrang.
- **Warum nicht im Patch:** Ein Preset von einem englischen Kollegen darf Deine Oberfläche nicht umstellen. **Warum eine Auswahl:** Viele Produzenten haben ein englisches System und wollen trotzdem Deutsch (Entscheidung 20.12.2026).
- Paket: 4. Neue Texte kommen nur in die Tabelle `src/plugin/texts.json` (daraus erzeugt `tools/gen_texts.py` die Datei `Texts.h`); der ctest `sqn_texts_generated` prüft, dass jeder Eintrag beide Sprachen und dieselben Platzhalter hat und dass keine Id fehlt oder unbenutzt ist.
- **Umsetzung:** Instanzen im selben Prozess wechseln sofort gemeinsam. Eine Instanz in einem anderen Prozess (ein Host, der Plugins in eigenen Prozessen laufen lässt) übernimmt die Wahl beim nächsten Öffnen des Fensters.

## 10. Standalone-App

Aus demselben Code wie das Plugin. Pakete: 10 (Bedienung), 11 (Effekte), 12 (Testfenster, nur Entwickler-Build). Entscheidung: Die Phase-2-Testperson nutzt die Standalone-App und hat keine DAW, also muss alles unten vor dem Test fertig sein.

| Bildschirm / Funktion | Regel |
| --- | --- |
| **Start** | Öffnet ohne Audiogerät und ohne MIDI-Gerät, ohne Absturz, mit Hinweis „Kein Audioausgang gewählt“ und Weg zu den Einstellungen. Die App fragt nicht nach dem Mikrofon (kein Audio-Eingang). Beim ersten Start erscheint die Vorlagen-Auswahl (Abschnitt 3), und es klingt sofort. |
| **Audio und MIDI** | Treiber, Ausgang, Samplerate, Puffergröße, MIDI-Eingang. Die Wahl wird gespeichert. Gerätewechsel im Betrieb (Kopfhörer abziehen) geht ohne Absturz; die App meldet ihn kurz in der Statuszeile. |
| **Klaviatur** | Bildschirm-Klaviatur unten, einblendbar. Computertastatur als Klaviatur (ein Schalter, Standard an in der App), Oktave mit Y/X . Nur in der App; im Plugin gehört die Tastatur dem Host. |
| **Tempo** | Eigenes Tempo mit Start, Stopp und Tap in der Kopfzeile. Stopp friert `beat` ein, bis „Start“ gedrückt wird; die App öffnet mit laufendem Transport. **Entschieden (Maxx, 21.12.2026)**, Begründung siehe „Start und Stopp“. Die Anzeige sagt „Beat“. |
| **MIDI-Learn** | Regler per Rechtsklick „MIDI-Learn“ anklicken, am Controller bewegen, Zuordnung gespeichert und wieder löschbar. Gilt auch für Macros. |
| **Aufnahme** | Knopf „Aufnehmen“ mit Zeitanzeige, schreibt WAV 24 Bit in einen gewählten Ordner. Der Dateiname steht nach dem Stopp in der Statuszeile. |
| **Effekte** | Chorus, Delay, Hall, je Dry/Wet und Ein/Aus, im Bereich „Klang“ der Einfach-Ansicht. Reihenfolge fest, wie im Plan. |
| **Einstellungen** | Audio/MIDI, Sprache (Abschnitt 9), Theme (global), Ordner für Aufnahmen, Über-Dialog (Version, Commit, Quellcode-Link, Lizenzen). |
| **Testfenster** (nur Entwickler-Build) | Eigenes kleines Fenster, immer vor dem Plugin, zeigt die Zeilen des Testprotokolls mit „ok“/„nok“ und Kommentar, schreibt in die Protokolldatei zurück. Nur mit CMake-Schalter gebaut, in CI-Artefakten und Releases aus. Kein Overlay, weil es die getestete Oberfläche verdecken würde. Paket 12. |

### Umsetzung Paket 10 und Vorschläge (21.12.2026)

Die App ist eine eigene dünne Hülle (`src/plugin/StandaloneApp.cpp`) über demselben Editor und Prozessor wie das Plugin; `SqnProcessor::setAppMode` schaltet die App-Teile ein. Reine Logik (Tastenbelegung, Tap-Tempo, MIDI-Learn-Tabelle, Transport, WAV-Schreiber, Aufnahme) liegt ohne JUCE in `src/app_logic` und hat eigene Tests. Wo die Spec schwieg, gilt der folgende **Freigegeben (Maxx, 21.12.2026)**:

| Thema | Freigegeben (Maxx, 21.12.2026) | Warum |
| --- | --- | --- |
| Leiste unter der Kopfzeile | Tempo (20 bis 300 BPM, Regler und Eingabe), Start/Stopp, Tap, Beat-Anzeige, Aufnehmen mit Zeit, Knopf „Audio und MIDI …“, MIDI-Lampe. Ohne Audioausgang trägt der Knopf den Text „Kein Audioausgang gewählt“ in Warnfarbe und führt zu den Einstellungen | Alles Nötige für den Grundablauf liegt sichtbar an einer Stelle, der Hinweis ist zugleich der Weg |
| Start und Stopp | **Entschieden (Maxx, 21.12.2026):** Die App öffnet mit laufendem Transport (Beat-Zähler läuft mit dem Tempo ab 0), damit Arpeggio-Presets sofort lebendig klingen. „Stopp“ friert `beat` ein: die Anzeige steht, beat-abhängige Formeln und das Arpeggio-Muster halten ihre Stelle. „Start“ setzt den Zähler auf 0 und lässt ihn laufen. | In der App gibt es keinen DAW-Host; ihr eigener Transport ist der einzige Transport. Die Regel „Host gestoppt → interner Zähler läuft weiter“ aus `CLAUDE.md` gilt für Plugins in einem Host und trifft die App deshalb nicht. Ein Stopp-Knopf, der nichts stoppt, wäre irreführend. Im Plugin ändert sich nichts |
| Tap-Tempo | Mittel der letzten fünf Tipps, Pause über 2 s beginnt eine neue Reihe, Grenzen 20 bis 300 BPM | üblich, ein Ausreißer stört wenig |
| Tempo wird nicht gespeichert | Beim nächsten Start gilt wieder 120 BPM | es ist eine Spielgeste, kein Teil des Patches |
| Klaviatur | Streifen unten mit Bildschirm-Klaviatur C2 bis C7, Pitch-Rad (federt zurück), Mod-Schieber (bleibt stehen), Schalter „Halten“, Schalter „Computertastatur“ und Oktav-Anzeige. Ausblendbar im Zahnrad-Menü (gespeichert). Mod und Pitch werden nicht gespeichert | Entscheidung aus Spec 1.1.1; sichtbar, damit die Testperson es findet |
| Computertastatur | Außer den genannten Tasten auch O und P (schwarze Tasten über K und L). Y/X: Oktave, −4 bis +4, die A-Taste ist in Oktave 0 das C4 (Note 60). Leertaste schaltet Halten um (Pedal-Zustand wie CC 64). Tasten mit Cmd, Strg oder Alt zählen nicht (Kürzel bleiben Kürzel). Ein Textfeld mit Fokus behält seine Tasten. Der Schalter wird gespeichert, Standard an | verhindert, dass Tippen in Formeln Töne spielt und Cmd+Z stört |
| Hängende Töne | Die Tasten werden 30-mal pro Sekunde gegen den echten Tastenzustand geprüft; verliert das Fenster den Fokus, enden die Töne | kein Dauerton nach Fensterwechsel |
| MIDI-Learn | Rechtsklick auf Macro, Regler, Morph-Position, Master und Glide: „MIDI-Learn“ und „MIDI-Zuordnung löschen (Controller n)“; Esc bricht ab. Ein Controller steuert einen Regler und ein Regler hört auf einen Controller (neue Zuordnung ersetzt die alte). Nicht lernbar: CC 0, 6, 32, 38, 64 und 120 bis 127. Kanal egal. Wert 0 bis 127 wird 0 bis 1 des Host-Parameters; Controller 1 (Modrad) darf zugleich weiter das Modrad sein. Gespeichert global in `settings.xml` (Schlüssel `midi_learn`), nicht im Patch. Zahnrad: „Alle MIDI-Zuordnungen löschen“. Ein an ein Macro gebundener Regler: das Macro hat Vorrang (20.12.2026) | nur Host-Parameter lassen sich ohne Umbau steuern; die Liste ist eingefroren |
| Aufnahme | Knopf „Aufnehmen“ schreibt WAV 24 Bit (ganzzahlig, keine Dither) stereo, in der Samplerate des Geräts, nach dem Limiter (was man hört). Ordner: Wahl der Person (Zahnrad oder Einstellungen), sonst `~/Musik/Sine Qua Non` (wird angelegt). Name `SQN JJJJ-MM-TT HH-MM-SS.wav`. Wechselt das Gerät seine Samplerate oder wird die Platte voll, endet die Aufnahme mit Meldung, die Datei bleibt gültig. Schließen des Fensters beendet die Aufnahme sauber | der Plan nannte „WAV mit 32 Bit Fließkomma oder 24 Bit mit Dither als Auswahl“ als Wunsch für später; hier gilt die einfache Fassung |
| Geräte | Audio-Eingang gibt es nie (0 Kanäle, keine Mikrofon-Abfrage). Beim ersten Start sind alle vorhandenen MIDI-Eingänge an; neu angeschlossene werden innerhalb einer Sekunde eingeschaltet. Verschwindet das Audiogerät, sucht die App 20 s lang jede Sekunde nach dem zuletzt gewählten. Die Auswahl steht in `settings.xml` (`app_audio`) | die Testperson soll nichts einstellen müssen |
| Patch | Die App merkt sich den letzten Patch (`app_patch`) und lädt ihn beim nächsten Start (dann ohne Vorlagen-Auswahl) | man verliert nichts beim Beenden |
| Über-Dialog | Zahnrad-Menü „Über Sine Qua Non …“: Name mit Zusatz, Version, Commit, Quellcode-Link, Lizenz AGPL-3.0, Hinweis auf Schriftlizenzen, „kein Netzwerk, keine Telemetrie“ | Pflicht aus der Tabelle oben |
| Texte des JUCE-Auswahldialogs | Auf Deutsch übersetzt über eine Tabelle in `texts.json` | die Oberfläche soll nicht zwischen den Sprachen springen |
| Fenster der App | Titel „Sine Qua Non – Formel-Synthesizer“, Mindestgröße 800×500 (Inhalt), Größe und Lage werden gespeichert (Schlüssel `app_window`, Paket 9) | die Testperson soll das Fenster so vorfinden, wie sie es verlassen hat |

## 11. Nicht in Phase 2

Warp-Morph, Canvas-Auto-Layout, Knoten auf Kabel ziehen, Theme-Editor in der App, MCP-Anzeige und Aktivitätsprotokoll (Phase 4), Würfel (Phase 3), Screenreader.

## Entscheidungen (Maxx, 20.12.2026)

Alle acht Empfehlungen aus dem Entwurf sind übernommen. Freigegeben am 20.12.2026; die Werte dürfen im umsetzenden Paket am Bildschirm feinjustiert werden.

1. **Macro-Lernmodus** kommt in Phase 2 (Paket 5), zusammen mit dem Menü.
2. **Zoom** in der Kopfzeile: 75–200 %, global gespeichert.
3. **Kurve für Filter und Shaper:** Shaper zeigt die Übertragungskurve, Filter die Reaktion auf einen Beispielton.
4. **Knotenlage** wird im Patchformat 1.1 gespeichert.
5. **Computer-Klaviatur in der App:** Reihe A–L weiß, W E T Z U schwarz, Y/X für die Oktave; die Tasten gehören nur der App.
6. **Linienstil und Port-Form** je Signaltyp wie in Abschnitt 6 (durchgezogen/Kreis, gestrichelt/Raute, gepunktet/Quadrat).
7. **Kopfzeile:** nur die CPU-Anzeige jetzt, MIDI-Lampe in der App, MCP-Anzeige erst in Phase 4.
8. **Funktionshilfe per Tastatur:** F1 versuchen, dazu das Symbol „?“ im Tooltip; kein eigenes Kürzel, bis der Live-Test es zeigt.
9. **Zeiten der Formelübernahme:** 400 ms bis zur Übernahme, etwa 800 ms bis ein Fehler erscheint. Umgesetzt in Paket 4 (`src/plugin/SlotPanel.h`).
