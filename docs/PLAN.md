# Sine Qua Non (SQN) – Projektplan

Dec 19, 2026 · @Markus Fischbacher

**Stand 29.12.2026:** Phase 0 bis 4 sind abgeschlossen (2 und 3 am 25.12.2026 auf Entscheidung von Maxx, nicht alles von Hand geprüft), Phase 5 „Release“ läuft. Die erste Beta `v0.3.0-beta.1` ist seit dem 28.12.2026 als Vorabversion öffentlich, mit MCP-Server. Die Werksbank in `main` hat 99 Presets. Offen sind die Rückmeldungen der Tester (daraus wird `beta.2`), Webseite, Videos, der Test mit fünf Einsteigern, die restlichen englischen Specs und vor 1.0 das Apple-Konto. Einzelheiten: [PLAN-phase5.md](PLAN-phase5.md). Die Reviews weiter unten sind von ihrem jeweiligen Datum.

## Vision und Leitprinzipien

Sine Qua Non (Kürzel SQN) ist ein Synthesizer-Plugin (VST3, auf dem Mac zusätzlich AU), in dem jeder Klang aus mathematischen Formeln entsteht: Kick, Bass, Arp, Pad, Stab, Melody und FX laufen über dieselbe Engine. Es wird in C++ mit JUCE gebaut, läuft auf Mac und Windows (Linux wird mitgebaut, aber nicht getestet) und soll veröffentlicht werden, wenn es gut ist.

- **Eine Engine, viele Rollen:** Jede Formel kann Oszillator, Tonhöhenkurve, Hüllkurve, Filter-Modulation, Shaper, Gate oder Notenindex sein. Die Instrumenttypen sind Presets, keine eigenen Engines.
- **Musik zuerst:** Regler tragen musikalische Namen. Die Mathematik wird erklärt (Tooltips), sie ist keine Voraussetzung.
- **Daten statt Code:** Themes, Bausteine und Presets sind Dateien und lassen sich ohne Neuübersetzung erweitern.
- **Eine Befehlsschicht:** Oberfläche, Würfel und MCP-Server nutzen dieselben Patch-Befehle. Prüfung, Undo und Redo gibt es dadurch nur einmal.
- **Sicher im Audio-Thread:** Die Audio-Verarbeitung blockiert nie, und NaN- oder Unendlich-Werte erreichen den Ausgang nie.
- **Alles automatisierbar:** Jeder Regler, jedes Macro und das XY-Pad lassen sich in der DAW automatisieren.
- **Kein KI-Code im Synth:** Es gibt keinen API-Key und keine Netzwerkanfragen im Plugin. KI-Zugang läuft ausschließlich über einen MCP-Server.

## Entscheidungsübersicht

Diese Tabelle hält alle bisher getroffenen Entscheidungen fest. Die Abschnitte darunter erklären sie.

| Thema | Entscheidung |
| --- | --- |
| Plugin-Format | VST3 mit JUCE (Variante B), AU zusätzlich auf dem Mac, zusätzlich eine Standalone-App, Builds für Mac (nur Apple Silicon) und Windows (getestet), Linux wird nur mitgebaut |
| Veröffentlichung | Ja, wenn das Plugin gut ist. Start quelloffen unter AGPLv3 in einem öffentlichen GitHub-Repository mit CI/CD. Lizenzweg für einen späteren Verkauf vor dem Release prüfen |
| Formel-Eingabe | Text und Bausteine (benannte Funktionen wie `heartbeat()`) |
| Slots | 8, mit der Option auf Erweiterung |
| Tonart | Global, Quantisierungsstärke pro Slot, kein Auslesen aus der DAW |
| Akkord-Modus | Später, die Architektur hält ihn offen |
| Verkettung | Nur vorwärts (Slot n nutzt nur Slots mit kleinerer Nummer) |
| Feedback | Nicht in Version 1, die Architektur hält es offen |
| Patch-Darstellung | Zunächst einfach, danach ein Drag-and-Drop-Patch-Canvas mit Kabeln |
| Morphing | Eigener Morph-Baustein, Steuerung per Macro und Formel ab Start, XY-Pad mit vier Zielen |
| Automatisierung | Alle Parameter von Anfang an, über einen Pool generischer Regler |
| Fenster | HiDPI, frei skalierbar mit Zoomfunktion |
| Themes | Drei mitgeliefert (Neon Cyber als Standard, Industrial, Oszilloskop), Custom Themes als JSON-Dateien |
| Bausteine | Science-Pack als Daten, mit Ein-Satz-Tooltip pro Baustein |
| Würfel | Mutieren und Neu würfeln mit je einem Stärke-Regler, plus Sperren, Seed, Sicherheitsnetz und Verlauf |
| KI | Ausschließlich über einen MCP-Server, kein KI-Code im Synth |
| Hörschleife | Messwert-Analyse als MCP-Werkzeug, spätere Ausbaustufe *(Stand 23.12.2026, Maxx: Die vorhandenen Messwerte kommen in Version 1, auf Wunsch mit Ton der Probe-Wiedergabe; Helligkeit und Attack später, `SPEC-mcp-v0.1.md`, O13 und O14.)* |
| MidiShower | Keine Verbindung, der Synth ist unabhängig |

## Architektur im Überblick

Oberfläche, Würfel und MCP-Server ändern den Patch ausschließlich über eine gemeinsame Befehlsschicht, die jede Änderung prüft, bevor der Audio-Thread sie sieht.

*Diagram: Alle Änderungen laufen durch eine Befehlsschicht, bevor sie den Klang erreichen (Architektur · 5 Ebenen, 1 gemeinsame Befehlsschicht)*

## Engine und Rollen-Slots

Eine Formel liefert pro Moment eine Zahl, und die Rolle des Slots bestimmt, was diese Zahl bedeutet. Dadurch braucht der Synth keine getrennten Engines für Kick, Bass oder Arp.

**Eingaben, die jede Formel kennt:** `t` (Sekunden seit Notenstart), `beat` (Position in Schlägen), `note` (gespielte Note), `vel` (Anschlagstärke), `m1` bis `m8` (Macros), `k1` bis `k64` (Regler aus dem Pool) und `s1` bis `s8` (Ausgänge der Slots).

**Weitere Eingaben für den Notenverlauf:** `gate` (Taste gehalten), `t_off` (Sekunden seit dem Loslassen), `freq` (Grundfrequenz der Note einschließlich Pitch-Bend) und `sr` (Samplerate). Jede Amp-Formel muss definieren, wie die Stimme nach dem Loslassen ausklingt. Ohne diese Definition würde die Stimme beim Loslassen abgeschnitten oder liefe endlos weiter.

| Rolle | Bedeutung der Zahl | Beispiel |
| --- | --- | --- |
| Osc | Der Klang selbst (Audio-Rate) | Sinus mit tanh-Shaper |
| Pitch | Tonhöhenverlauf, die Phase wird aus der Frequenz aufintegriert | Kick-Drop mit Gauß-Kurve |
| Amp | Lautstärkeverlauf | Exponentieller Ausklang |
| Filter | Cutoff-Verlauf | Sweep über 1/x-Sinus |
| Shaper | Verzerrung eines Signals | tanh als Soft-Clipping |
| Gate | Rhythmus, an und aus | Rechteck im Takt |
| Note-Index | Stufe in Skala oder Akkord | Arpeggio mit arcsin(sin()) |

**Technische Eckpunkte**

- **Echtzeit-Sicherheit:** Der Formeltext wird im UI-Thread geparst und in Bytecode übersetzt, der ohne Locks in den Audio-Thread getauscht wird. Eine fehlerhafte Formel lässt den alten Klang stehen und zeigt den Fehler in der Zeile an.
- **Geschwindigkeit:** Die Auswertung läuft blockweise und vektorisiert (SIMD) in einem eigenen kleinen Interpreter. Eine JIT-Lösung wie LLVM ist dafür zu schwer.
- **Zwei Raten:** Osc und Shaper rechnen in Audio-Rate, alle anderen Rollen in Control-Rate. Das spart CPU und ergibt sich aus der Rolle.
- **Stimmen:** Jede Note hat eigene Zeit und eigenen Zustand (Phase, Filter). Entschieden: Die Polyphonie ist einstellbar von 1 bis 32, Standard 16. Ist das Limit erreicht, blendet die älteste Stimme in 2 ms aus und die neue Note startet. Spielmodi sind Poly, Mono (jede Note startet neu) und Legato (die Tonhöhe gleitet per Glide ohne neuen Anschlag). Pitch-Bend ist bis ±24 Halbtöne einstellbar, Standard ±2. Unison-Stimmen zählen zum Limit, weil jede Stimme Rechenzeit kostet.
- **Schutz:** Division durch null, NaN und Unendlich werden abgefangen. Am Ende der Kette sitzen ein DC-Filter und ein weicher Limiter. Der Limiter ist als Schutz an; Du kannst ihn ausschalten, eine KI nicht *(Maxx, 24.12.2026: Es ist Dein Gehör und Dein Klang, aber keine Entscheidung der KI)*.
- **Aliasing:** Steile Kurven und Verzerrung bekommen Oversampling.

**Instrumenttypen sind Presets.** Ein Typ ist nur eine Slot-Belegung. Ein Kick besteht zum Beispiel aus einem Gauß-Slot als Pitch, einem Exponential-Slot als Amp und einem Sinus-Osc mit Shaper.

## Formelsprache

Die Formelsprache ist eine kleine, eigene Ausdruckssprache mit garantiert begrenztem Rechenaufwand pro Sample. Sie ist der Kern des Plugins und braucht vor dem ersten Code eine schriftliche Spezifikation als Ergebnis von Phase 0.

- **Keine Schleifen, keine Rekursion, keine freien Funktionsdefinitionen:** Ein Ausdruck besteht aus Zahlen, Eingaben, Operatoren und einer festen Liste eingebauter Funktionen. Dadurch ist der Aufwand pro Sample vorab berechenbar, und weder Nutzer noch MCP-Client können den Audio-Thread ausbremsen.
- **Grenzen:** Der Prüfer erzwingt eine maximale Größe des Syntaxbaums und eine maximale Verschachtelungstiefe pro Slot.
- **Funktionsbibliothek:** Mathematik (sin, cos, tanh, exp, pow, mod, min, max, clamp, arcsin und weitere), Hilfsfunktionen (smoothstep, Rampen, Rechteck, Sägezahn) und die Bausteine.
- **Zustand:** Reine Funktionen von `t` sind einfach. Alles mit Gedächtnis (Integral wie `∫ s1 dt`, Verzögerung, Filter) ist ein eingebauter Operator mit eigenem Zustand pro Stimme. Nutzer definieren keinen eigenen Zustand, ob ein Baustein Zustand hat, liest der Prüfer aus seiner Formel (entschieden 23.12.2026, statt einer Angabe von Hand).
- **Einheiten:** Jeder Ausdruck liefert eine Zahl. Die Spezifikation legt fest, welche Einheit (Hz, Halbtöne, Sekunden, Beats) jede Rolle erwartet, denn Pitch, Filter und Gate lesen die Zahl unterschiedlich.
- **Raten an den Kanten:** Wechselt ein Signal von Control-Rate zu Audio-Rate, etwa eine Pitch-Kurve in den Oszillator, wird es interpoliert. Die Regeln stehen in der Spezifikation, sonst entstehen hörbare Stufen.
- **Versionierung:** Die Sprache bekommt eine Versionsnummer, die im Patch steht. Spätere Änderungen bringen eine Migration für alte Patches mit.
- **Determinismus:** Gleiche Eingaben liefern auf jeder Plattform dasselbe Ergebnis (siehe Qualität, Sicherheit, Performance).

## Threading, Zustand und Speicherung

Alle Änderungen am Patch laufen auf dem Message-Thread durch die Befehlsschicht, und der Audio-Thread liest nur unveränderliche Schnappschüsse.

| Thread | Aufgabe | Regel |
| --- | --- | --- |
| Audio | Stimmen rechnen, Parameter lesen | Keine Locks, keine Speicherzuweisung, nur Schnappschüsse |
| Message (UI) | Befehle ausführen, Patch ändern, Compiler starten | Einziger Schreiber auf den Patch |
| MCP | Anfragen annehmen | Reicht Befehle an den Message-Thread weiter und wartet mit Zeitlimit auf das Ergebnis |
| Hintergrund | Würfel-Rendern, Analyse, Dateien laden | Arbeitet auf Kopien und meldet Ergebnisse als Befehl |

- **Schnappschüsse:** Der Compiler baut ein fertiges, unveränderliches Programm, das atomar in den Audio-Thread wechselt. Das alte Programm wird außerhalb des Audio-Threads entsorgt.
- **Wechsel unter Last:** Läuft eine Stimme, wird zwischen altem und neuem Programm einige Millisekunden übergeblendet, oder die Änderung greift erst bei der nächsten Note. Ein harter Wechsel erzeugt einen Klick.
- **Undo und Redo:** Die Befehlsschicht speichert jeden Befehl mit seinem Gegenbefehl. Die Verlaufstiefe ist pro Plugin-Instanz begrenzt.
- **DAW-Zustand:** Der Patch wird mit Format-Version gespeichert (Graph, Parameterzuordnung, Sprachversion). Jede neue Version bringt eine Migration und einen Test mit alten Dateien.
- **Mehrere Instanzen:** Jede Instanz hat einen eigenen Patch. Gemeinsam sind nur die Bibliothek (Bausteine, Themes, Presets), der MCP-Server und die Instanzliste.

## Skalen-Quantisierer

Der Quantisierer rastet Tonhöhen aus Formeln auf erlaubte Töne ein, damit mathematische Melodien immer in der Tonart bleiben. Tonart und Skala gelten global, die Stärke der Einrastung stellt jeder Slot selbst ein.

- **Tonart und Skala:** Grundton plus Skala wie Moll, Phrygisch oder Harmonisch Moll. Das Plugin liest sie nicht aus der DAW, du stellst sie im Plugin ein.
- **Zwei Eingangsarten:** Ein *Stufen-Index* (0, 1, 2 …, etwa beim Arpeggio) wählt direkt den n-ten Skalenton. Eine *kontinuierliche Tonhöhe* (etwa Sirene oder Chirp) wird auf den nächsten Skalenton gezogen.
- **Stärke 0 bis 100 %:** Bei 100 % rastet die Kurve hart ein (Arp-Treppe), bei 0 % bleibt sie frei und gleitet. Dazwischen entstehen gestufte Gleitkurven.
- **Glide-Zeit:** Weiche Übergänge zwischen den Stufen.
- **Kick auf Grundton:** Der Endton der Pitch-Kurve eines Kicks rastet auf den Grundton der Tonart ein, sodass Kick und Bass automatisch zusammenpassen.

**Später, aber vorgesehen:** Der Akkord-Modus lässt die Formel nur aus den Tönen gehaltener MIDI-Noten wählen. Alternative Stimmungen (Just Intonation, Vierteltöne) sind ein möglicher Ausbau. Die Architektur hält beides offen, weil der Quantisierer seine Zieltöne aus einer austauschbaren Tonliste bezieht.

## Verkettung und Patch-Graph

Slots dürfen die Ausgänge anderer Slots als Eingang nutzen, und diese Verkettung ersetzt die Patch-Kabel eines klassischen Synths. Intern ist jeder Patch ein Graph aus Knoten und Verbindungen, den die Oberfläche zunächst einfach und später als Kabel-Canvas zeigt.

| Operation | Wirkung | Musikalisch |
| --- | --- | --- |
| a + b | Addieren | Layern, zum Beispiel Herzschlag plus Bass-Oszillator |
| a × b | Multiplizieren | Ringmodulation oder rhythmisches Ausschneiden |
| f(g) | Einsetzen | Verzerrung (tanh), FM-artige Klänge, Phasenmodulation |

Der Final Boss aus der Vorlage passt in drei Slots: Slot 1 ist der Herzschlag, Slot 2 der verzerrte Oszillator, Slot 3 ist `s1 + s2`.

**Regeln**

- **Nur vorwärts:** Slot n darf nur Slots mit kleinerer Nummer nutzen. Das ist stabil und schnell und verhindert Endlosschleifen.
- **Feedback später:** Rückkopplung mit einem Sample Verzögerung erzeugt chaotische, lebendige Klänge, braucht aber Sicherungen gegen Instabilität. Die Datenstruktur erlaubt Zyklen schon jetzt, nur die Prüfung verbietet sie in Version 1.
- **Pegel:** Jeder Slot hat einen Gain-Regler, am Ende sitzt ein weicher Limiter (an, von Dir abschaltbar).
- **Reihenfolge der Berechnung:** Die Engine sortiert den Graphen einmal beim Patch-Wechsel und rechnet dann stur in dieser Reihenfolge.

## Morph-Baustein und XY-Pad

Morphing ist ein eigener Knoten im Patch, der beliebige Slots stufenlos überblendet. Seine Steuerung per Macro oder Formel ist von Anfang an dabei, ebenso das XY-Pad mit vier Zielen.

**Drei Verfahren, die der Morph-Baustein kombiniert**

1. **Ausgangs-Crossfade:** Beide Eingänge rechnen, das Ergebnis wird überblendet. Das funktioniert zwischen völlig verschiedenen Formeln (Herzschlag zu Sirene) und kostet doppelte Rechenzeit, solange der Regler nicht an einem Ende steht. Dort rechnet die Engine nur einen Eingang.
2. **Parameter-Morph:** Bei gleichem Bausteintyp werden nur die Einstellungen weich verschoben, zum Beispiel ein breiter, weicher Herzschlag zu einem schmalen, harten. Das klingt am glattesten und kostet keine zusätzliche Rechenzeit.
3. **Warp (Zusatz):** Zeitachse oder Kurvenform werden gestaucht, gedehnt oder verzerrt. **Später** *(Maxx, 24.12.2026: Die beiden anderen Verfahren reichen zum Start, Warp ist nicht gebaut)*.

**Steuerung**

- **Macro oder Formel:** Der Morph-Regler ist ein automatisierbares Macro. Er kann auch von einer Formel gesteuert werden, etwa so, dass eine Note als Herzschlag beginnt und als Sirene endet.
- **XY-Pad:** Vier Eingänge (A, B, C, D) liegen in den Ecken, die Position des Pads mischt sie bilinear. X und Y sind eigene automatisierbare Parameter.

**Technische Stolpersteine**

- **Auslöschung:** Zwei gleichzeitig laufende Oszillatoren können sich bei der Überblendung gegenseitig schwächen. Wir nutzen einen Equal-Power-Crossfade und gleichen die Phase ab.
- **Knackser:** Alle Morph-Regler werden intern geglättet.

## Automatisierung und Parameter-Pool

Alle Parameter sind von Anfang an in der DAW automatisierbar. DAWs wollen die Parameterliste eines Plugins vorab kennen. Deshalb gibt es einen festen Pool aus 64 generischen Reglern (`k1` bis `k64`), den Formeln, Bausteine, Vorlagen und der Würfel nutzen.

- **Belegung** (geändert, Entscheidung Maxx, 24.12.2026): Regler kommen aus `k1` bis `k64` in der Formel, aus Bausteinen, aus Vorlagen und aus dem Würfel. Eine getippte Zahl wird **nicht** von selbst zum Regler. Grund: Eine Formel mit zehn Zahlen hätte auf einen Schlag zehn namenlose Regler. Das Rechtsklick-Menü „Zahl zum Regler machen“ gibt es (Regeln: SPEC-formelsprache 1.0, „Konstanten und Regler“). Ein Name wie „Breite“ oder „Drive“ und die Zuordnung stehen im Preset.
- **Macros:** 8 Macro-Regler (`m1` bis `m8`), die jede Formel und jeder Regler als Quelle nutzen kann.
- **XY-Pad:** X und Y sind eigene automatisierbare Parameter.
- **Feste Parameter:** Gain pro Slot, Quantisierungsstärke pro Slot, Morph-Positionen, Tonart und Skala.
- **Offen:** Reicht ein Pool von 64? Das messen wir an echten Patches. Die Größe ist eine Konstante und lässt sich anheben, solange alte Projekte ihre Zuordnung behalten.

**Stabile Zuordnung** (für Zahlen, die an einem Regler hängen): Die Zuordnung von Konstante zu Pool-Regler hängt an einer festen Kennung der Konstante im Patch und nicht an ihrer Position im Text. Ändert sich die Formel, behalten unveränderte Konstanten ihren Regler und damit ihre Automation. Verschwindet dabei ein Regler, meldet das Plugin es in dem Moment, in dem es passiert, nicht vorher *(Maxx, 24.12.2026: so ist es gebaut, und Rückgängig holt den Regler zurück)*.

**Host-Verhalten:** DAWs lesen Parameternamen unterschiedlich oft, und manche zeigen eine Umbenennung zur Laufzeit erst nach dem Neuladen oder gar nicht. Das testen wir in Phase 0 in Ableton Live und am Ende der Phase zusätzlich in Logic Pro. **Ergebnis Live (19.12.2026):** Umbenennen zur Laufzeit klappt, die Automation überlebt Umbenennen und Neuladen. Als Rückfallebene zeigt die Plugin-Oberfläche die Namen, und die DAW kennt nur `k1` bis `k64`.

## Oberfläche: Patch-Canvas, Formeleditor, HiDPI

Die Oberfläche erscheint in zwei Stufen: zuerst eine schlichte Slot-Ansicht, danach ein Drag-and-Drop-Patch-Canvas, das die Hauptattraktion des Plugins werden soll. Es ist der größte Einzelposten im Projekt. Entwürfe der drei Looks stehen im [Design-Canvas “Look-Vorschläge”](https://claude.ai/artifact/Adc9TtqBXLEcZewNmSArtf).

**Patch-Canvas**

- Knoten (Slots, Morph, Macro, Output) werden aus einer Bibliothek auf die Fläche gezogen und per Drag-and-Drop mit Kabeln verbunden.
- **Typprüfung:** Beim Ziehen leuchten nur passende Ports auf, falsche Verbindungen sind unmöglich.
- **Lebende Kabel:** Kabel sind nach Signaltyp eingefärbt (Audio, Tonhöhe, Steuerung) und zeigen das Signal live.
- Ein Knoten, der auf ein Kabel gezogen wird, schaltet sich dazwischen.
- Zoom, Pan, Auto-Layout (Knopf „Anordnen“, seit 25.12.2026; SPEC-oberflaeche Abschnitt 6), Undo und Redo, Rechtsklick-Menü und eine Mini-Kurve in jedem Knoten.

**Formeleditor**

- Doppelklick auf einen Knoten öffnet Text mit Syntaxfarben und Fehleranzeige direkt in der Zeile.
- **Vervollständigung** (entschieden 20.12.2026, Phase 2): Nach zwei Buchstaben erscheint eine Liste der passenden Funktionen, Eingänge, Regler und Konstanten, gefiltert nach der Rolle des Slots (im Note-Index also ohne `freq` und `s1`–`s8`), jeweils mit dem Einzeiler aus der Referenz. Tab oder Enter übernimmt und setzt bei Funktionen die Klammern. Grund: Die Formeleingabe per Text bleibt auf Dauer, und ohne Hilfe müsste man 58 Funktionen auswendig kennen; auf der deutschen Tastatur spart jede nicht getippte Klammer und jedes `^` Mühe.
- **Hinweis zu den Argumenten** (entschieden 20.12.2026, Phase 2): In einer offenen Klammer steht die Signatur, etwa `clamp(x, lo, hi)`, das fällige Argument hervorgehoben.
- **Hilfe beim Überfahren:** Ein Funktionsname zeigt seinen Einzeiler, Cmd-Klick öffnet die Hilfeseite. Alles stammt aus derselben Quelle wie Referenz und Tooltips (`core/reference/functions.json`).
- Die Kurve wird live gezeichnet, ihre Griffe lassen sich mit der Maus ziehen. Sie bewegen die Regler, die die Formel liest, nicht die Zahlen im Text.
- Zahlen werden nicht von selbst zu Reglern (Entscheidung Maxx, 24.12.2026, siehe „Automatisierung und Parameter-Pool“). Grund: Eine Formel mit zehn Zahlen hätte auf einen Schlag zehn namenlose Regler. Das Rechtsklick-Menü „Zahl zum Regler machen“ macht es auf Wunsch für eine Zahl.

**Fenster**

- HiDPI und frei skalierbar mit Zoomfunktion.
- Die Anzeige liest Daten vom Audio-Thread über eine lock-free Warteschlange und zeichnet nur so oft wie nötig *(Maxx, 24.12.2026, statt fest 60 Bildern pro Sekunde: spart Rechenzeit für den Klang)*.
- Linke Spalte: Instrumenttypen und Bausteine-Bibliothek. Rechte Spalte: Formeleditor, Regler, XY-Pad. Unten: Slot-Übersicht und Macros.

**Datenstruktur:** Der Patch wird von Anfang an als Graph gespeichert. Die einfache Stufe und das Canvas zeigen dieselben Daten.

## Themes

Ein Theme ist eine Datendatei (JSON), kein Code. Drei Themes werden mitgeliefert, Neon Cyber ist das Standard-Theme, und Custom Themes entstehen zunächst als JSON-Dateien in einem Benutzerordner.

| Theme | Charakter |
| --- | --- |
| Neon Cyber (Standard) | Dunkles Blauviolett mit Cyan, Magenta und Limette, leuchtende Kabel, abgerundete Knoten |
| Industrial | Schwarz, Warngelb und Rot mit Gefahrenstreifen, gelbe Knotenköpfe, dicke Kabel |
| Oszilloskop | Phosphorgrün mit Amber auf Rasterhintergrund, dünne Linien, leuchtende Kurven |

**Aufbau**

- **Design-Token:** Jedes Aussehen besteht aus benannten Werten wie Hintergrund, Panel, Linie, Text, drei Signalfarben, Eckenradius, Linienstärke, Kabeldicke und Glow-Stärke. Die Mockups sind bereits aus je einem Satz von etwa 35 solcher Werte gebaut.
- **Stil-Schalter:** Wenige Optionen decken die Unterschiede ab, die Farben nicht erklären: Hintergrund (Punkte, Raster, leer), Knotenkopf (gefüllt, Umriss), Kabelenden (rund, eckig, Stecker), Signalpunkte (an, aus) und Dekoration (Warnstreifen).
- **Keine festen Farben im Code:** Jede Komponente liest ihre Werte nur aus dem aktuellen Theme. Ein zentraler Theme-Manager meldet einen Wechsel, und alles zeichnet sich neu.
- **Umschalten:** Dropdown in der Kopfzeile, optional mit Live-Vorschau. Die Wahl gilt global für das Plugin und nicht pro Preset.
- **Schriften:** Die Schriften werden im Plugin gebündelt. Alle fünf aus den Mockups (Space Grotesk, JetBrains Mono, Barlow Condensed, IBM Plex Mono, Share Tech Mono) stehen meines Wissens unter der freien OFL-Lizenz, was vor dem Release geprüft und mit Lizenztext beigelegt wird. Custom Themes dürfen nur gebündelte Schriften nutzen.
- **Glow:** Leuchteffekte kosten Grafikleistung, besonders bei HiDPI. Sie werden vorab zwischengespeichert, und das Theme hat einen Glow-Regler samt Aus-Schalter.

**Custom Themes:** In Version 1 liest das Plugin JSON-Dateien aus einem Benutzerordner und übernimmt Änderungen sofort. Ein eingebauter Editor mit Farbwählern und Reglern sowie Import und Export sind mögliche spätere Ausbaustufen.

## Science-Pack und Bausteine-Format

Bausteine sind Dateien aus Formeltext und Metadaten und stehen nicht fest im Code. Dadurch wächst das Science-Pack ohne neue Plugin-Version, und später können Nutzer eigene Bausteine in einen Ordner legen.

**Jeder Baustein enthält:** einen Namen, die passenden Rollen, Regler mit musikalischen Namen statt Formelbuchstaben und einen Ein-Satz-Tooltip, zum Beispiel “Kleinere Blase, höherer Ton”. Der Tooltip erklärt die Mathematik, ohne sie vorauszusetzen.

| Kategorie | Bausteine | Nützlich für |
| --- | --- | --- |
| Aus der Vorlage | Herzschlag, Wassertropfen, Sirene, Arpeggio, Achterbahn, Klavier, Distortion, 1/x-Sinus, Gravitationswelle, Final Boss | Kicks, Plucks, Risers, Arps, Bass |
| Chaos | Lorenz, logistische Abbildung | Lebendige Modulation, Hi-Hats, Glitch, Noise-Texturen |
| Physik | Doppler, Feder-Masse, Pendel, Planetenbahnen | Vorbeifahrt-Effekte, federnde Kicks und Plucks, zyklische Modulation |
| Zahlenfolgen | Fibonacci, Primzahlen, Collatz | Melodien und Rhythmen nach Gesetz statt Raster |
| Rhythmus-Mathe | Euklidische Rhythmen, Goldener Schnitt, Polyrhythmen | Gate und Patterns |
| Fraktale und Reihen | Weierstraß-Funktion, additive Reihen (Sägezahn und Rechteck aus Sinus-Summen) | Raue Texturen, Obertonaufbau |

Das Dateiformat ist festgelegt *(Maxx, 24.12.2026: erledigt)*: `SPEC-bausteine-v0.1.md` und `SPEC-patchformat-v1.0.md`.

## Würfel-Funktion

Der Würfel erzeugt neue Sounds nach Regeln und bleibt damit musikalisch. Er ist klassischer Zufall mit Regeln, kein KI-Code. Alle Würfe laufen über dieselbe Patch-Befehlsschicht wie Oberfläche und MCP-Server, daher gelten Prüfung, Undo und Redo auch für sie.

- **Mutieren:** Verändert eine vorhandene Formel leicht (Konstanten, Bausteine tauschen). Ein Stärke-Regler steuert, wie weit. *(Stand 23.12.2026, Maxx, W8: „Konstanten“ heißt nur Zahlen, die an einem Regler hängen.)*
- **Neu würfeln:** Baut aus Bausteinen eine neue Formel, passend zum Instrumenttyp. Ein Kick-Wurf bekommt immer Pitch-Drop und Ausklang, ein Bass-Wurf bleibt im Tieftonbereich. Auch hier gibt es einen Stärke-Regler. *(Stand 23.12.2026, Maxx, W7: Würfel-Version 1 nutzt reine Formeln, Bausteine kommen mit Version 2.)*
- **Sperren:** Einzelne Slots oder Regler bleiben beim Würfeln unangetastet.
- **Seed:** Jeder Wurf hat eine Nummer, mit der er sich exakt wiederfinden und teilen lässt. *(Stand 23.12.2026: Die Nummer allein genügt nur bei „Neu würfeln“ ohne Sperren, sonst gibt man die Patch-Datei weiter, `SPEC-wuerfel-v0.1.md`, 2.3.)*
- **Sicherheitsnetz:** Ein Wurf, der still, zu laut oder nur Rauschen ist, wird automatisch verworfen und neu gewürfelt. Dafür rendert die Engine den Wurf kurz im Hintergrund und misst Pegel und Spektrum.
- **Verlauf:** Zurück und Vor wechseln durch die Würfe, ein Herz merkt gute Treffer. 

**Stand der Typen** *(Maxx, 24.12.2026)*: Stab und FX sind nach Gehör abgenommen, Melody entfällt (die Würfe haben nicht überzeugt), Arp wird überarbeitet (klang nicht nach Arp, Töne unmusikalisch). *(25.12.2026: Der neue Arp ist nach Gehör abgenommen.)*

## MCP-Server

Die gesamte KI-Anbindung läuft über einen MCP-Server im Plugin, der nach der MCP-Spezifikation (Revision 2026-07-28) arbeitet. Im Synth selbst gibt es keinen KI-Code, keinen API-Key und keine Netzwerkanfragen nach außen. Ein externer KI-Client wie Claude bedient den Synth mit dem eigenen Konto des Nutzers.

**Was das für den Entwurf bedeutet.** Diese Revision ist zustandslos: Alle Informationen für eine Anfrage stecken in der Anfrage selbst. Daraus folgt:

- **Instanzen per Kennung:** Es gibt keine Sitzung, die sich den Synth merkt. Jedes Werkzeug bekommt die Kennung der Plugin-Instanz mit, und ein Werkzeug listet die Instanzen auf, zum Beispiel “Sine Qua Non – Spur Kick”.
- **Revisionsnummer pro Patch:** Änderungswerkzeuge nennen die Revision, auf der sie aufbauen. Hat der Nutzer inzwischen selbst etwas geändert, meldet das Plugin den Konflikt, statt zu überschreiben.
- **Kein Push:** Der Server meldet dem Client nichts von sich aus. Die KI fragt, was sich seit Revision n geändert hat.

**Werkzeuge (Auswahl):** Patch lesen und setzen, Slot-Formel und Rolle ändern, Knoten verbinden, Regler setzen, Bausteine-Bibliothek abfragen, würfeln, Preset laden und speichern sowie die Messwert-Analyse (Helligkeit, Attack, Pegel) als spätere Ausbaustufe, die “Hörschleife”. *(Stand 23.12.2026, Maxx: Die vorhandenen Messwerte und auf Wunsch der Ton kommen in Version 1; „Preset speichern“ legt nur neue Presets an; Einzelheiten in `SPEC-mcp-v0.1.md`, O13 bis O15.)*

**Sicherheit**

- Standardmäßig aus, nur auf Wunsch aktiv (Schalter in den Einstellungen mit Adresse und Zugangs-Token).
- Nur lokal erreichbar, mit Token geschützt.
- Alle Änderungen laufen durch denselben Prüfer wie eigene Formeln, einschließlich Pegel- und NaN-Schutz.
- Optionaler Bestätigungsmodus, in dem Änderungen erst nach Freigabe wirken. *(Stand 23.12.2026, Maxx: Standard an, abschaltbar nur im Plugin, `SPEC-mcp-v0.1.md`, O18.)*
- Befehle landen in einer Warteschlange und erreichen den Audio-Thread nie direkt.

**Ergänzungen aus dem technischen Review**

- **Schutz vor Browser-Zugriff:** Der Server lauscht nur auf der lokalen Schleife (127.0.0.1) und prüft die Header `Origin` und `Host`. So kann eine Webseite im Browser ihn nicht per DNS-Rebinding ansprechen. Das Token ersetzt diese Prüfung nicht.
- **Ein Server pro DAW-Prozess:** Er hält die Instanzliste, vermeidet Port-Konflikte bei vielen Spuren und läuft, solange mindestens eine Instanz lebt. Instanzen melden sich an und ab.
- **Message-Thread:** Anfragen gehen an den Message-Thread (siehe Threading). Ist er blockiert, etwa durch einen modalen Dialog, antwortet der Server mit einem klaren Fehler, statt zu hängen.
- **Begrenzungen:** Maximale Anfragegröße, Rate-Limit und die Formel-Grenzen des Prüfers gelten auch für MCP.
- **Host-Einschränkungen:** Manche DAWs oder Betriebssysteme schränken lauschende Sockets in Plugins ein (Firewall-Hinweis, Sandbox). Das testen wir in Phase 0 auf macOS und Windows. **Ergebnis Live auf dem M3 Pro (19.12.2026):** Der Server auf 127.0.0.1 (Ports ab 47800) antwortet, es erscheint kein Firewall-Dialog, zwei Instanzen bleiben getrennt, und der Port ist nach Löschen der Instanz und nach Beenden von Live frei. Beim Plugin-Scan wird kein Port geöffnet. Logic bestanden (Test 19.12.2026), Windows zurückgestellt, Entscheidung 19.12.2026: Fokus auf Apple Silicon.

**Offen für die Umsetzung:** Ob eine fertige C++-Bibliothek für MCP existiert, ist ungeklärt. Falls nicht, bauen wir die kleine HTTP-Schicht auf JSON-RPC selbst. Nicht jeder Client verbindet sich direkt mit einem lokalen Server, manche brauchen eine kleine Brücke. Beides prüfen wir zu Beginn gegen den dann aktuellen Stand. *(Stand 23.12.2026, Maxx, O20 und O4: eigene HTTP-Schicht; keine eigene Brücke.)*

## Qualität, Sicherheit, Performance

Das Plugin muss in jeder DAW stabil laufen, auch bei kaputten Formeln, extremen Reglerwerten und eingehenden MCP-Befehlen. Diese Regeln gelten für alle Teile des Projekts.

- **Audio-Thread:** Keine Speicherzuweisung, keine Locks, keine Dateizugriffe, keine Netzwerkaufrufe. Änderungen wechseln als fertig gebautes Objekt per atomarem Austausch hinein.
- **Ausgang:** NaN, Unendlich und Division durch null werden abgefangen, ein DC-Filter und ein weicher Limiter schützen die Lautsprecher. Der Limiter ist an, Du kannst ihn ausschalten, eine KI nicht (Maxx, 24.12.2026).
- **Aliasing:** Oversampling bei steilen Kurven und Verzerrung, mit **einer** Qualitätsstufe *(Maxx, 24.12.2026: Im Blindvergleich gab es keine verlässliche Vorliebe für die genauere Version)*.
- **CPU:** Control-Rate für langsame Rollen, vektorisierte Auswertung, Morph rechnet nur dann zwei Eingänge, wenn er nicht am Anschlag steht. Die Anzeige der CPU-Last steht in der Statuszeile (Maxx, 25.12.2026: für die Beta vorgezogen; vorher „später“).
- **Tests:** Automatische Tests für den Formel-Parser, den Prüfer und die Patch-Befehle, Klangtests mit Messwerten (kein Rauschen, kein Clipping) und Lasttests mit vielen Stimmen.
- **Plugin-Validierung:** Prüfung mit dem VST3-Validator und mindestens Ableton Live als Test-Host, bevor ein Release erscheint.
- **Zustand speichern:** Patches und Parameterzuordnung werden versioniert gespeichert, damit ältere Projekte nach Updates weiter laden.

**Ergänzungen aus dem technischen Review**

- **Determinismus:** Chaos-Bausteine wie Lorenz und Seeds des Würfels müssen auf Mac und Windows dieselben Werte liefern, auch beim Offline-Bounce. Dazu gehören ein eigener Zufallsgenerator (die Verteilungen der Standardbibliothek sind implementierungsabhängig), Zustand und Phase in doppelter Genauigkeit und keine aggressiven Fast-Math-Optimierungen im Audiopfad. Test: Echtzeit- und Offline-Render müssen übereinstimmen.
- **Denormale Zahlen:** Schutz in allen Filter- und Rückkopplungszuständen.
- **Host-Verhalten:** Variable Blockgrößen, Samplerate-Wechsel, Tempoänderungen, Sprünge der Transportposition und Loop-Wechsel. `beat` folgt dem Host, Zustandsoperatoren setzen sich definiert zurück.
- **Stimmenverwaltung:** Limit, Abwürgen alter Stimmen, Legato und Pitch-Bend sind festgelegt (siehe Engine und Rollen-Slots, Stimmen), MPE später.
- **Rechenbudget:** In Phase 0 legen wir fest, wie viele Stimmen bei welcher CPU-Last laufen müssen, und messen den Interpreter daran. Oversampling richtet sich pro Slot nach seiner Rolle (siehe Abschnitt Klang und Signalverarbeitung), ein Sinus bleibt ohne.
- **Fuzzing:** Parser und Prüfer werden mit zufälligen und kaputten Eingaben geprüft, denn der MCP-Server macht sie zur Angriffsfläche.
- **Echtzeit-Prüfung in der CI:** Werkzeuge, die Speicherzuweisungen und Locks im Audio-Thread melden (zum Beispiel der RealtimeSanitizer, wo verfügbar), plus pluginval und der VST3-Validator.
- **Render-Probe der Oberfläche:** HiDPI mit Glow bei 60 Bildern pro Sekunde wird früh auf dem M3 Pro und dem Windows-Notebook gemessen, bevor das Canvas gebaut wird. **Ergebnis auf dem M3 Pro (19.12.2026, zwei Läufe mit gleichem Ergebnis):** Der CoreGraphics-Zeichner (in JUCE 9.0.7 der Standardweg auf dem Mac) hält 60 Bilder pro Sekunde bei 100, 150 und 200 Prozent Skalierung und Fenstergrößen von 960×600 und 1440×900, ohne ausgelassenes Bild und mit etwa 3 ms pro Bild. OpenGL hält ebenfalls 60, braucht aber mehr Prozessor. JUCEs Software-Zeichner schafft bei 1440×900 nur etwa 58 Bilder (150 Prozent) und etwa 43 Bilder (200 Prozent). Das zählt für das günstige Windows-Notebook, dessen Messung zurückgestellt, Entscheidung 19.12.2026: Fokus auf Apple Silicon. JUCE 9.0.7 hat keinen eigenen Metal-Zeichner.

## Produzenten-Review: Was im Alltag zählt

Dieser Abschnitt prüft den Plan aus Sicht eines Produzenten, der damit täglich Tracks baut. Die Leitfrage lautet: Ist der Synth nach einer Minute benutzbar, und klingt er so, dass man ihn behalten will? Dabei sind Lücken aufgefallen. Die Punkte sind nach Version 1 und später getrennt, damit der Umfang nicht wächst.

**Muss in Version 1**

- **Sofort Ton:** Beim Laden gibt es ein Init-Preset, das auf Tastendruck klingt. In der ersten Minute muss man laden, eine Taste drücken, ein Preset wählen und Regler drehen können, ohne etwas zu lesen.
- **Echter Filter:** Tiefpass, Hochpass und Bandpass mit Cutoff und Resonanz (12 und 24 dB). Er bleibt bei schneller Modulation stabil, ohne Knacksen und ohne Aufschaukeln. Die Filter-Formel steuert die Cutoff-Frequenz. Ein Macro kann die Resonanz steuern (Maxx, 24.12.2026; gebaut).
- **Rauschquelle:** `noise()` mit weißem und rosa Rauschen, für Hi-Hats, Snares, Risers und Kick-Klick. Der Startwert pro Stimme ist festgelegt, damit Rauschen reproduzierbar bleibt.
- **Unison, Verstimmung und Stereobreite:** Mehrere Stimmen pro Note mit Detune und Spread, für Supersaw, Reese-Bass und Pads. Tiefe Anteile bleiben in der Mitte, damit Bass-Presets mono-kompatibel sind.
- **Mono, Legato und Glide:** 808-Slides und Bass-Linien brauchen einen monophonen Modus mit Portamento.
- **Phase pro Note:** Ein Kick muss bei jedem Treffer gleich beginnen, sonst schwankt die Wucht. Statt „Phase zurücksetzen“ je Slot gibt es je Patch den Schalter „Beginn der Schwingung: gleich / wechselnd“, standardmäßig gleich *(Maxx, 24.12.2026, nach Gehör: Bei Bass, Fläche und breiten Leads klang „wechselnd“ besser)*. Bestehende Klänge ändern sich nicht. Wechselnd kommt aus dem festen Zufallsgenerator und der Position im Song.
- **Spielhilfen:** `vel`, Modulationsrad und Pitch-Bend (Bereich einstellbar) sind Formel-Eingaben, damit sich der Synth spielen lässt. Aftertouch kommt nach der Beta. Das Sustain-Pedal hält Töne, ist aber kein Formel-Eingang (Maxx, 24.12.2026: für Klänge nicht nötig).
- **Tempo-Bezug:** `beat` treibt Pump-Effekte (Sidechain-Gefühl) und Gate-Muster. Sie bleiben zum Transport synchron, auch nach Loop-Sprüngen. Live meldet Taktart (3/4, 7/8, 6/8, Wechsel), Tempo-Wechsel, Sprung und Loop zuverlässig (Test 19.12.2026), bei stehendem Transport klingen Noten, und Tempo und Taktart sind vorhanden. Logic meldet die Taktart ebenfalls (Test 19.12.2026).
- **Gleicher Pegel:** Alle Presets werden auf einen gemeinsamen Pegel normalisiert (−18 LUFS, ein Lautheitsmaß, das dem Ohr folgt; entschieden in Phase 1), sonst ist jedes Preset anders laut. Dazu kommt ein Master-Regler.
- **Preset-Verwaltung:** Kategorien nach Instrumenttyp, Tags, Suche, Favoriten, Vor und Zurück, A/B-Vergleich, Initialisieren, Speichern unter. Der Preset-Name erscheint in der DAW.
- **Latenz:** Das Plugin meldet jede Latenz korrekt an die DAW. Die Latenz ist fest 0 (Oversampling mit minimaler Phase). Ein eigener Modus ohne Latenz entfällt mit den Qualitätsstufen (Maxx, 24.12.2026).
- **Bedienung in der DAW:** Ableton zeigt im „Konfigurieren“-Modus und Logic in der Parameterliste die ersten Parameter. Deshalb stehen die 8 Macros und die wichtigsten Regler ganz oben in der Liste. Beim Tippen im Formeleditor dürfen keine Host-Tastenkürzel ausgelöst werden (die Leertaste startet sonst die Wiedergabe). Das testen wir in Live, am Ende der Phase auch in Logic. **Ergebnis Live (19.12.2026):** Live zeigt die 79 Parameter nicht von selbst. Jeder erscheint erst, wenn man ihn im Plugin-Fenster bewegt, während „Konfigurieren“ an ist. Reihenfolge und Namen stimmen. Deshalb müssen Macros, XY-Pad und die wichtigsten festen Regler in der eigenen Oberfläche bedienbar sein, und die Anleitung erklärt „Konfigurieren“.
- **Fehlertoleranz:** Ein Tippfehler in der Formel lässt den letzten funktionierenden Klang weiterlaufen und zeigt am Slot eine klare Meldung.

**Später**

- Audio-Export per Drag-and-Drop als WAV.
- Audio-Eingang für echten Sidechain aus der DAW.
- Mehrere Ausgänge (zum Beispiel Kick und Bass getrennt).
- MPE.
- Fremde VST3-Plugins in der Standalone-App laden (eigener Host für Fremd-Plugins): nicht geplant.

**Klang und Presets**

- **Presets entscheiden:** Eine erste Version mit wenigen oder schwachen Presets wirkt leer, egal wie gut die Engine ist. Empfehlung: 100 Presets zum Start mit Schwerpunkt EDM, von dir abgenommen, jedes mit Tooltips. Dazu ein Demo-Track und kurze Videos.
- **Klangvergleich:** Kicks, Bass und Leads werden in der Content-Phase im A/B-Test gegen Referenz-Synths gehört (zum Beispiel Serum, Vital, Sylenth1). Was nicht mithalten kann, kommt nicht in die Bank.
- **Eigener Reiz:** Die Mathematik ist das Besondere. Preset-Namen und Tooltips dürfen das zeigen, aber der Klang muss zuerst überzeugen.

**Rechenbudget auf echten Rechnern.** Die Messung in Phase 0 gilt auf dem M3 Pro und, sobald Windows wieder dran ist (Entscheidung 19.12.2026: Fokus auf Apple Silicon), auch auf dem günstigen Windows-Notebook, jeweils bei kleinen Puffern (zum Beispiel 128 Samples) und mit Unison. Der Zielwert kommt aus den Messungen. Auf dem Notebook kommt es auch auf den Audiotreiber an, weil schlechte Treiber Aussetzer verursachen, die nicht am Plugin liegen. Dazu nutzen wir dort ein ASIO-fähiges Interface oder einen passenden Treiber.

## Effekte und Standalone-App

Dieser Abschnitt hält zwei Entscheidungen fest: Sine Qua Non läuft zusätzlich als eigene App ohne DAW, und der Synth bekommt wenige eigene Effekte. Beides gehört zusammen, denn ohne DAW fehlen sonst Hall und Delay.

**Standalone-App**

- **Umfang:** Eine eigene App nur für Sine Qua Non, ohne Fremd-Plugins zu laden. JUCE liefert dazu ein fertiges Gerüst. Sie erscheint für Mac (nur Apple Silicon) und Windows, Linux wird mitgebaut und nicht getestet. Sie kommt aus demselben Code und demselben Installer wie das Plugin.
- **Audio und MIDI:** Auswahl von Treiber, Ausgang, Samplerate und Puffergröße sowie des MIDI-Eingangs. Die Wahl wird gespeichert. Ein Gerätewechsel während des Betriebs (Kopfhörer abziehen) stürzt nicht ab.
- **Spielen ohne Keyboard:** Bildschirm-Klaviatur, und die Computertastatur lässt sich als Klaviatur nutzen.
- **Eigenes Tempo:** Ohne DAW gibt es keinen Transport. Die App hat deshalb ein eigenes Tempo mit Start und Stopp und Tap-Tempo, damit `beat`, Pump-Effekte und Delay-Synchronisation funktionieren.
- **MIDI-Learn:** Ohne DAW-Automation steuert man Macros und Regler mit einem MIDI-Controller. Ein Regler wird angeklickt, am Controller bewegt, und die Zuordnung ist gespeichert. Das hilft auch im Plugin und ist deshalb Teil von Version 1.
- **Aufnahme:** Die App nimmt das Spiel als WAV (24 Bit) auf; dabei bleibt es (Maxx, 24.12.2026: 24 Bit reicht). Das ersetzt den Audio-Export per Drag-and-Drop vorerst.
- **Mac-Besonderheit:** Die App hat keinen Audio-Eingang und fragt deshalb nicht nach dem Mikrofon.
- **MCP-Server:** Derselbe Server wie im Plugin. Die App ist ein eigener Prozess mit einer Instanz.
- **Entwicklungswerkzeug:** Das Standalone-Ziel bauen wir schon in Phase 0. So lassen sich Prototyp und Messungen ohne DAW prüfen, was den Alltag der Entwicklung deutlich beschleunigt.

**Eigene Effekte**

- **Umfang Version 1:** Delay (tempo-synchron, Ping-Pong möglich), Hall und Chorus. Weitere Effekte wie EQ oder Kompressor sind später möglich. Der Limiter am Ende der Kette bleibt.
- **Reihenfolge:** Feste Kette nach der Stimmen-Mischung: Chorus, Delay, Hall, Limiter. Jeder Effekt hat Dry/Wet und einen Ein/Aus-Schalter, der im Aus-Zustand keine Rechenzeit kostet.
- **Steuerung:** Die Effekt-Parameter sind feste, benannte Regler, in der DAW automatisierbar und mit Macros und MIDI-Learn steuerbar. Sie stehen in der Parameterliste **am Ende** (Änderung 21.12.2026: die Liste ist seit Phase 1 eingefroren, „direkt hinter den Macros“ würde die Automation alter Projekte verschieben; siehe `SPEC-effekte-v1.0.md`, Abschnitt 9).
- **Ausklingen:** Hall- und Delay-Schwänze klingen nach dem Loslassen weiter und werden beim Presetwechsel nicht abgeschnitten, sondern überblendet. Das Plugin meldet der DAW die Schwanzlänge, damit ein Offline-Bounce den Hall nicht abschneidet.
- **Rechenbudget:** Effekte zählen mit, besonders der Hall. Er bekommt eine Qualitätsstufe (eine Einstellung des Halls, nicht die Klangqualität der Engine).
- **Stabilität:** Die Rückkopplung des Delays bleibt unter 100 Prozent, damit nichts aufschaukelt. Modulationen im Chorus und im Hall nutzen feste Startwerte, damit der Offline-Render reproduzierbar bleibt.
- **Zeitpunkt:** Die Effekte entstehen am Ende von Phase 2, bevor die Preset-Bank gebaut wird, damit die Presets sie nutzen können.

**Nicht Teil des Plans:** Fremde VST3-Plugins in der App laden. Das wäre ein eigener Plugin-Host mit Plugin-Suche, Absturzschutz und Speichern der Kette und würde den Umfang deutlich vergrößern.

**Tests:** Standalone auf M3 Pro und Windows-Notebook mit Gerätewechsel im Betrieb, Start ohne Audiogerät und ohne MIDI-Gerät, Samplerate-Wechsel. Bei den Effekten Messungen von Pegel, Schwanz und NaN-Freiheit sowie Vergleich von Echtzeit und Offline-Bounce.

## Klang und Signalverarbeitung: Review des Sound Engineers

Dieser Abschnitt prüft den Plan aus Sicht der Klangqualität. Bei einem Synth, dessen Klänge aus freien Formeln entstehen, ist das Hauptrisiko nicht die Rechenzeit, sondern Klangfehler: Aliasing, Knackser, Pegelsprünge und Phasenprobleme. Die folgenden Regeln gelten für die Engine und gehen den Voreinstellungen aus den anderen Abschnitten vor.

**Aliasing und Oversampling**

- **Problem:** Eine Formel wie Sägezahn oder Rechteck hat harte Sprünge, deren Obertöne über die halbe Samplerate hinausreichen und als falsche Töne zurückklappen. Bei beliebigen Formeln lässt sich das nicht gezielt glätten wie bei einem festen Oszillator. Deshalb genügt Oversampling nur für die nichtlinearen Teile der Kette nicht. Es gilt für jeden Slot, der Sprünge oder steile Kurven erzeugt.
- **Regel:** Die Engine rechnet pro Slot mit einem Oversampling-Faktor (1, 2, 4 oder 8), den die Rolle und der Prüfer vorschlagen. Ein Sinus braucht keinen, ein Shaper mit tanh oder ein Sägezahn braucht mehr.
- **Eine Qualitätsstufe:** Keine Stufen Live, Standard und Hoch und keine Option für höhere Qualität beim Bounce *(Maxx, 24.12.2026: Im Blindvergleich gab es keine verlässliche Vorliebe für die genauere Version; eine Stufe hält Abspielen und Bounce gleich)*.
- **Messung:** Aliasing wird mit einem Sinus-Sweep gemessen. Der Abstand der falschen Töne zum Nutzsignal muss größer als ein Grenzwert sein (Vorschlag: 60 dB). Der Grenzwert wird in Phase 1 mit Hörtests bestätigt.

**Phase und Tonhöhe**

- **Phase als Integral:** Die Phase einer Stimme wird in doppelter Genauigkeit aufsummiert und pro Sample umgebrochen. Nur so bleiben Kick-Sweeps, FM und Pitch-Bend sauber und driften nicht.
- **Frequenzgrenzen:** Jede Frequenz wird auf einen sinnvollen Bereich begrenzt (Vorschlag: 1 Hz bis knapp unter der halben Samplerate). Extreme Formelwerte erzeugen so kein Rauschen.
- **Stimmung:** Referenzton A4 = 440 Hz, einstellbar. Pitch-Bend und Glide rechnen in Halbtönen. Detune wird in Cent angegeben.
- **Samplerate-Unabhängigkeit:** Dieselbe Formel muss bei 44,1 und 96 kHz gleich klingen. Zeitbasierte Bausteine (Chaos wie Lorenz, Filter, Verzögerung) rechnen deshalb in Sekunden mit festem inneren Zeitschritt und nicht pro Sample. Der Test rendert dieselbe Note bei beiden Sampleraten und vergleicht die Spektren.

**Klickfreiheit**

- **Mindest-Rampen:** Jede Stimme blendet am Ende kurz aus (Vorschlag: 2 ms), und beim Abwürgen alter Stimmen (Voice Stealing) läuft eine kürzere Rampe. Ein Schalter „Hard Attack“ nimmt die Anstiegsrampe weg, was Kicks mit hartem Einsatz brauchen.
- **Notenstart im Block:** MIDI-Noten starten sample-genau innerhalb des Puffers und nicht am Blockanfang, sonst wackelt das Timing von Hi-Hats und Kicks.
- **Gleichanteil:** Verzerrer mit unsymmetrischen Kurven erzeugen Gleichanteil. Ein sehr tiefer Hochpass (etwa 5 Hz, erster Ordnung), der Sub-Kicks nicht beschneidet, sitzt auf der Summe und nicht in jeder Stimme (Maxx, 24.12.2026: so ist es gebaut). Innerhalb der Rückkopplung des Delays und des Halls sitzt ebenfalls einer.

**Filter**

- **Bauart:** Ein Zustandsvariablen-Filter in der „topology-preserving“-Form, der bei schneller Modulation von Cutoff und Resonanz stabil bleibt und kein Zipper-Rauschen erzeugt. Die Cutoff-Frequenz wird begrenzt (unter der halben Samplerate), die Resonanz hat eine Obergrenze, bei der die Selbstschwingung gewollt und kontrolliert ist.
- **Modulationsrate:** Der Filter liest seine Steuerwerte pro Sample oder geglättet, nie in harten Blöcken.

**Abtastraten der Rollen**

- **Audio-Rate** (jedes Sample) für Osc, Pitch, Amp und Shaper. Percussive Pitch- und Amp-Hüllkurven müssen schnell genug sein, sonst klingen Kicks stufig. Die Rechenzeit trägt der Interpreter, weil diese Formeln meist kurz sind.
- **Control-Rate** nur für langsame Rollen (Filter-Modulation, Note-Index, Macros) mit Glättung dazwischen. Die Control-Rate liegt in der Spezifikation fest (Vorschlag: 1 bis 2 kHz).

**Pegel und Reserve**

- **Rechnung:** Float für Signale, Double für Phase und Zustände. Summe der Stimmen, Slot-Gains und Ringmodulation können den Pegel stark verändern, daher gibt es einen Gain-Ausgleich pro Slot und pro Anzahl Unison-Stimmen (Vorschlag: durch die Wurzel der Stimmenzahl).
- **Sicherheits-Limiter:** Er fängt Unfälle ab und ist kein Lautmacher. Er arbeitet ohne Vorausschau (weicher Knick, Ceiling Vorschlag -1 dBFS), damit keine Latenz entsteht. Ein Limiter mit Vorausschau wäre eine spätere, abschaltbare Option. Er ist an; Du kannst ihn ausschalten, eine KI nicht (Maxx, 24.12.2026).
- **Pegelanzeige:** Spitzenanzeige und eine Clip-Lampe in der Oberfläche, damit man sieht, wann der Limiter eingreift.
- **Messprotokoll für die Preset-Normalisierung:** Eine feste Testnote (C3, Velocity 100, zwei Sekunden gehalten). Gemessen werden Spitzenpegel und Lautheit nach ITU-R BS.1770. Zielwert ist die Lautheit −18 LUFS (entschieden in Phase 1, bestätigt Maxx, 24.12.2026; der frühere Vorschlag „Spitze bei −6 dBFS“ gilt nicht).

**Stereo und Bass**

- **Unison:** Die Stimmen werden mit konstanter Leistung verteilt (Pan-Gesetz -3 dB). Die Startphase kommt je Stimme aus einer festen Tabelle; mit „Beginn der Schwingung: wechselnd“ (24.12.2026) zusätzlich aus dem festen Zufallsgenerator, damit Ergebnisse reproduzierbar bleiben.
- **Mono-Bass:** Unterhalb einer Trennfrequenz (Vorschlag: 120 Hz) wird die Stereobreite zur Mitte zusammengezogen. Das gilt für Unison, Chorus und Hall, damit der Bass in der Summe nicht auslöscht.
- **Kompatibilitätstest:** Beim Mono-Summieren darf der Pegel unter 150 Hz nur wenig sinken (Vorschlag: höchstens 1 dB). Die Korrelation wird gemessen.

**Effekte**

- **Hall:** Ein Hall aus mehreren verkoppelten Verzögerungsleitungen mit Dämpfung, Modulation und Vorverzögerung. Der einfache Standard-Hall von JUCE klingt metallisch und ist hier nur als Notlösung für den Prototyp gedacht.
- **Delay:** Gebrochene Verzögerungszeiten mit sauberer Interpolation. Ändert sich die Zeit (Tempo-Wechsel), wird überblendet, damit keine Tonhöhen-Sprünge entstehen. Filter in der Rückkopplung (Hoch- und Tiefpass) sind Teil des Delays.
- **Chorus:** Modulierte Verzögerung mit mindestens kubischer Interpolation, damit kein Rauschen entsteht.

**Bau und Zahlen**

- **Compiler-Einstellungen:** Für die Signalverarbeitung gelten kein Fast-Math und `-ffp-contract=off` (wo verfügbar), damit Apple Silicon und Windows nicht wegen verschmolzener Multiplikationen unterschiedlich rechnen. So bleibt die Toleranzregel aus der Teststrategie einhaltbar.
- **Render-Werkzeug:** Ein Kommandozeilen-Programm rendert einen Patch mit denselben Engine-Quellen ohne Oberfläche. Es treibt die Referenz-, Mess- und Samplerate-Tests in der CI, und der spätere MCP-Messwerkzeug-Baustein nutzt dieselbe Analyse.
- **Aufnahme in der Standalone-App:** WAV mit 24 Bit *(Maxx, 24.12.2026: Das reicht; eine Auswahl mit 32 Bit Fließkomma gibt es nicht)*.

**Preset-Checkliste für jedes Preset der Bank**

- Pegel nach Messprotokoll, kein Gleichanteil, mono-kompatibel unter 150 Hz.
- Keine Knackser beim schnellen Retriggern, saubere Velocity-Reaktion.
- Der gesamte Tonumfang (von C-1 bis C8) ohne Aliasing und ohne Dumpfheit gehört, Pitch-Bend ausprobiert (Aftertouch erst, wenn es gebaut ist).
- Gleicher Klang bei 44,1 und 96 kHz.

## Bedienung für Einsteiger: Review aus Nutzersicht

Dieser Abschnitt prüft den Plan aus Sicht von jemandem, der Musik machen will und von Synthese, Mathe und Signalverarbeitung nichts weiß. Die Leitfrage: Kommt so jemand in fünf Minuten zu einem Klang, der ihm gefällt, und fühlt er sich dabei nicht dumm? Der Plan war bisher auf Entwickler und Tüftler zugeschnitten. Die folgenden Änderungen schließen die größten Lücken.

**1. Zwei Ansichten: Einfach und Experte**

- **Problem:** Slots, Rollen, Formeleditor und Patch-Canvas schrecken Einsteiger ab. Wer das Plugin öffnet, sieht sofort Mathematik.
- **Änderung:** Das Plugin hat zwei Ansichten. **Einfach** ist der Standard und zeigt nur Preset-Browser, die acht Macros mit musikalischen Namen, das XY-Pad, Würfel, Effekte und eine Anzeige des Klangs. **Experte** zeigt Slots, Formeln und später das Canvas. Man wechselt mit einem Knopf, und der Klang bleibt gleich.
- **Macros bekommen pro Preset eigene Namen** wie „Punch“, „Länge“ oder „Wärme“, nicht „Macro 3“. Das Preset legt fest, was sie steuern.
- **Zeitpunkt:** Die Einfach-Ansicht entsteht zusammen mit der ersten Slot-Ansicht, denn sie braucht keine neue Technik. Das Canvas bleibt Experten-Funktion.

**2. Die erste Minute**

- **Start:** Das Plugin lädt ein Preset, das auf Tastendruck klingt, in angenehmer Lautstärke. Die Standalone-App wählt das Standard-Audiogerät selbst und zeigt, wenn MIDI oder Ton fehlen.
- **Kurze Führung:** Beim ersten Start gibt es eine abbrechbare Tour mit vier bis fünf Schritten: Preset wählen, Macro drehen, Würfeln, Speichern. Sie lässt sich im Hilfemenü wiederholen.
- **„Kein Ton?“-Hilfe:** Ein stiller Patch ist das häufigste Einsteigerproblem. Die Oberfläche zeigt eine MIDI-Lampe, eine Pegelanzeige und bei Stille eine Diagnose in einfachen Worten, zum Beispiel „Keine MIDI-Noten kommen an“ oder „Die Lautstärke-Formel liefert null“. Die MIDI-Lampe steht in Plugin und App in der Statuszeile (Maxx, 25.12.2026).
- **„Zurück zum Original“:** Jedes Preset lässt sich mit einem Klick zurücksetzen, und ein Vergleichsschalter zeigt den Klang vor der Änderung. Nichts, was man ausprobiert, geht kaputt.

**3. Sprache ohne Fachwörter**

- Die Oberfläche nutzt Alltagswörter. Beispiele: „Harter Einsatz“ statt Hard Attack, „Tonart“ und „Ton einrasten“ statt Quantisierer.
- Jedes Element hat einen Tooltip mit einem Satz und einem Beispiel. Fachbegriffe erscheinen in der Experten-Ansicht, jeweils mit „Was ist das?“.
- Ein Glossar und eine Übersicht der Tasten- und Mausbedienung stehen vor der Beta in der Hilfe der App, für Menschen ohne Vorwissen *(Maxx, 24.12.2026: Tester sollen nichts raten müssen)*.

**4. Anhören statt Lesen**

- Jeder Baustein im Science-Pack hat neben dem Tooltip einen **Anhören-Knopf**, der ihn kurz allein spielt. So versteht man „Herzschlag“ oder „Wassertropfen“, ohne die Formel zu lesen.
- Die Anzeige im Experten-Modus zeigt Kurve und Klang gemeinsam, damit man sieht, was die Formel macht.

**5. Fehler und Formeleditor**

- Fehlermeldungen sagen, wo und was falsch ist, in einfachen Worten, und schlagen eine Korrektur vor („Klammer fehlt nach Position 12“).
- Ein Tippfehler lässt den letzten funktionierenden Klang weiterlaufen (siehe Produzenten-Review).
- Der Editor schlägt beim Tippen Bausteine und Funktionen vor.

**6. Presets finden**

- Der Browser sortiert nach dem, was man hören will (Genre, Instrumenttyp, Stimmung wie „dunkel“ oder „weich“), nicht nach Mathematik.
- Die Preset-Liste ist auch in der DAW-eigenen Preset-Auswahl sichtbar (Programme bei VST3, Werks-Presets bei AU in Logic), denn dort suchen viele Einsteiger zuerst.
- Eigene Presets lassen sich per Drag-and-Drop aus dem Dateimanager importieren. Ein Knopf „Ordner öffnen“ zeigt, wo Presets und Themes liegen.

**7. Sprache der Oberfläche, Hilfe und Anleitung**

- **Oberfläche:** Alle Texte stehen in Sprachdateien. Version 1 erscheint auf Englisch und Deutsch.
- **Sprachauswahl** (entschieden 20.12.2026, Phase 2): Die Sprache folgt zunächst dem System (erste Sprache in den macOS-Einstellungen), weil Hosts Plugins keine eigene Sprache mitgeben. In den Plugin-Einstellungen lässt sie sich auf Deutsch oder Englisch festlegen, gespeichert für alle Instanzen und nicht im Patch. Grund: Viele Produzenten haben ein englisches System und wollen trotzdem eine deutsche Oberfläche, oder umgekehrt.
- **Hilfe:** Eine Schnellstart-Anleitung (eine Seite), eine Hilfe in der App und kurze Videos zu den ersten fünf Minuten. Dazu eine Liste bekannter DAW-Besonderheiten und häufiger Fragen.
- **Parameter in der DAW:** Automation zeigt dort im besten Fall musikalische Namen. Wo der Host Umbenennungen ignoriert, steht `k1` bis `k64` (siehe Host-Verhalten). Die wichtigsten Regler haben feste, lesbare Namen.

**8. Installation und Lizenz**

- Ein Installer, der Plugin, Standalone-App und Presets zusammen einrichtet, auf dem Mac vorerst nur ad-hoc signiert und nicht notarisiert (kein bezahltes Apple-Developer-Konto, Entscheidung 19.12.2026), auf Windows unsigniert in der Beta. Nach der Installation findet die DAW das Plugin ohne weiteren Schritt. **Für die Beta genügt ein ZIP, der Installer (`.pkg`) kommt in Phase 5** (Maxx, 24.12.2026). *(Maxx, 27.12.2026: Die Beta enthält ZIP und `.pkg`.)*
- **Lizenzschutz:** Der Synth sendet nichts an das Netz. Eine Online-Aktivierung ist damit ausgeschlossen. Möglich sind eine Offline-Lizenzdatei oder kein Kopierschutz. Das gehört zur offenen Frage „Preismodell und Vertrieb“.

**9. Zugänglichkeit und Lesbarkeit**

- Das Neon-Theme darf Information nicht nur über Farbe zeigen. Kabel und Anschlüsse im Canvas unterscheiden sich auch durch Form oder Beschriftung, damit Farbenblinde sie unterscheiden können.
- Schriftgrößen und Kontrast werden pro Theme geprüft, Mindestgröße in der Einfach-Ansicht ist lesbar bei 100 Prozent Skalierung. Alle Elemente lassen sich mit der Tastatur erreichen.

**10. KI-Anbindung (MCP) für Einsteiger**

- Der MCP-Server ist ausgeschaltet. Ein Knopf „Verbindung einrichten“ zeigt Schritt für Schritt, was in der KI-Anwendung einzutragen ist, mit Kopier-Schaltfläche für Adresse und Token. Ohne diese Hilfe ist die Funktion für Einsteiger zu technisch.

**Abnahme durch echte Einsteiger.** Vor dem Release testen mindestens fünf Personen ohne Synthese-Erfahrung, davon zwei in der Beta-Gruppe. Aufgaben: Plugin laden, einen Klang wählen, ihn mit Macros verändern, Würfeln, speichern, in der DAW automatisieren. Ziel: Mindestens vier von fünf schaffen jede Aufgabe in fünf Minuten ohne Hilfe. Die Ergebnisse fließen in Phase 2 und 3 ein.

## Projektplanung: Review des Projektmanagers

Der Plan ist inhaltlich dicht, aber für eine einzelne Person sehr groß. Dieser Abschnitt prüft, ob er sich durchhalten lässt.

**Befund.** Version 1 umfasst: Formelsprache mit Parser und Bytecode, Engine mit Filter, Unison und Effekten, Quantisierer, Verkettung, Morph, Automation, Einfach- und Experten-Ansicht, Patch-Canvas, drei Themes, Science-Pack, Würfel, MCP-Server, Standalone-App, 100 Presets, zwei Sprachen, Installer mit Signierung für zwei Systeme, Hilfe und Videos sowie Beta- und Einsteiger-Tests. Das ist grob gesprochen die Arbeit mehrerer Jahre in Teilzeit. Das ist eine Einschätzung ohne Messung. Phase 0 liefert die Zahlen, und erst danach setzen wir Zeiträume (wie bisher geplant).

**Meilensteine mit Wirkung nach außen**

- **M1 nach Phase 1, „Klingt“:** Kick, Bass und Arp aus Presets, im Standalone und in Live spielbar, am Ende der Phase auch in Logic. Hörprobe für dich.
- **M2 nach Phase 2, interne Beta:** Du nutzt das Plugin in eigenen Tracks (steht schon im Plan).
- **M3 nach Phase 3, geschlossene Beta:** Externe Tester und der erste Einsteiger-Test. Ab hier gibst du Software an Dritte weiter. Die AGPLv3 deckt das ab, solange der Quellcode zu jeder weitergegebenen Version öffentlich ist.
- **M4 nach Phase 5, Release.**

**Ausstiegskriterien in Phase 0.** Schafft der Interpreter das Rechenbudget nicht, oder hält die Render-Probe keine 60 Bilder pro Sekunde, oder scheitert der Test der Parameter-Namen in den DAWs, wird der Plan vor Phase 1 angepasst und nicht danach.

**Streichliste, falls Zeit oder Kraft knapp werden** (von oben nach unten, der Kern bleibt: Formelsprache, Engine, Filter, Presets, Stabilität, Einfach-Ansicht)

1. Linux-Build in der CI nur noch bei Bedarf.
2. Eigener Hall und Chorus durch einfachere Effekte ersetzen.
3. Ausbaustufen des Canvas (Zoom, Auto-Layout, Kabel einfügen) auf später schieben.
4. Nur ein Theme in Version 1, die anderen als Update.
5. Stärkeregler des Würfels und weitere Science-Pack-Kategorien (Physik, Fraktale) später.
6. Deutsch als zweite Sprache als Update.
7. Letzte Reserve: der MCP-Server. Er ist für Version 1 entschieden, wird also nur durch eine bewusste neue Entscheidung am Gate nach Phase 3 gestrichen.

**Arbeitsweise**

- Immer eine Phase auf einmal. Jede endet mit Hörprobe und Gate.
- Das Entscheidungsprotokoll bleibt dieses Dokument. Neues kommt nur hinein, wenn dafür etwas wegfällt.
- Der Quellcode liegt in einem öffentlichen GitHub-Repository im persönlichen Konto markus-fischbacher, mit Sicherung an einem zweiten Ort. Du bist die einzige Person im Projekt, ein Ausfall oder Rechnerverlust darf nichts kosten.
- Frühe Erfolgserlebnisse halten die Motivation: Das Standalone-Ziel ab Phase 0 gibt dir schon früh einen spielbaren Prototyp.

**Abhängigkeiten.** Den kritischen Pfad bilden die Sprach-Spezifikation, Parser und Bytecode, die Engine und die Befehlsschicht. Oberfläche, Würfel und MCP-Server hängen alle an der Befehlsschicht. Sie wird deshalb in Phase 1 früh stabilisiert.

**Aufgaben mit Wartezeit, die früh starten müssen**

- Klärung der Windows-Signierung (Identitätsprüfungen können dauern). Die Anmeldung beim Apple Developer Program ist zurückgestellt, Entscheidung 19.12.2026: kein bezahltes Konto vorerst.
- Namens- und Markenrecherche, Domain, Konten in sozialen Netzwerken.
- Auswahl eines Shops und Anlegen des GitHub-Repositorys mit CI. Die Lizenzfrage für den Start ist entschieden (AGPLv3).
- Gewinnen der Beta-Tester (zum Beispiel in Foren und Gruppen von Produzenten).

**Kostenübersicht** (zu prüfen, bevor etwas gekauft wird)

| Posten | Stand |
| --- | --- |
| JUCE | Kostenlos unter AGPLv3, entschieden für den Start (Quellcode öffentlich). Für geschlossenen Code später eine JUCE-Lizenz nach Umsatzstufe, siehe Rechts-Abschnitt |
| Apple Developer Program | Jahresgebühr, laut Apple 99 US-Dollar. Zurückgestellt, Entscheidung 19.12.2026: wird vorerst nicht gekauft. **Entscheidung 27.12.2026:** Die Beta erscheint ohne Konto, gekauft wird vor Release 1.0 |
| Windows-Signierung | OV-Zertifikat 150 bis 300 US-Dollar im Jahr oder Azure Artifact Signing um 10 US-Dollar im Monat (für Einzelpersonen laut Microsoft nur USA und Kanada), siehe Rechts-Abschnitt |
| Webseite, Domain, Shop | Laufende Gebühren, hängen vom Anbieter ab |
| CI-Rechenzeit | Im öffentlichen GitHub-Repository sind die Standard-Runner für Linux, Windows und macOS kostenlos. Größere Runner kosten immer Geld und werden nicht genutzt |
| Tester, Grafik, Sound-Design-Hilfe | Optional |

**Zu entscheiden:** Meilensteine mit geschlossener Beta nach Phase 3, die Streichliste in dieser Reihenfolge und der frühe Start der Aufgaben mit Wartezeit. Empfehlung: alles ja.

## Sicherheit: Review des Security-Experten

Der MCP-Server ist die einzige Verbindung des Plugins zur Außenwelt, und er läuft im Prozess der DAW mit den Rechten des Nutzers. Die MCP-Spezifikation verlangt für den HTTP-Transport, dass Server den Origin-Header prüfen, um DNS-Rebinding-Angriffe zu verhindern. Mehrere Standard-Bibliotheken hatten das zunächst ausgeschaltet und wurden deshalb korrigiert. Wir bauen den Server selbst, also müssen wir alles selbst richtig machen. Die schon im Plan stehenden Punkte (nur lokale Schleife, Origin und Host prüfen, Token, Größen- und Ratenlimits) bleiben. Dazu kommt:

- **Prompt-Injection über Daten:** Preset-Namen, Beschreibungen und Tooltips aus geteilten Dateien landen beim Lesen im KI-Client. Dort können Anweisungen versteckt sein. Alle Texte aus Dateien gelten als Daten: Längenlimit, Steuerzeichen entfernen, in den Antworten als „unvertraut“ markieren. Die KI kann nur über die Befehlsschicht ändern, was die Prüfung zulässt.
- **Keine Datei- und Pfadzugriffe:** Es gibt kein Werkzeug, das Pfade liest oder schreibt. Presets werden nur über Namen oder Kennungen aus der Preset-Bibliothek geladen, nie über Pfade. Das verhindert das Verlassen des Ordners (Path Traversal).
- **Token:** Zufällig mit mindestens 128 Bit, pro Installation, in einer Datei, die nur der Nutzer lesen kann, nie in Logs und nie in der Adresse. Vergleich in konstanter Zeit, Knopf zum Erneuern.
- **Netzwerk:** Nur 127.0.0.1 und ::1, nie 0.0.0.0, keine Tunnel. Die Instanzliste liegt in einer Datei im Nutzerordner. *(Stand 23.12.2026, Maxx, O5: nur 127.0.0.1, kein ::1.)*
- **Bestätigungsmodus standardmäßig an:** Änderungen der KI erscheinen als Vorschlag, bis du sie bestätigst. Wer will, schaltet auf „automatisch“. Alle KI-Änderungen stehen im Verlauf und lassen sich mit einem Klick zurücknehmen.
- **Grenzen der KI-Befehle:** Jeder Wert wird in der Befehlsschicht begrenzt. Die KI kann den Limiter nicht aushebeln und keine Formeln einreichen, die das Rechenbudget sprengen (derselbe Prüfer wie für Nutzer).
- **Verbindungen und Zeit:** Höchstens wenige gleichzeitige Verbindungen, Timeouts für jede Anfrage, Rate-Limit pro Verbindung.
- **Absturzsicherheit:** Ein Fehler im Server darf die DAW nicht beenden. Keine Ausnahmen über Thread-Grenzen, Bounds-Checks im Parser, und in der CI laufen Speicher-Prüfer (AddressSanitizer, UndefinedBehaviorSanitizer) zusammen mit dem Fuzzing.
- **Lieferkette:** Wenige, feste Versionen der Abhängigkeiten, automatische Schwachstellenprüfung und eine Stückliste der Bestandteile (SBOM) zu jedem Release. Die Stückliste braucht auch der Rechts-Abschnitt.
- **Updates:** Der Synth meldet sich nicht beim Netz, also gibt es keine automatische Update-Prüfung. Sicherheitsupdates erreichen Nutzer nur über die Webseite. Die Versionsnummer steht gut sichtbar im Plugin, und die Webseite führt eine Liste mit Sicherheitshinweisen.
- **Datenschutz:** Der Synth selbst sendet nichts. Der KI-Client sendet Patch-Inhalte an seinen Anbieter. Das steht im Datenschutzhinweis des MCP-Schalters (siehe oben).
- **Prüfung der Wirksamkeit:** Der Origin- und Host-Test im QA-Plan simuliert einen Rebinding-Angriff. Vor dem Release prüfen wir den Server zusätzlich mit einer Checkliste aus der OWASP-Sicherheitsanleitung für MCP.

**Zu klären:** Ob die aktuelle MCP-Spezifikation für einen rein lokalen Server mit festem Token eine andere Anmeldung (OAuth) verlangt oder erlaubt, prüfen wir in Phase 0. **Zu entscheiden:** Bestätigungsmodus standardmäßig an. Empfehlung ja. *(Stand 23.12.2026, Maxx, O18: entschieden, Standard an.)*

Quellen: [MCP-Sicherheitshinweise](https://modelcontextprotocol.io/specification/2026-07-28/basic/security_best_practices), [OWASP MCP Security Cheat Sheet](https://cheatsheetseries.owasp.org/cheatsheets/MCP_Security_Cheat_Sheet.html), [Hinweis zu DNS-Rebinding im TypeScript-SDK](https://github.com/modelcontextprotocol/typescript-sdk/security/advisories/GHSA-w48q-cv73-mx4w).

## Recht und Lizenzen: Review des Rechts- und Lizenzprüfers

Dies ist keine Rechtsberatung. Der Abschnitt sammelt, was zu klären ist, und welche Fragen ein Anwalt oder Steuerberater beantworten sollte. Die Angaben zu Gebühren und Fristen stammen aus öffentlichen Quellen vom Dezember 2026 und sind vor jeder Entscheidung gegenzuprüfen.

**1. JUCE-Lizenz**

- JUCE ist doppelt lizenziert: kostenlos unter der AGPLv3 (der gesamte Quellcode des Plugins müsste dann ebenfalls unter AGPLv3 offengelegt werden) oder mit einer JUCE-Lizenz, wenn der Code geschlossen bleiben soll.
- Laut JUCE-Forum und Sound on Sound gibt es bei JUCE 8 drei Stufen: ein kostenloser Einstieg (Starter), Indie mit 40 US-Dollar im Monat oder 800 US-Dollar einmalig und Pro mit 175 US-Dollar im Monat oder 3.500 US-Dollar einmalig. Die Umsatzgrenzen lauten nach einer Mitteilung im Forum 20.000 US-Dollar für Starter und 300.000 US-Dollar für Indie. Andere Forumsbeiträge nennen für die kostenlose Stufe abweichende Regeln. Die Stufen und Grenzen müssen auf juce.com und im Lizenztext geprüft werden.
- Die Grenze richtet sich bei Einzelpersonen nach allen Einnahmen aus der Nutzung des Frameworks, bei Firmen nach dem gesamten Umsatz.
- **Wichtig für den Zeitplan:** Schon die Weitergabe an Beta-Tester ist eine Weitergabe an Dritte. Unter AGPLv3 ist die Beta damit abgedeckt, solange der Quellcode zu jeder weitergegebenen Version öffentlich ist (siehe Abschnitt Quellcode und GitHub).

**2. VST3, AU und Markennamen**

- Das VST3-SDK steht seit Version 3.8 unter der MIT-Lizenz. Closed Source und Verkauf sind erlaubt. Der Lizenztext muss beiliegen. Wir verwenden mindestens diese SDK-Version (die JUCE-Version bringt eine eigene Kopie mit, das prüfen wir).
- Die Nutzung der Marke „VST“ und des Logos ist freiwillig, aber wenn wir sie nutzen, gelten die Steinberg-Richtlinien. Insbesondere darf „VST“ nicht im Produktnamen stehen. Empfehlung: kurzer Hinweis „VST is a registered trademark of Steinberg Media Technologies GmbH“ auf der Webseite, wenn wir VST3 erwähnen.
- „Ableton Live“, „Logic Pro“ und „Audio Units“ sind Marken. Wir nennen sie nur sachlich („getestet mit“) und mit Markenhinweis.

**3. Open-Source-Bestandteile und Schriften**

- Alle Bibliotheken (JUCE, VST3-SDK, HTTP- und JSON-Bibliothek, Schriften) mit ihren Lizenztexten in den Installer, in den Über-Dialog und auf die Webseite. Die Stückliste aus dem Security-Abschnitt liefert die Grundlage.
- Die fünf Schriften stehen meines Wissens unter der SIL Open Font License. Die Datei jeder Schrift ist vor der Auslieferung einzeln zu prüfen. Der Lizenztext liegt bei, geschützte Schriftnamen beachten, die Schriften werden nicht einzeln verkauft.
- **Herkunft der Formeln:** Die zehn Beispiele stammen aus einem Instagram-Beitrag. Mathematische Formeln selbst sind nicht schützbar, aber Texte, Bezeichnungen und Klangbeispiele daraus übernehmen wir nicht. Bausteine und Tooltips schreiben wir selbst.
- Es gibt keine Samples, das vereinfacht die Rechtslage deutlich (siehe Nicht-Ziele).

**4. Name und Marke**

- **Rechteinhaber:** Klirrwerk (entschieden, Maxx, 25.12.2026). Steht in der README und im Über-Dialog.

- Vor dem öffentlichen Auftritt recherchieren: Markenregister (DPMA, EUIPO, USPTO), Domain, Plugin-Datenbanken und Soziale Netzwerke. Für „Sine Qua Non“ ist die Recherche unten ein erster Schritt, die offizielle Markenrecherche steht noch aus. *(Entscheidung 27.12.2026: Die Registersuche entfällt derzeit.)*

* **Entschieden:** Produktname „Sine Qua Non“ (lateinisch: „ohne das nicht“), Kürzel „SQN“, Bundle-Kennung com.klirrwerk.sqn. „Math Phonk“ war nur der Arbeitstitel.
* **Websuche (Dezember 2026):** Kein Plugin „Sine Qua Non“ gefunden. Belegt sind Theorem (Hivetune), Axiom, Lissajous, QED, Tau, Nabla und Eigen, und Zeta klingt wie Z3TA+. Für „SQN“ gibt es ähnliche Namen (SQK One, SQ4, SQ80 V).
* **Folge:** „SQN“ dient nur als Kürzel in Oberfläche und Logo und wird nicht als eigene Marke angemeldet. Markenregister (DPMA, EUIPO, TMview, USPTO), Domains und Namen in sozialen Netzwerken sind vor M3 zu prüfen. Das ist keine Rechtsberatung. *(Entscheidung 27.12.2026: entfällt derzeit.)*
* **Wettbewerb:** Theorem von Hivetune (formelgesteuerter Wavetable-Synth, 40 USD/EUR), Kmath Synthesizer (mathematische Ausdrücke, VST, AU, Standalone) und Equations von Decent Samples (Taschenrechner-Synth) gehören in die Marktprüfung, siehe Abschnitt „Markt und Positionierung: Review des Produktmanagers“.

**5. Verkauf und Geschäft** (falls du in der EU ansässig bist)

- Selbstständige Tätigkeit anmelden und Steuern klären. Dafür gehört ein Steuerberater dazu.
- Digitale Produkte an Verbraucher unterliegen der Umsatzsteuer des Käuferlandes. Ein Shop, der als Wiederverkäufer auftritt (Merchant of Record) und Steuer, Rechnungen und Widerruf übernimmt, spart viel Arbeit. Empfehlung: einen solchen Anbieter nutzen.
- Pflicht zum Impressum für die Webseite, Datenschutzerklärung (DSGVO) für Webseite, Shop und Newsletter, EULA und Widerrufsbelehrung für digitale Inhalte.

**6. Haftung und Produktsicherheit (EU)**

- Die neue EU-Produkthaftungsrichtlinie 2024/2853 gilt für Produkte, die nach dem 9. Dezember 2026 in Verkehr gebracht werden, und zählt Software ausdrücklich als Produkt. Die Haftung ist verschuldensunabhängig. Haftungsausschlüsse in der EULA ändern daran voraussichtlich wenig. Das klärt ein Anwalt.
- Praktische Folgen: Gehörschutz-Hinweis in der Hilfe (das Plugin kann sehr laute Signale erzeugen), der Sicherheits-Limiter ist als Schutz an (von Dir abschaltbar, von einer KI nicht; Maxx, 24.12.2026), und gespeicherte Projekte dürfen durch das Plugin nicht beschädigt werden (Qualitätsziel aus der Teststrategie).
- Der EU Cyber Resilience Act verlangt von Herstellern von Produkten mit digitalen Elementen Meldungen über aktiv ausgenutzte Schwachstellen seit dem 11. September 2026. Die Hauptpflichten gelten ab dem 11. Dezember 2027. Ob und in welcher Form ein lokales Audio-Plugin mit Netzwerk-Schnittstelle darunter fällt, ist zu klären. Rechne vorsorglich mit: Meldeweg für Schwachstellen (Kontaktadresse), Sicherheitsupdates über einen angegebenen Zeitraum, Stückliste und technischer Dokumentation. Der MCP-Server erhöht die Wahrscheinlichkeit, dass das Plugin betroffen ist.

**7. Signierung und Plattformen**

- Mac: Vorerst nur ad-hoc signiert, nicht notarisiert (Entscheidung 19.12.2026, siehe „Signierung ohne Notarisierung“). Mit Developer-ID-Zertifikat, Signierung und Notarisierung (Apple Developer Program) erst, wenn Maxx ein Konto kauft.
- Windows: Laut Microsoft ist Azure Artifact Signing für Organisationen in den USA, Kanada, der EU und Großbritannien verfügbar, für Einzelpersonen derzeit nur in den USA und Kanada. Sonst bleibt ein OV-Zertifikat einer Zertifizierungsstelle (150 bis 300 US-Dollar im Jahr). In beiden Fällen baut sich der SmartScreen-Ruf erst mit der Zeit auf. Neue Versionen können anfangs Warnungen zeigen, die Installationsanleitung erklärt das.

**Fragen für Anwalt und Steuerberater** (einmalig, vor Meilenstein M3): Welche JUCE-Stufe bei deinen Umsatzerwartungen? Rechtsform und Steuern beim Verkauf von Software? Wirkung der Produkthaftungsrichtlinie auf Haftungsklauseln? Betroffenheit durch den Cyber Resilience Act? Prüfung von EULA und Widerrufstexten?

**Zu entscheiden:** Lizenzweg beim Verkauf (Start unter AGPLv3 ist entschieden. Ein späterer Wechsel zu geschlossenem Code braucht eine JUCE-Lizenz und die Zustimmung aller Beitragenden), Verkauf über einen Merchant of Record (Empfehlung ja) und eine einmalige anwaltliche und steuerliche Beratung vor der Beta (Empfehlung ja; **entschieden 27.12.2026: keine Beratung**).

Quellen: [JUCE-8-Lizenz im Forum](https://forum.juce.com/t/amendments-to-the-juce-end-user-licence-agreement-for-juce-8/61265), [Sound on Sound zu JUCE 8](https://www.soundonsound.com/news/juce-8-development-platform-released), [VST3-Lizenz](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License), [VST-Nutzungsrichtlinien](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/Usage+guidelines.html), [Microsoft zu Signaturoptionen](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options), [EU-Kommission zur Produkthaftung](https://single-market-economy.ec.europa.eu/single-market/goods/free-movement-sectors/liability-defective-products_en), [EU-Kommission zum Cyber Resilience Act](https://commission.europa.eu/news-and-media/news/safer-and-more-secure-digital-products-2026-09-11_en).

## Quellcode und GitHub: Lizenz und CI/CD

**Entschieden:** Das Projekt beginnt quelloffen. Der Code liegt in einem öffentlichen GitHub-Repository unter der AGPLv3, damit JUCE kostenlos genutzt werden kann und GitHub Actions (CI/CD) nichts kostet. Nach der GitHub-Dokumentation sind die Standard-Runner in öffentlichen Repositories kostenlos, die größeren Runner dagegen immer kostenpflichtig. Wir nutzen nur Standard-Runner. ([Abrechnung von GitHub Actions](https://docs.github.com/en/billing/concepts/product-billing/github-actions))

**CI/CD mit GitHub Actions**

- **Bei jedem Push:** Bau auf macOS (Apple Silicon), Windows und Linux, dazu Modultests, Eigenschaftstests, `pluginval` und die Klang-Referenztests aus der Teststrategie. Vor jedem Push oder Pull-Request baust und testest du lokal, danach läuft die CI in GitHub.
- **Nachts:** Längere Läufe wie Fuzzing und Messtests. Dauerläufe laufen nicht in der CI, sondern werden bei Bedarf gezielt lokal getestet.
- **Bei einem Versions-Tag:** Der Release-Ablauf baut, signiert (vorerst ad-hoc, notarisiert erst mit Apple-Konto), erstellt das Paket (Beta: ZIP, ab Phase 5 Installer; Maxx, 24.12.2026) und hängt sie an ein GitHub-Release. Das ist auch der Weg, die Beta zu verteilen. *(Seit dem 27.12.2026 legt der Tag einen Entwurf mit ZIP und `.pkg` an, den Maxx selbst veröffentlicht: [release-ablauf.md](release-ablauf.md).)*
- **Nur Apple Silicon:** Intel-Macs werden nicht unterstützt. Es gibt keinen Universal-Build und keinen Intel-Runner.
- **Kostenkontrolle:** Mac-Minuten zählen bei privaten Repositories zehnfach. Sollte das Repository je privat werden, gilt die Kostenrechnung neu.

**Folgen der Quelloffenheit**

- **AGPL-Pflichten:** Zu jeder weitergegebenen Version gehört der passende Quellcode (Release verweist auf den Commit), der Lizenztext und die Hinweise auf die Bestandteile. Beiträge Dritter stehen ebenfalls unter AGPLv3.
- **Kompatible Abhängigkeiten:** Alles, was wir einbinden, muss mit der AGPLv3 verträglich sein. VST3-SDK (MIT) und die Schriften (OFL) passen, JUCE steht unter AGPLv3. Proprietäre SDKs wie AAX sind ausgeschlossen. Jede neue Bibliothek wird vor dem Einbinden geprüft.
- **Später geschlossener Code:** Möglich nur mit einer JUCE-Lizenz und wenn alle, die Code beigetragen haben, zustimmen. Bereits veröffentlichte AGPL-Versionen bleiben AGPL. Deshalb nehmen wir bis zu dieser Entscheidung keine Code-Beiträge von Dritten an (Issues und Ideen sind willkommen) oder nur mit einer Beitragsvereinbarung (CLA).
- **Verkauf trotz offenem Code:** Auch unter AGPLv3 darf man fertige Programme verkaufen. Käufer dürfen sie aber weitergeben, und der Quellcode ist frei. Der Wert liegt dann in Installer, Updates, Support, Dokumentation, Marke und Preset-Bank. Das Geschäftsmodell klingt in der offenen Frage „Preismodell und Vertrieb“ nach.
- **Preset-Bank:** Presets sind Daten und können eine eigene Lizenz haben (zum Beispiel getrennt vom Code). *(Entscheidung Maxx, 24.12.2026: Die Bank steht wie der Code unter der AGPLv3.)*
- **Marke:** Die AGPL gibt keine Markenrechte. Eine kurze Markenrichtlinie im Repository verhindert Verwechslungen durch Forks. Das macht die Namensrecherche noch wichtiger.
- **Cyber Resilience Act:** Nach meinem Verständnis befreit Quelloffenheit allein nicht, wenn das Plugin kommerziell angeboten wird. Die Frage gehört in die Liste für den Anwalt.

**Sicherheit im öffentlichen Repository**

- Keine Zertifikate, Schlüssel oder Token im Code. Signierdaten liegen als verschlüsselte Secrets in GitHub. Das Secret-Scanning wird eingeschaltet. Pull-Requests aus Forks bekommen keine Secrets.
- Das MCP-Token entsteht pro Installation und steht nirgends im Repository. Die Sicherheit des Servers darf nicht auf geheimem Code beruhen. Sie beruht auf dem Token und den Prüfungen.
- Schwachstellen werden über die private Meldefunktion von GitHub und eine Datei `SECURITY.md` gemeldet. Das ist zugleich der Meldeweg, den der Cyber Resilience Act verlangen könnte.
- Automatische Prüfung der Abhängigkeiten (Dependabot) und die Stückliste (SBOM) aus der CI.

**Fehlerberichte**

- „Diagnose speichern“ erzeugt eine Datei mit technischen Angaben. Du siehst sie Dir an und schickst sie selbst, zum Beispiel an ein GitHub-Issue; SQN sendet nichts. Kommt **vor der Beta** *(Maxx, 24.12.2026: Ohne sie fehlen bei Fehlerberichten die Angaben; seit dem 25.12.2026 gebaut)*. Issue-Vorlagen fragen System, DAW, Version und Schritte ab.
- Die Diagnose enthält keine Namen, Pfade oder anderen persönlichen Daten. Das prüft ein Test.
- *(Entschieden Maxx, 24.12.2026, gebaut vor der Beta)*: Zahnrad → „Diagnose speichern …“. Die Person sieht die Textdatei an, speichert sie und gibt sie selbst weiter; SQN sendet nichts und schreibt von allein nichts. Der aktuelle Klang kommt nur mit einem Haken hinein (Standard aus). Eine lokale Logdatei und ein Absturz-Fänger sind **später**, nicht Teil der Beta.

**Repository-Grundausstattung in Phase 0:** Lizenzdatei, Liste der Drittanbieter-Lizenzen, `README`, `CONTRIBUTING`, `SECURITY.md`, Issue-Vorlagen, geschützter Hauptzweig mit Pflicht-Tests, Secret-Scanning, Dependabot und das erste CI-Gerüst für die drei Systeme.

**Entschieden:** Die Preset-Bank steht wie der Code unter der AGPLv3 *(Entscheidung Maxx, 24.12.2026; vorher war eine eigene Lizenz geplant)*. Bis zur Lizenzfrage für den Verkauf gibt es keine Code-Beiträge von Dritten. Im Repository liegt eine Markenrichtlinie.

## Teststrategie und Abnahme

Dieser Abschnitt stammt aus dem QA-Review. Er legt fest, woran wir erkennen, dass etwas fertig ist. Ohne messbare Kriterien kann ein Gate nicht bestanden werden.

**Testebenen**

- **Modultests:** Parser, Prüfer, Bytecode-Übersetzer, Patch-Befehle (inklusive Undo und Redo), Quantisierer und Parameter-Zuordnung. Sie laufen bei jedem Commit.
- **Eigenschaftstests:** Statt einzelner Beispiele prüfen wir Regeln mit vielen Zufallseingaben. Beispiele: Der Ausgang ist immer endlich und unter dem Limiter-Pegel. Text, Syntaxbaum und zurück zu Text ergibt dieselbe Formel. Jede Befehlsfolge mit anschließendem Undo ergibt den Ausgangszustand. Eine Note nach Note-Off wird nach der Release-Zeit still.
- **Klangtests mit Referenzdateien:** Jeder Baustein und jedes Preset hat eine gespeicherte Referenz-Wiedergabe. Der Test rendert neu und vergleicht mit einer Toleranz. Ändert sich der Klang absichtlich, wird die Referenz bewusst neu freigegeben.
- **Messtests:** Aliasing-Abstand bei einem Sweep, Pegel, Gleichanteil und Verzerrungswerte der Verzerrer, jeweils mit Grenzwert. Das ist der Beleg für „Klang sauber“ aus Phase 1.
- **Integrationstests:** Plugin laden, Patch speichern, Plugin entladen, neu laden, vergleichen. Dazu gehört ein eingechecktes Archiv alter Patch-Dateien aus jeder Version, das nie gelöscht wird (Migrationstest).
- **Handtests:** Hörtest-Checkliste, Bedienung der Oberfläche und Verhalten in echten DAWs. Vor jedem Release läuft ein fester Smoke-Test mit Checkliste.

**Präzisierung zum Determinismus.** Bit-gleiche Ergebnisse auf allen Systemen sind nicht garantiert, weil `sin`, `exp` und `tanh` der Standardbibliotheken je nach System in der letzten Stelle abweichen. Wir legen deshalb fest: Der Zufallsgenerator, die Chaos-Bausteine und die Funktionen der eigenen Mathe-Bibliothek sind auf Mac und Windows exakt reproduzierbar, weil wir sie selbst implementieren und nur Grundrechenarten nutzen. Der fertige Klang eines Patches darf zwischen Systemen minimal abweichen, mit einem Grenzwert im Referenztest (unter -100 dB gegenüber dem Signal), weil Compiler und SIMD-Pfade die Rechenreihenfolge leicht verändern können. Echtzeit- und Offline-Render auf demselben System müssen exakt gleich sein.

**Host-Matrix**

| System | Pflicht-DAW (jeder Release) | Format |
| --- | --- | --- |
| macOS, Apple Silicon | Ableton Live, Logic Pro | VST3 (Live), AU (Logic und Live), `auval` besteht |
| Windows | Ableton Live | VST3 |
| Linux | keine (nur Build, nicht getestet) | VST3, nur gebaut, nicht getestet und nicht unterstützt; `pluginval` in der CI |

**Reihenfolge der Tests (entschieden am 19.12.2026):** Während einer Phase wird nur in Ableton Live getestet. Logic Pro kommt am Ende jeder Phase dazu, und erst danach gilt das Gate als bestanden. Logic bleibt Pflicht-DAW für jeden Release.

Das Plugin wird nur für Apple Silicon (arm64) gebaut, Intel-Macs werden nicht unterstützt. Voraussetzung sind aktuelle Betriebssysteme. Die genauen Mindestversionen legen wir in Phase 0 fest, abhängig von JUCE und den Anforderungen der beiden DAWs. Weitere DAWs (Reaper, Bitwig, FL Studio) testen die Beta-Tester, sie sind keine Pflicht.

**Abnahmekriterien je Phase** (Vorschlag, in Phase 0 mit Messwerten füllen)

| Phase | Gate bestanden, wenn |
| --- | --- |
| 0 Prototyp | Sprach-Spezifikation freigegeben. Benchmark liefert das Rechenbudget. Render-Probe hält 60 Bilder pro Sekunde auf dem M3 Pro und dem Windows-Notebook. Parameter-Test und Socket-Test in Live ausgewertet, am Ende der Phase auch in Logic. |
| 1 Kern-Synth | Alle Presets rendern ohne NaN, Knackser und Clipping. Aliasing und Pegel im Grenzwert. Patch speichern und laden ist verlustfrei. Ein langer Dauerlauf ist kein Gate-Kriterium und wird nur bei Bedarf lokal getestet. pluginval und VST3-Validator bestanden. |
| 2 Morph und Oberfläche | Parameter-Automation in Live (VST3) und, am Ende der Phase, in Logic (AU) verlustfrei aufgezeichnet und abgespielt. Oberfläche bei 100, 150 und 200 Prozent Skalierung und bei Monitorwechsel korrekt. Undo und Redo über alle Befehle bestanden. Einfach-Ansicht ohne Hilfe bedienbar, geprüft von einer Testperson mit der Standalone-App (entschieden 20.12.2026; die Abnahme mit fünf Einsteigern vor dem Release bleibt, siehe Abschnitt Bedienung für Einsteiger). |
| 3 Content und Würfel | 10 000 Würfe: Anteil abgelehnter Patches gemessen, keine stillen oder zu lauten Ergebnisse ausgegeben. Gleiche Seeds ergeben gleiche Patches. Jeder Baustein hat Tooltip und Referenz-Wiedergabe. |
| 4 MCP-Server | Protokoll-Test gegen den offiziellen Inspector. Negativtests: falsches Token, falscher Origin, zu große Anfrage, Zugriff auf geschlossene Instanz. Zwei Instanzen gleichzeitig ohne Vermischung. |
| 5 Release | **Entscheidung 27.12.2026: 1.0 nur für den Mac, mit Apple-Konto notarisiert; Windows bleibt gekennzeichnete Vorschau, die Windows-Teile gelten ab dem ersten Windows-Release** (`PLAN-phase5.md`). Installation und Deinstallation auf sauberen Rechnern mit macOS und Windows. Der Linux-Build läuft in der CI durch. Mac-Build signiert und notarisiert, falls Maxx bis dahin ein Apple-Developer-Konto kauft; sonst Mac-Build ad-hoc signiert mit Installationshinweis (entschieden am 27.12.2026: Konto vor 1.0). Windows-Build signiert. Keine offenen Fehler der Klasse A oder B. Lizenzliste vollständig. |

*Stand 19.12.2026 (Phase 0, Gate für Apple Silicon bestanden):*

| Prüfpunkt | Stand |
| --- | --- |
| Render-Probe, 60 Bilder pro Sekunde auf dem M3 Pro | bestanden (19.12.2026). Windows-Notebook zurückgestellt, Entscheidung 19.12.2026: Fokus auf Apple Silicon. |
| Parameter-Test und Socket-Test in Live (AU und VST3) | bestanden (19.12.2026), mit den Folgen aus dem Host-Review |
| Parameter-Test und Socket-Test in Logic | bestanden (19.12.2026), alle Tests ok |
| Sprach-Spezifikation | freigegeben (19.12.2026), v1.0; Taktart aus der DAW entschieden (`docs/SPEC-formelsprache-v1.0.md`) |
| Release-Probe | bestanden (19.12.2026), ohne Notarisierung: Tag → CI-Build → ad-hoc signiert → unsigniertes .pkg → GitHub-Pre-Release probe-v0.0.1, Download, Installation und Laden in Live erfolgreich |
| Alle Windows-Teile (Notebook, Rechenbudget, Render-Probe, Host-Test, MSVC-Build) | zurückgestellt, Entscheidung 19.12.2026: Fokus auf Apple Silicon |

**Das Phase-0-Gate ist für Apple Silicon (M3 Pro) bestanden (19.12.2026).** Alle Windows-Teile sind zurückgestellt und müssen nachgeholt werden, bevor Windows unterstützt wird. Windows bleibt Zielplattform.

*Stand 20.12.2026 (Phase 1, Gate für Apple Silicon bestanden):*

| Prüfpunkt | Stand |
| --- | --- |
| Presets ohne NaN, Knackser und Clipping | bestanden: Host-Tests in der CI, Hörprobe und Live-Test (20.12.2026) |
| Aliasing und Pegel im Grenzwert | bestanden: 4× reicht, alle Werks-Presets −18 LUFS (ctest `sqn_factory_levels`), Entscheidungen 18 bis 21 in `docs/PLAN-phase1.md` |
| Patch speichern und laden verlustfrei | bestanden: Host-Test (Zustands-Rundlauf), Live (Datei und Set) und Logic (Projekt) |
| pluginval, `auval` und VST3-Validator | bestanden, alle drei laufen in der CI |
| Live (VST3 und AU) | bestanden (20.12.2026), Live-Skript plus Handtest, `docs/TESTPROTOKOLL-phase1.md` |
| Logic (AU) | bestanden (20.12.2026), alle Schritte ok |

**Das Phase-1-Gate ist für Apple Silicon bestanden (20.12.2026), M1 „Klingt“ ist erreicht.** Windows bleibt zurückgestellt.

*Stand 25.12.2026 (Phase 2, Gate geschlossen auf Entscheidung von Maxx):*

| Prüfpunkt | Stand |
| --- | --- |
| Automation in Live (VST3) und Logic (AU) | bestanden: Live-Testlauf und Logic-Checkliste (23.12.2026) |
| Skalierung und Monitorwechsel | bestanden: Handtest, `docs/TESTPROTOKOLL-phase2.md`, Abschnitt 9 |
| Undo und Redo über alle Befehle | bestanden: Kern-Tests in der CI und Handtest |
| Einfach-Ansicht ohne Hilfe bedienbar (Testperson) | **nicht geprüft:** Die Aufgaben sind am 23.12.2026 verschickt, ein Ergebnis fehlt. Maxx schließt das Gate ohne diesen Punkt. Was die Testperson noch findet, wird eingeschoben. Die Abnahme mit fünf Einsteigern vor dem Release bleibt. |

*Stand 25.12.2026 (Phase 3, Gate geschlossen auf Entscheidung von Maxx):*

| Prüfpunkt | Stand |
| --- | --- |
| 10 000 Würfe | bestanden (24.12.2026): 13 abgelehnte Versuche, kein stiller oder zu lauter Klang ausgegeben |
| Gleiche Seeds, gleiche Patches | bestanden: ctest `sqn_dice_tests`, zweiter Lauf byte-gleich |
| Jeder Baustein mit Tooltip und Referenz-Wiedergabe | bestanden: ctest `sqn_science_pack_tests` |
| Live (VST3 und AU) | automatischer Testlauf ohne Fehler (25.12.2026, Stand `c3b1646`: 36 ok, 1 nicht gelaufen). Die Handtests hat Maxx **nicht durchgespielt**. |
| Logic (AU) | **nicht getestet**, zurückgestellt (Maxx, 25.12.2026). Einmalige Ausnahme von der Regel „Logic am Ende jeder Phase“; vor dem Release wird es nachgeholt. |

**Die Gates von Phase 2 und Phase 3 sind geschlossen (Maxx, 25.12.2026), Phase 4 beginnt.** **Seit 27.12.2026 ist der MCP-Server in `main` (Maxx: „jetzt gleich“), und der [Plan für Phase 5](PLAN-phase5.md) ist freigegeben.** Gilt für Apple Silicon, Windows bleibt zurückgestellt.

*Stand 29.12.2026 (Phase 4 abgeschlossen, Phase 5 läuft):* Der Inspector-Lauf ist wiederholt (27.12.2026, `SPEC-mcp-v0.1.md`, 13.17), ein Vorschlag der KI wurde in Live angenommen (27.12.2026), und `v0.3.0-beta.1` ist seit dem 28.12.2026 öffentlich. **Nicht getestet:** die drei übersprungenen Live-Zeilen (2.1, 3.4, 3.7) und alle Logic-Zeilen von Phase 3; sie werden nicht nachgeholt (Maxx, 27.12.2026, abweichend von der Tabelle oben). Die Marken- und Domain-Prüfung entfällt derzeit (27.12.2026).

**Fehlerklassen**

- **A (Release-Blocker):** Absturz, Hänger, Datenverlust (Patch lädt nicht), Lautstärkespitze über dem Limiter, Aussetzer im Audio.
- **B (vor Release beheben):** falsche Klangausgabe gegenüber der Referenz, Automation geht verloren, Oberfläche unbrauchbar auf einem System.
- **C (kann warten):** Schönheitsfehler, seltene Sonderfälle mit Umgehung.

**Weitere Tests**

- **Dauer- und Stresstest:** Zufällige Parameteränderungen, schneller Presetwechsel und viele Noten gleichzeitig über mehrere Stunden, mit Überwachung von Speicher und Aussetzern.
- **Hostverhalten:** Blockgrößen von 16 bis 4096, Samplerate 44,1 bis 192 kHz, Tempowechsel, Loop-Sprünge, Offline-Bounce, mehrere Instanzen im Projekt, Projekt speichern und in einer neuen DAW-Sitzung laden.
- **Installation:** Neue Installation, Update über eine ältere Version, Deinstallation, Plugin-Ordner mit Leerzeichen und Umlauten im Pfad, Rechner ohne Entwicklerwerkzeuge.
- **MCP-Konfliktfälle:** Instanz wird während einer Anfrage gelöscht, zwei Clients ändern gleichzeitig den Patch (Revisionsnummer lehnt den Zweiten ab), Server-Start bei belegtem Port.

**Testinfrastruktur.** CI baut und testet bei jedem Commit auf macOS, Windows und Linux. Nachts laufen längere Tests (Fuzzing, Messtests). Dauerläufe laufen nicht in der CI, sondern werden bei Bedarf gezielt lokal getestet. Fehlgeschlagene Läufe speichern Audio-Dateien und Patches als Anhang, damit sich jeder Fehler nachstellen lässt. Jede behobene Panne bekommt einen Test, der sie in Zukunft abfängt.

**Handtests nach und nach automatisieren (entschieden, Maxx, 25.12.2026).** Ziel ist, dass so gut wie alles automatisch prüfbar wird. Jede Zeile der Testprotokolle, die heute von Hand läuft, bekommt nach und nach eine automatische Prüfung. Neue Funktionen kommen möglichst ohne neue Handprüfung aus. Von Hand bleibt, was ein Urteil braucht: Klang, Aussehen und Verständlichkeit. Was noch nicht automatisch geht, steht mit Grund im Protokoll und gilt bis dahin als nicht getestet.

**Testfenster für Handtests (entschieden 20.12.2026, Phase 2).** Entwickler-Builds bekommen ein eigenes kleines Fenster, das immer vor dem Plugin bleibt. Es zeigt die Zeilen des Testprotokolls der laufenden Phase, je Zeile mit „ok“/„nok“ und einem Kommentarfeld, und schreibt die Ergebnisse direkt in die Protokolldatei zurück. Es ist ein eigenes Fenster und kein Overlay, weil ein Overlay genau die Oberfläche verdecken würde, die getestet wird. Grund: Beim Handtest in Live muss Maxx sonst ständig zwischen DAW und Editor wechseln. Das Fenster wird nur mit einem CMake-Schalter gebaut, der in CI-Artefakten und Releases aus ist, weil Testwerkzeug nicht ins ausgelieferte Plugin gehört.

**Definition of Done für jedes Feature:** Tests geschrieben und grün, Speicherformat und Migration geprüft, automatisierbar oder bewusst ausgenommen, Tooltip und Doku vorhanden, in mindestens einer Pflicht-DAW per Hand geprüft.

## Formate, Build, Lizenzen

Das Plugin erscheint als VST3 für Mac und Windows und zusätzlich als AU auf dem Mac. Der Mac-Build ist nur für Apple Silicon (arm64), Intel-Macs werden nicht unterstützt. Linux wird mitgebaut, damit der Code portabel bleibt, aber nicht getestet und nicht offiziell unterstützt. Ob eine Linux-Datei bereitgestellt wird, entscheiden wir zum Release (Empfehlung: nein, oder klar als ungetestet gekennzeichnet). Gebaut wird mit CMake, damit alle drei Plattformen aus demselben Projekt entstehen.

| Thema | Plan | Zu prüfen vor dem Release |
| --- | --- | --- |
| Formate | VST3 (alle Plattformen), AU (Mac) | CLAP als spätere Option |
| Build | CMake, JUCE, CI für drei Plattformen | Welche CI-Runner für Linux und Windows |
| JUCE-Lizenz | Dual lizenziert (Open Source mit Copyleft oder kommerziell mit Stufen) | Aktuelle Bedingungen und passende Stufe für den Verkauf |
| VST3-SDK | Steinberg-Lizenz des SDK | Aktuelle Lizenzbedingungen für die Veröffentlichung |
| Schriften | Gebündelt, fünf Schriften unter OFL | Lizenztext beilegen, OFL-Status prüfen |
| Mac | Code-Signing und Notarisierung | Apple-Entwicklerkonto (vorerst nicht vorhanden, Entscheidung 19.12.2026) |
| Windows | Code-Signing | Zertifikat |
| Installer | Beta: ZIP; ab Phase 5 je Plattform ein Installer (Maxx, 24.12.2026); die Mac-Beta hat seit 27.12.2026 ZIP und `.pkg` | Auswahl der Werkzeuge |
| Datenschutz | Keine Netzwerkanfragen nach außen, MCP nur lokal | Datenschutzhinweis für den MCP-Schalter |

## Phasen und Meilensteine

Das Projekt läuft in sechs Phasen, und jede endet an einem Gate, das sich hören oder messen lässt. Dauern nennen wir bewusst nicht, weil sie von deiner Zeit abhängen. Wir setzen sie, sobald Phase 0 den Aufwand gezeigt hat. Der detaillierte Plan für Phase 1 steht in `docs/PLAN-phase1.md`. Der Plan für Phase 2 steht in `docs/PLAN-phase2.md`, für Phase 3 in `docs/PLAN-phase3.md`, für Phase 5 in `docs/PLAN-phase5.md`.

**Empfehlung:** Nach Phase 2 gibt es einen ersten internen Beta-Build für eigene Tracks, denn nur echte Nutzung zeigt, ob Klang und Bedienung tragen. Entschieden: Die erste öffentliche Version enthält den MCP-Server. Phase 4 liegt deshalb vor dem Release, und der Release-Schnitt wird erst nach Phase 5 gezogen.

*Diagram: Sechs Phasen, jede endet an einem prüfbaren Gate (Roadmap · 6 Phasen mit je einem Gate)*

## Risiken und offene Punkte

Die größten Risiken sind der Aufwand für das Patch-Canvas und die Echtzeit-Performance der Formel-Engine. Beides lässt sich durch frühe Prototypen und Messungen entschärfen.

| Risiko | Auswirkung | Gegenmaßnahme |
| --- | --- | --- |
| Patch-Canvas ist sehr aufwändig | Verzögert die erste nutzbare Version | Einfache Slot-Ansicht zuerst, Canvas in Etappen, Graph-Datenstruktur von Anfang an |
| Formel-Engine zu langsam | Knackser, hohe CPU-Last | Bytecode mit SIMD, Control-Rate, frühe Benchmarks mit vielen Stimmen |
| Aliasing und Oversampling kosten CPU | Klangqualität gegen Last | Oversampling nur dort, wo nötig, eine Qualitätsstufe (Maxx, 24.12.2026) |
| 64 Pool-Regler reichen nicht | Konstanten ohne Automation | An echten Patches messen, Pool-Größe anhebbar |
| Würfel liefert unbrauchbare Sounds | Frust statt Inspiration | Regeln pro Instrumenttyp, Sicherheitsnetz, Seed und Verlauf |
| MCP-Bibliothek oder Client-Kompatibilität fehlt | Mehr Eigenbau | Zu Beginn prüfen, HTTP-Schicht auf JSON-RPC selbst bauen, Brücke für stdio-Clients |
| Lizenzfragen (JUCE, VST3, Schriften) | Hindert den Verkauf | Vor dem Release klären, Tabelle im Abschnitt Formate |
| Glow-Effekte bremsen bei HiDPI | Ruckelnde Oberfläche | Zwischenspeichern, Glow-Regler und Aus-Schalter |

**Zusätzliche Risiken aus dem technischen Review**

- **Umfang:** Acht große Ideen gleichzeitig. Ohne festen Schnitt wächst Phase 1 unbegrenzt. Gegenmaßnahme: Gate-Kriterien einhalten und Neues in die Phase danach schieben.
- **Formelsprache ohne Spezifikation:** Jede spätere Änderung bricht gespeicherte Patches. Gegenmaßnahme: Spezifikation und Sprachversion in Phase 0, Migration für alte Patches.
- **Dynamische Parameter in der DAW:** Namen und Automation sind hostabhängig. Gegenmaßnahme: stabile Zuordnung und Test in Phase 0.
- **Klangqualität gegenüber etablierten Synths:** Verzerrung und Oversampling müssen sich mit Referenzen messen lassen. Gegenmaßnahme: Vergleichstests in Phase 1.
- **Langzeitpflege:** Neue DAW- und Betriebssystemversionen verlangen laufend Anpassungen. Gegenmaßnahme: automatische Tests, CI und überschaubare Abhängigkeiten.

**Zusätzliche Risiken aus dem QA-Review**

- **Testhardware und -DAWs fehlen:** Nicht jedes System in der Host-Matrix ist vorhanden. Gegenmaßnahme: Matrix in Phase 0 mit der vorhandenen Hardware abgleichen, virtuelle Maschinen für saubere Windows-Installationen, frühe Beta-Tester für Logic und Cubase.
- **Fehler nur in fremden DAWs sichtbar:** Jeder Host liest die VST3-Schnittstelle etwas anders. Gegenmaßnahme: pluginval in der CI, Pflicht-DAWs je Release, kleine Beta-Gruppe vor der Veröffentlichung.
- **Klangtests werden zur Last:** Wenn jede Änderung viele Referenzen bricht, schalten Entwickler die Tests ab. Gegenmaßnahme: Toleranzen, ein Befehl zur bewussten Neu-Freigabe, Referenzen pro Baustein statt pro Preset.
- **Fehlerberichte ohne Netzwerk:** Der Synth sendet nichts, also kommen Absturzberichte nur von Hand. Gegenmaßnahme: ein „Diagnose speichern“-Knopf, den Nutzer an Berichte anhängen können (gebaut); eine lokale Logdatei kommt später.
- **Mehr Umfang durch Standalone und Effekte:** Gegenmaßnahme: Die App ist ein dünner Aufsatz auf dem Plugin, die Effekte sind auf drei begrenzt und kommen am Ende von Phase 2. Neues kommt nur hinein, wenn dafür etwas wegfällt.

**Offene Punkte**

- Ob 32 Stimmen auf beiden Rechnern laufen (Standard-Oversampling ist entschieden: 4-fach, eine Qualitätsstufe)
- Größe des Parameter-Pools
- Name und Marke: Sine Qua Non ist gewählt, die Prüfung von Markenregister, Domains und Plugin-Datenbanken entfällt derzeit (27.12.2026)
- Preismodell und Vertrieb
- Art der Preset-Bank zum Start (Anzahl entschieden 23.12.2026: 100 bis zum Release, davon 30 bis M3; **Stand 25.12.2026:** Alle 30 sind nach Gehör abgenommen, für die Beta fehlt nichts, seit dem 25.12.2026 liegen sie in der festen Bank `presets/factory`; **Stand 29.12.2026:** 99 Werks-Presets in `main`, die Programme 1 bis 34 sind fest, 40 vorausgewählte Kandidaten warten auf den Hörtest. Mehr als 127 sind erlaubt, die weiteren dann ohne DAW-Programm nur im Preset-Fenster von SQN (Maxx, 28.12.2026, noch nicht gebaut))

## Technisches Review: Entscheidungen

Das Review hat Lücken geschlossen (Formelsprache, Threading, Notenverlauf, Determinismus, MCP-Sicherheit). Alle Punkte sind entschieden:

1. **Formelsprache ohne Schleifen und ohne eigenen Zustand:** Entschieden, weil sie Echtzeit-Sicherheit garantiert. Der Preis ist, dass Nutzer Zustand nur über eingebaute Operatoren bekommen.
2. **Rechenbudget:** Der Wert (wie viele Stimmen bei welcher CPU-Last mindestens laufen) wird in Phase 0 aus Messungen auf M3 Pro und Windows-Notebook festgelegt. Er entscheidet, ob der Interpreter reicht oder ob wir optimieren. Entschieden am 19.12.2026 für den M3 Pro: 32 Stimmen des schwersten Referenz-Patches bei 48 kHz und 128 Samples unter 25 % eines Kerns. Gemessen mit dem Interpreter-Prototyp (Block-Auswertung, eigene Mathe, nach der Spec-Angleichung): 2,8 bis 4,2 %, also etwa 6-fache Reserve für Oversampling, ADAA und Effekte. Ein Shaper mit dem Standard 4-faches Oversampling plus ADAA kostete anfangs etwa 18 bis 20 % eines Kerns bei 32 Stimmen (Reserve nur etwa das 1,25-Fache). Nach der Optimierung des Oversamplers (Zustand in Registern, feste Koeffizienten, vektorisiertes ADAA, PR #19) sind es für Kick und Bass etwa 10 %, die Reserve gegen die 25 % liegt bei etwa dem 2,5-Fachen. 8-faches Oversampling plus ADAA kostet etwa 17 bis 19 % und passt damit ebenfalls ins Budget. Patches ohne Shaper (Pad) bleiben bei etwa 4 %. Weiteres Tempo würde erst die gleichzeitige Verarbeitung mehrerer Stimmen in der Engine bringen (optional, später). Das Windows-Notebook wird nicht gemessen (zurückgestellt, Entscheidung 19.12.2026: Fokus auf Apple Silicon); die Messung wird nachgeholt, sobald Windows wieder dran ist.
3. **Ein MCP-Server pro DAW-Prozess statt pro Instanz:** Entschieden.
4. **Release-Schnitt:** Die erste öffentliche Version enthält den MCP-Server (siehe Phasen).
5. **Parameter-Pool:** Wenn eine DAW Umbenennungen zur Laufzeit ignoriert, zeigt die Plugin-Oberfläche die Namen und die DAW `k1` bis `k64`. Entschieden.
6. **Stimmenregeln:** Limit 1 bis 32 (Standard 16), älteste Stimme weicht mit 2 ms Ausblendung, Poly, Mono und Legato, Pitch-Bend bis ±24 (Standard ±2). Entschieden.

**Entschieden im QA-Review**

- **Determinismus:** Exakt reproduzierbar: Zufall, Chaos-Bausteine und die Funktionen der eigenen Mathe-Bibliothek. Der Gesamtklang mit Toleranz (unter -100 dB).
- **Pflicht-DAWs:** Ableton Live und Logic Pro. Alles andere testen Beta-Tester.
- **Beta-Gruppe:** Ja, vor dem Release, mit Testern, die weitere DAWs und Systeme abdecken.
- **Fehlerberichte:** Nur lokal: „Diagnose speichern“ (Logdatei später), keine automatische Meldung.
- **Zielsysteme:** Aktuelle Betriebssysteme, auf dem Mac nur Apple Silicon. Mindestversionen in Phase 0.

**Ebenfalls entschieden:**

- **Linux:** Wird nur gebaut, nicht getestet.
- **Testrechner:** Ein Apple-Silicon-Mac (M3 Pro) und ein günstiges Windows-Notebook. Intel-Macs werden nicht unterstützt.
- **Das günstige Notebook ist ein Vorteil:** Es dient als Referenz für schwache Rechner. Das Rechenbudget wird auf dem M3 Pro und auf dem Notebook gemessen, und beide müssen es erfüllen.

**Entschieden im Produzenten-Review (alle Empfehlungen übernommen, Effekte siehe unten)** (siehe Abschnitt dazu)

- **Eingebaute Effekte:** Entschieden: wenige eigene Effekte im Synth (Delay, Hall, Chorus), in Plugin und Standalone nutzbar, siehe Abschnitt Effekte und Standalone-App. Verzerrung und Sättigung gibt es zusätzlich über den Shaper-Slot.
- **Unison in Version 1:** Empfehlung ja, weil Supersaw, Reese-Bass und Pads ohne Unison nicht tragen. Unison-Stimmen zählen im Rechenbudget mit.
- **Preset-Bank zum Start:** Empfehlung 100 gute Presets, die du als Produzent abnimmst. Zu wenige oder schwache Presets entscheiden über den Eindruck der ersten Version.
- **Pegel-Normalisierung:** Empfehlung ja, alle Presets liegen auf einem gemeinsamen Pegel.
- **Audio-Export per Drag-and-Drop** (Kick als WAV in den Sampler ziehen): Empfehlung nach Version 1.

**Entschieden im Sound-Review (alle Empfehlungen übernommen**)

- ~~**Qualitätsstufen:** Live, Standard und Hoch.~~ Ersetzt: eine Qualitätsstufe (Maxx, 24.12.2026, nach Blindvergleich).
- ~~**Render-Qualität:** Option beim Bounce.~~ Entfällt mit den Qualitätsstufen (Maxx, 24.12.2026).
- **Mono-Bass unter 120 Hz** für Unison, Chorus und Hall. Empfehlung ja.
- **Pegelziele:** −18 LUFS, Limiter-Ceiling -1 dBFS ohne Vorausschau. Der frühere Vorschlag (Spitze −6 dBFS, Kicks −3 dBFS) ist ersetzt (Phase 1, bestätigt Maxx, 24.12.2026).
- **Hall als eigene Entwicklung** statt des JUCE-Standardhalls. Empfehlung ja, mit dem Standardhall nur im Prototyp.

**Entschieden im Einsteiger-Review (alle Empfehlungen übernommen, das Lizenzmodell folgt mit dem Preismodell**)

- **Einfach und Experte:** Zwei Ansichten, Einfach als Standard. Empfehlung ja.
- **Sprachen:** Englisch und Deutsch in Version 1, alle Texte in Sprachdateien. Empfehlung ja.
- **Usability-Test:** Mindestens fünf Einsteiger vor dem Release. Empfehlung ja.
- **Presets in der DAW-Auswahl:** Sichtbar als Programme (VST3) und Werks-Presets (AU). Empfehlung ja.
- **Lizenzmodell:** Offline-Lizenzdatei oder kein Kopierschutz, abhängig vom Preismodell. Entscheidung, sobald das Preismodell feststeht.

## Mathematik: Review des Mathematikers

Die mathematische Grundidee trägt: Alle zehn Vorlagen-Formeln lassen sich mit der geplanten Sprache ausdrücken. Dieses Review fand aber fünfzehn Stellen (zehn in den Vorlagen-Formeln, fünf in bestehenden Plan-Abschnitten), an denen eine Formel auf dem Papier stimmt und im Rechner trotzdem falsche Werte, Knackser oder Abstürze liefert (Division durch null, Rundungsfehler, unterabgetastete Kurven). Sie müssen vor der Freigabe der Sprach-Spezifikation in Phase 0 festgelegt werden, weil sie sich später nur mit Migration ändern lassen. Dazu kommen vierzehn zusätzliche Formeln, die für EDM den größten Nutzen haben.

**Befunde in den zehn Vorlagen-Formeln**

| Nr. | Formel | Stolperstein im Rechner | Regel für die Sprache |
| --- | --- | --- | --- |
| 1 | Herzschlag (Gauß) | Die Wiederholung über den Nachkommaanteil schneidet Glöckchen am Periodenrand ab und erzeugt dort einen Sprung. | Periodische Kurven rechnen mit dem Kreisabstand d = (x − c) − round(x − c), dann gibt es keinen Sprung. |
| 2 | Wassertropfen (Minnaert) | Die Formel liefert nur eine Frequenz, keine Welle. Eine Luftblase in Wasser klingt bei etwa 3,26 Hz geteilt durch den Radius in Metern. | Der Baustein hat den Radius als Zeitverlauf und läuft als Pitch-Kurve. Die Phase wird daraus integriert. |
| 3 | Sirene (Kosinus) | Springt r von 1/2 auf 1 auf 2, springt der Kosinus mitten in der Schwingung. Das ergibt einen Knackser. | Frequenzwechsel laufen über eine aufintegrierte Phase, nie über ein geändertes r direkt im Kosinus. |
| 4 | Arpeggio (arcsin(sin)) | sin kann durch Rundung knapp über 1 liegen, und arcsin(1,0000001) ist keine Zahl (NaN). Die Stufen kommen außerdem als 0,9999999 statt 1 heraus. | arcsin und arccos klemmen ihr Argument auf −1 bis 1. Stufen werden gerundet, nicht abgeschnitten. Dazu kommt ein eingebautes tri() ohne Trigonometrie. |
| 5 | Achterbahn (stückweise) | scale() bekommt negative Indizes wie −7. In C++ runden / und % zur Null hin, nicht nach unten. Dann stimmt die Oktave nicht. | Skalenindizes nutzen Rundung nach unten (floor-Division und floor-Rest). Der Sprung am Zyklusende ist Teil der Vorlage. |
| 6 | Klavier (2^((n−49)/12)) | Die Formel stimmt. Wiederholtes Multiplizieren mit 2^(1/12) häufte Rundungsfehler an. | Eingebautes mtof() rechnet direkt mit exp2. A4 ist einstellbar. |
| 7 | Distortion tanh(k·sin)/tanh(k) | Bei k nahe 0 wird daraus 0/0. Bei k = 27 ist die Kurve fast ein Rechteck, und Oversampling allein bekämpft das Aliasing bei hohen Tönen nicht ausreichend. | Unter k = 0,001 wird linear gerechnet, k ist nach oben begrenzt. Zusätzlich kommt ADAA (siehe Regeln). |
| 8 | 1/x-Sinus | Die höchste Momentanfrequenz liegt bei etwa 530 Perioden pro Einheit. Bei x in Beats und 140 BPM sind das rund 1.240 Hz. Eine Control-Rate von 1 bis 2 kHz tastet das zu grob ab. | Jeder Baustein nennt seine höchste Frequenz. Reicht die Rate des Slots nicht, warnt der Prüfer oder hebt den Slot auf Audio-Rate. |
| 9 | Gravitationswelle (Chirp) | (t\_c − t) hoch −3/8 wird bei t\_c unendlich. | Der Abstand wird nach unten begrenzt. Die Phase hat eine geschlossene Lösung (proportional zu −(t\_c − t) hoch 5/8) und braucht keinen Integrator. |
| 10 | Final Boss | Die Vorlage nennt nur den Herzschlag-Teil, die Beschreibung meint Herzschlag plus Verzerrung. Beats und Sekunden laufen auf verschiedenen Zeitskalen. | Festgelegt: Der Herzschlag steuert Lautstärke und Drive eines verzerrten Oszillators. Beats und Sekunden sind getrennte Eingänge. |

**Regeln für die Formelsprache** (in die Sprach-Spezifikation aufnehmen)

- **Totale Funktionen:** Jede eingebaute Funktion liefert für jede Eingabe eine endliche Zahl. Division durch einen Wert mit Betrag unter 1e-9 rechnet mit ±1e-9. log rechnet mit mindestens 1e-30, sqrt mit mindestens 0, pow mit dem Betrag der Basis. arcsin und arccos klemmen ihr Argument auf −1 bis 1. Kommt trotzdem NaN oder unendlich heraus, wird der Wert zu 0 und der Slot zeigt „Formel liefert ungültige Werte“.
- **Rest mit Rundung nach unten:** mod(x, y) = x − y·floor(x/y), das Ergebnis liegt immer von 0 bis y. Das gilt auch für negative x. Dasselbe gilt für Skalenindizes.
- **Phase in Umdrehungen:** Die Phase läuft von 0 bis 1 in doppelter Genauigkeit und wird nach jedem Sample reduziert. Frequenzmodulation integriert, Phasenmodulation addiert.
- **Geschlossene Phase:** Kurven mit bekannter Stammfunktion liefern die Phase direkt (Pitch-Drop, Log-Sweep, Chirp, siehe Formeltabelle). Das spart den Integrator, vermeidet Drift und bleibt beim Springen auf eine beliebige Zeit exakt (Offline-Render, Loop).
- **Integratoren:** Der Operator ∫ startet bei jeder Note bei 0 und hat eine Obergrenze. Ein Gleichanteil im Eingang lässt ihn sonst ohne Ende wachsen.
- **Höchste Frequenz deklarieren:** Jeder Baustein nennt seine höchste Momentanfrequenz und, bei Verzerrern, den Grad der Nichtlinearität. Der Prüfer vergleicht das mit der Rate des Slots (Befund 8).
- **Anti-Aliasing für Verzerrer:** Zusätzlich zum Oversampling kommt ADAA (Antiderivative Anti-Aliasing). Das Verfahren dämpft das Aliasing von tanh, Clip und Wavefolder rechnerisch über die Stammfunktion der Kennlinie (bei tanh ist das ln(cosh)). Es kostet pro Sample etwa das Doppelte statt das 4- bis 8-Fache. Bei winzigen Sample-Unterschieden fällt es auf die normale Kennlinie zurück.
- **Denormale Zahlen:** Im Audio-Thread werden winzige Zahlen auf 0 gesetzt (flush-to-zero, auch auf Apple Silicon). Exponentielle Ausklänge landen sonst bei Werten, die 10- bis 100-mal langsamer zu rechnen sind.
- **Eigene Mathe-Bibliothek (Empfehlung):** sin, cos, exp, log, pow, tanh und arcsin werden aus Polynomen nur mit +, −, ×, ÷ selbst geschrieben. Die Standardbibliotheken von macOS, Windows und Linux liefern in den letzten Stellen leicht verschiedene Ergebnisse. Mit eigenen Funktionen liefern die Bausteine auf Mac und PC dieselben Werte, derselbe Patch klingt praktisch gleich (Abweichung unter -100 dB), und die Funktionen lassen sich mit SIMD rechnen. Die Genauigkeit (etwa relativ 1e-7) wird dokumentiert und gegen eine hochgenaue Referenz getestet.
- **Zeiteingaben:** `beat` bleibt in doppelter Genauigkeit. Zusätzlich kommen `beat_frac` (Nachkommaanteil des Beats) und `bar` (Position im Takt, 0 bis 4). Ein Float verliert nach einigen Minuten Songzeit die Genauigkeit für schnelle Modulationen.

**Einheiten je Rolle** (füllt die Zeile „Einheiten“ der Sprach-Spezifikation)

| Rolle | Eingang | Ausgang |
| --- | --- | --- |
| Osc | Phase in Umdrehungen, 0 bis 1 | −1 bis 1 |
| Pitch | Halbtöne relativ zur Note, Hz nur über mtof() | Halbtöne |
| Amp | — | linear 0 bis 1, db() als Hilfe |
| Filter | — | Cutoff als Notennummer (69 = 440 Hz), also logarithmisch |
| Shaper | −1 bis 1 | −1 bis 1 |
| Gate | — | 0 oder 1, Schwelle 0,5 mit Hysterese gegen Flackern |
| Note-Index | — | ganze Zahl (Skalenstufe) |

**Korrekturen an bestehenden Plan-Stellen**

- **Morph-Crossfade:** Der Plan verlangt Equal-Power und zugleich einen Phasenabgleich. Das passt nicht zusammen. Nach dem Abgleich sind beide Signale ähnlich, und Equal-Power hebt sie in der Mitte um bis zu 3 dB an. Korrektur: Bei gleichem Baustein-Typ nach Phasenabgleich wird linear überblendet, bei verschiedenen Formeln mit Equal-Power. Das Umschalten durch den Nutzer kommt später (Maxx, 24.12.2026: noch nicht gebaut).
- **Pegel bei Unison:** Die Korrektur 1/√N gilt nur für zufällige Startphasen. Bei Phase-Reset (Kicks, Percussion) addieren sich die Stimmen gleichphasig. Dort gilt 1/N, der Limiter bleibt nur das Sicherheitsnetz.
- **Quantisierer:** Er rechnet in Halbtönen, nicht in Hz, und Glide ist eine exponentielle Annäherung in Halbtönen. Ein kleiner Totbereich (etwa 0,1 Halbton) verhindert Flattern, wenn eine Kurve genau zwischen zwei Skalentönen liegt. Die Stärke s wirkt als y = x + s·(q(x) − x). Die Skalenperiode ist ein Parameter (12 Halbtöne, später andere Stimmungen).
- **Chaos-Bausteine:** Lorenz und logistische Abbildung rechnen nur mit +, −, × in doppelter Genauigkeit und ohne Bibliotheksfunktionen. Nur so liefern sie auf jedem System dieselbe Folge. Lorenz läuft mit festem Zeitschritt (Runge-Kutta 4), die Geschwindigkeit ändert nur, wie oft pro Sekunde gerechnet wird, und das Ergebnis wird interpoliert. Die Ausgabe wird mit festen Konstanten auf −1 bis 1 gebracht (x etwa ±20, z etwa 0 bis 50). Bei der logistischen Abbildung ist r auf 3,57 bis 4 begrenzt, und der Wert bleibt zwischen 1e-6 und 1 − 1e-6, sonst bleibt er an 0 oder 1 hängen oder fällt in einen kurzen Zyklus.
- **Feedback (später):** Eine Rückkopplung bekommt einen Begrenzer wie tanh in der Schleife und eine Verstärkung unter 1. Die Stabilität wird als Test mit zufälligen Einstellungen geprüft.

**Zusätzliche Formeln für das Science-Pack**

Sortiert nach Rolle. „Muss“ gehört in Phase 1, „Soll“ in das Science-Pack (Phase 3), „Kann“ später. φ steht hier für den Goldenen Schnitt, die Phase heißt ph.

| Baustein | Formel | Rolle | Wofür | Stufe |
| --- | --- | --- | --- | --- |
| Pitch-Drop | f(t) = f\_end + (f\_start − f\_end)·e^(−t/τ), Phase = f\_end·t + (f\_start − f\_end)·τ·(1 − e^(−t/τ)) | Pitch | Kick, Tom. Die Standardkurve fast jedes Kicks, mit geschlossener Phase. | Muss |
| Pump | gain = 1 − d·e^(−beat\_frac/τ) | Amp | Sidechain-Pumpen im Takt, ohne Sidechain-Eingang | Muss |
| Euklidischer Rhythmus | hit(i) = floor((i+1)·k/n) − floor(i·k/n), i = Schritt, k Schläge auf n Schritte | Gate | Hi-Hats, Percussion, Polyrhythmen ohne Schleife. Das Muster ist eine Drehung des klassischen Euklid-Rhythmus. | Muss |
| Wavefolder | y = sin(2π·k·x) oder tri(k·x), x von −1 bis 1 | Shaper | Bass und Lead mit FM-artigem Klang. ADAA ist hier Pflicht. | Muss |
| Bandbegrenzte Reihe | Sägezahn = (2/π)·Σ (−1)^(n+1)·σ\_n·sin(2π·n·ph)/n, Rechteck = (4/π)·Σ σ\_n·sin(2π·n·ph)/n (n ungerade), N = floor(0,45·sr/f), σ\_n = Lanczos-Faktor | Osc | Alias-freie Grundwellen für hohe Noten. Lanczos dämpft den 9-%-Überschwinger (Gibbs). Bei N über 64 wechselt der Baustein auf Wavetable. Stand 23.12.2026 (Maxx, L11 und L12): Tabellen immer, Obergrenze 20 kHz, Lanczos-Dämpfung nur im obersten Viertel, am 24.12.2026 nach Gehör bestätigt (`SPEC-formelsprache-v2.0.md`, Abschnitt 5). | Muss |
| Log-Sweep | f(t) = f0·r^(t/T) mit r = f1/f0, Phase = f0·T/ln(r)·(r^(t/T) − 1) | Pitch | Riser, Downlifter, Laser. Gleichmäßig im Ton, nicht in Hz. Bei r = 1 gilt Phase = f0·t. | Soll |
| 2-Operator-FM | y = sin(2π·(ph + I·sin(2π·r·ph))), I = Index, r = Verhältnis | Osc | Ganze r klingen harmonisch (Bass, E-Piano), krumme r metallisch (Glocke). Eine Hüllkurve auf I formt den Anschlag. | Soll |
| Modale Resonatoren | y = Σ A\_k·e^(−t/τ\_k)·sin(2π·f·ρ\_k·t). Membran: ρ = 1; 1,59; 2,14; 2,30; 2,65; 2,92. Stab: ρ = 1; 2,76; 5,40; 8,93. | Osc | Toms, Snare-Körper, Marimba, Glocken | Soll |
| Chebyshev-Shaper | y = Σ a\_n·T\_n(x), T\_(n+1) = 2x·T\_n − T\_(n−1), Grad bis 16 | Shaper | Mit Sinus-Eingang erzeugt T\_n genau die n-te Harmonische. Man mischt Obertöne einzeln, das Aliasing ist berechenbar (höchste Harmonische = Grad mal f). | Soll |
| Goldener-Schnitt-Melodie | idx(i) = floor(frac(i·φ)·N) | Note-Index | Deckt N Stufen gleichmäßig ab und wiederholt sich nie exakt | Soll |
| 808-Hi-Hat | Summe von sechs Rechtecken bei etwa 205, 304, 370, 523, 540 und 800 Hz (häufig genannte Näherungswerte), Hochpass, Auskling e^(−t/τ) | Osc | Metallische Hi-Hats und Becken | Soll |
| Doppler-Vorbeifahrt | f(t) = f0 / (1 + (v/c)·v·t / √(d² + (v·t)²)), Amplitude = d / √(d² + (v·t)²), c = 343 m/s, t = 0 am nächsten Punkt | Pitch, Amp | Vorbeifahrt-Effekte, Übergänge | Kann |
| Shepard-Riser | Σ w\_k·sin(2π·ph\_k), f\_k = f0·2^(k + t/T), w\_k = Gauß über der Oktavachse, 8 bis 10 Teiltöne | Osc | Endlos steigender Build-up. Jeder Teilton nutzt die Phase des Log-Sweeps. | Kann |
| Karplus-Strong | y\[n\] = x\[n\] + g·(y\[n−L\] + y\[n−L−1\])/2, L = sr/f, g unter 1 | Osc | Gezupfte Saiten und Plucks. Ein Allpass für Bruchteile von L stimmt den Ton genau. | Kann |

**Weitere Bausteine mit besonderen Regeln**

- **Primzahlen:** Sie brauchen Schleifen und kommen als feste Tabelle der ersten 64 Primzahlen.
- **Collatz:** Eingebauter Operator mit höchstens 64 Schritten, der die Länge der Folge liefert.
- **Fibonacci:** F(n) = round(φ^n/√5) ist bis n = 70 in doppelter Genauigkeit exakt. Für Melodien wird F(n) modulo Länge der Skala genommen.
- **Weierstraß-Funktion:** Σ a^n·cos(π·b^n·x) mit 0 < a < 1 und b ungerade, echt nirgends differenzierbar ab a·b > 1 + 3π/2. Für Audio zählt die Teilzahl N: b^N mal die Grundfrequenz bleibt unter der halben Samplerate, N höchstens 12.
- **Rössler statt Lorenz:** Der Rössler-Attraktor ist glatter und eignet sich besser als Audio-Modulator. Er bekommt dieselben Regeln wie Lorenz. *(Stand 23.12.2026, Maxx: Für Phase 3 ist Lorenz entschieden, `PLAN-phase3.md`, Frage 1. Rössler gehört nicht zu Sprachversion 2.)*

**Mathe-Tests** (Ergänzung zur Teststrategie)

- **Totalität:** Ein Zufallstest ruft jede eingebaute Funktion mit ±1e30, ±1e-30, 0, NaN und unendlich auf. Das Ergebnis muss immer eine endliche Zahl sein.
- **Eigenschaften:** mod liegt immer von 0 bis y. Der Quantisierer ist wiederholbar (q(q(x)) = q(x)), monoton, und es gilt q(x + 12) = q(x) + 12. tri() bleibt von −1 bis 1 und weicht von arcsin(sin) um höchstens 1e-6 ab. Die Crossfades haben an den Enden exakt 0 und 1.
- **Unabhängige Referenz:** Jede eingebaute Funktion wird in Python mit hoher Genauigkeit (mpmath) nachgebaut. Der Test vergleicht die C++-Funktion damit. Das ist dein Sicherheitsnetz, weil du die Mathematik nicht selbst nachrechnest.
- **Geschlossene Phase:** Sie wird gegen eine numerische Integration geprüft. Nach 10 Sekunden darf die Abweichung unter 1e-6 Umdrehungen liegen.
- **Chaos:** Die ersten 10.000 Werte von Lorenz und logistischer Abbildung sind auf Mac und Windows bitgleich.
- **Aliasing:** Gemessen und entschieden am 19.12.2026: Standard ist 4-faches Oversampling mit ADAA. Ein 5-kHz-Sinus durch tanh erreicht damit bei k = 27 (Extremfall) −57 dB Alias-Anteile gegenüber dem Grundton und verfehlt das Ziel von −60 dB knapp, bei k = 10 −80 dB. 8-faches Oversampling erreicht bei k = 27 −80 dB. Eine wählbare Qualitätsstufe dafür gibt es nicht (Maxx, 24.12.2026), SQN nimmt im Extremfall −57 dB in Kauf.
- **Bandbreiten-Prüfung:** Ein Testfall mit dem 1/x-Sinus auf einem Control-Rate-Slot muss die Warnung auslösen.

**Entschieden:** Die vier Empfehlungen aus diesem Review sind übernommen.

1. Eigene Mathe-Bibliothek für bitgleiche Funktionswerte und praktisch gleichen Klang auf Mac und PC (Aufwand grob 1 bis 2 Wochen in Phase 0 oder 1).
2. Phase in Umdrehungen von 0 bis 1.
3. ADAA zusätzlich zum Oversampling für tanh, Clip und Wavefolder (ab Phase 1).
4. Die Stufen Muss, Soll und Kann aus der Formeltabelle.

## Plugin-Host: Review des Host-Experten

Der Host-Experte hat den Plan gegen das übliche Verhalten von Ableton Live, Logic Pro und der Standalone-App geprüft. Ergebnis: vierzehn Befunde, die wichtigsten stehen oben. Nichts davon wurde auf einem Rechner ausprobiert. Die Befunde beruhen auf bekanntem Host-Verhalten, und alles, was sich je nach Version unterscheidet, wird in Phase 0 gemessen.

### Befunde und Regeln

| Thema | Befund | Regel |
| --- | --- | --- |
| Kennungen | Ändert sich später die VST3-Klassen-ID, der AU-Code oder eine Parameter-ID, finden Hosts alte Projekte nicht mehr oder die Automation läuft ins Leere. | Alle Kennungen werden vor der ersten Beta festgelegt und nie geändert. Parameter-IDs sind feste Texte (k1 bis k64, m1 bis m8, usw.) mit Versionshinweis, werden nie umsortiert und nie wiederverwendet. |
| Zustand laden | Hosts rufen das Laden des Zustands zu beliebiger Zeit auf, auch vor dem ersten Audioblock und beim Wechsel von Presets. Kompiliert das Plugin die Formeln erst im Hintergrund, rendert ein Offline-Bounce direkt nach dem Laden Stille. | Beim Laden werden die Formeln synchron kompiliert (Patches sind klein), bevor der erste Block gerechnet wird. Das Laden nutzt denselben atomaren Wechsel wie jede Patch-Änderung. Das Plugin meldet mindestens ein Programm, weil manche Hosts bei null Programmen Probleme machen. |
| Transport steht | Steht der Host-Transport, bleibt die Songposition stehen. Spielst du dann Noten, wäre beat eingefroren und alle Pump- und Rhythmus-Formeln klängen starr. | Bei stehendem Transport läuft ein interner Beat-Zähler mit dem letzten bekannten Tempo (sonst 120 BPM) weiter. Beim Start des Transports rastet er auf die Host-Position ein. Die Standalone-App nutzt denselben Beat-Zähler. Live-Test (19.12.2026): Noten klingen bei stehendem Transport, Tempo und Taktart sind vorhanden. Live und Logic melden „Aufnahme läuft“ nie an das Plugin (immer aus), also darf SQN sich darauf nicht verlassen. |
| Latenz | Oversampling mit linearer Phase erzeugt Latenz. Ändert sich die gemeldete Latenz zur Laufzeit, unterbrechen manche Hosts das Audio. Ein Limiter mit Vorausschau meldet ebenfalls Latenz. | Der Synth meldet Latenz 0: Oversampling mit minimaler Phase, Limiter ohne Vorausschau oder mit fester, einmal gemeldeter Latenz. Es gibt nur eine Qualitätsstufe (Maxx, 24.12.2026). |
| Scan und MCP-Server | Hosts erzeugen beim Scannen Instanzen, ohne sie je zu benutzen. Würde dabei der MCP-Server starten, öffnet jeder Scan einen Port. Manche Hosts (zum Beispiel Bitwig) lassen Plugins in eigenen Prozessen laufen, dann gäbe es mehrere Server. | Der Server startet nur, wenn der MCP-Schalter an ist (Standard: aus), und nicht in der Konstruktor-Phase. Der Port wird dynamisch vergeben und in der Instanzliste eingetragen, mit Sperrdatei gegen Doppelbelegung. *(Stand 23.12.2026, Maxx, O6: fester Wunschport 47800, bei Belegung der nächste freie.)* Der Start des Plugins bleibt schnell, ohne schwere statische Initialisierung. |
| Parameterliste | Die Zahl der Parameter ist hoch (64 Pool-Regler, 8 Macros, XY, feste Regler, Effekte). Hosts zeigen lange Listen unterschiedlich, und manche haben Grenzen oder kürzen Namen. | Reihenfolge nach Wichtigkeit: Macros, XY-Pad, Effekte, feste Regler, dann der Pool. Parameternamen kurz und mit eindeutigem Anfang. Live (während der Phase) und Logic (am Ende der Phase) werden in Phase 0 mit der vollen Liste getestet. **Ergebnis Live (19.12.2026, 79 Parameter):** Reihenfolge, Namen, Umbenennen zur Laufzeit und Automation (auch nach Umbenennen und Neuladen) funktionieren. Aber Live zeigt die Parameter nicht automatisch: Jeder erscheint im Gerätefeld und in der Automations-Auswahl erst, nachdem er im Plugin-Fenster bei eingeschaltetem „Konfigurieren“ bewegt wurde. Die wichtigsten Regler müssen darum in SQNs eigenem Fenster bedienbar sein, und die Anleitung erklärt „Konfigurieren“. Ob weniger gemeldete Parameter daran etwas ändern, ist nicht gemessen. |
| Änderungen als Gesten | Ändert die Oberfläche, der Würfel oder ein MCP-Befehl einen Regler, muss der Host das als Geste erfahren, sonst nimmt Live keine Automation auf. Würfelt der Würfel 64 Regler auf einmal, entstehen sonst 64 Automationsereignisse. | Jede Änderung von innen läuft mit Beginn und Ende einer Geste. Der Würfel und MCP-Befehle schreiben nur dann Automation, wenn der Host sie aufnimmt. Das Dauer-Melden an den Host ist auf wenige Aufrufe pro Sekunde begrenzt. |
| Schwanz und Leerlauf | Die Länge des Ausklangs hängt von Hall, Delay-Rückkopplung und der Amp-Formel ab, und die ist beliebig. Meldet das Plugin zu wenig, schneidet ein Bounce den Schwanz ab. Meldet es zu viel, rechnet es endlos. | Die Schwanzlänge wird aus den aktuellen Effekt-Einstellungen berechnet (bis der Pegel unter minus 80 dB fällt), mit einer Obergrenze von zehn Sekunden. Ohne Stimmen und ohne Schwanz rechnet das Plugin nichts und meldet Stille, damit die CPU-Anzeige im Leerlauf bei null liegt. |
| Offline-Bounce | Beim Bounce rechnet der Host schneller als in Echtzeit und mit anderen Blockgrößen. Eine „bessere Qualität“ nur im Bounce widerspricht der Regel, dass Echtzeit und Offline gleich klingen. | Keine eigene Offline-Qualität. Blockgrößen von 1 Sample bis über 8192 Samples und Blöcke mit null Samples werden vertragen. Der Samplerate-Wechsel nach dem Start baut alles außerhalb des Audio-Threads neu auf. |
| Tastatur und Formeleingabe | Live und Logic fangen Tasten für eigene Zwecke ab (Leertaste, Buchstaben als Klaviatur, Befehle). Auf der deutschen Tastatur ist ^ eine Tottaste, und eckige und geschweifte Klammern brauchen AltGr, das Hosts als Strg+Alt behandeln können. | Die Formelsprache braucht nur Zeichen ohne Sondertasten: Potenz gibt es als pow(x, y) und als ^, Klammern sind nur runde. Zahlen haben immer einen Punkt, unabhängig von der Spracheinstellung. Kopieren, Einfügen und Rückgängig gibt es zusätzlich im Rechtsklick-Menü, falls der Host die Tasten abfängt. Phase 0 testet das Tippen einer langen Formel in Live, am Ende der Phase auch in Logic. **Ergebnis Live (19.12.2026):** Eine lange Formel mit `^ ( ) .` auf der deutschen Tastatur kommt richtig an, auch mit eingeschalteter Computer-Tastatur-Klaviatur von Live. Leertaste und Buchstaben werden nicht abgefangen, Rechtsklick-Menü und Cmd+C/V/Z/A funktionieren. |
| Fenster und Zeichnen | Hosts öffnen und schließen das Fenster oft, Windows-Hosts haben pro Monitor eine andere Skalierung, und OpenGL-Zeichnen kollidiert in manchen Hosts mit mehreren Fenstern. Das billige Windows-Notebook rechnet vermutlich ohne Grafikbeschleunigung. | Der Prozessor arbeitet vollständig ohne Fenster, der Zustand der Oberfläche liegt im Prozessor. Kein OpenGL im Plugin, zuerst wird mit dem Software-Zeichner gemessen (die Render-Probe aus „Qualität“). Die Fenstergröße und das Seitenverhältnis sind frei; die Größe gilt für alle Instanzen gemeinsam (Maxx, 24.12.2026: so ist es gebaut). Render-Probe M3 Pro (19.12.2026): Auf dem Mac hält der Standardzeichner (CoreGraphics) 60 Bilder pro Sekunde, JUCEs Software-Zeichner bei großem Fenster mit 150 und 200 Prozent nicht. Für das Windows-Notebook muss das noch gemessen werden. |
| MIDI | VST3 und AU transportieren Controller unterschiedlich. Hosts schicken Alle-Noten-aus und Controller-Reset, und einige setzen den Pitch-Bend-Bereich per RPN. | Pitch-Bend, Modrad, Sustain (CC 64), Alle-Noten-aus (CC 123) und Controller-Reset (CC 121) werden in jedem Host getestet. Der RPN für den Bend-Bereich wird angenommen und setzt die Plugin-Einstellung. MPE bleibt später. |
| Mac-Architekturen | Der Mac-Build ist nur für Apple Silicon (arm64). Intel-Macs werden nicht unterstützt. | Nur arm64, kein Universal Binary. Das Plugin lädt nur in nativen Apple-Silicon-Hosts, Live und Logic laufen dort nativ. Die Voraussetzung steht in den Systemanforderungen und im Schnellstart. |
| VST3 oder AU | Auf dem Mac erscheint das Plugin doppelt. Ein mit VST3 gespeichertes Projekt lädt nicht über AU. | Beide Formate speichern denselben Zustand. Empfehlung im Schnellstart: Live nutzt VST3, Logic nutzt AU, und man wechselt im Projekt nicht. |
| Logic und Signierung | Logic prüft AUs mit auval und merkt sich das Ergebnis. Auf Apple Silicon lädt kein Code ohne mindestens eine Ad-hoc-Signatur. | auval läuft in der CI und lokal vor jedem Test. Auch Entwicklungs-Builds werden ad-hoc signiert. Der AU-Typ ist Instrument, Ausgang nur Stereo, ohne Eingang. **Befund 19.12.2026:** JUCE 9.0.7 schreibt nach der Ad-hoc-Signatur des Linkers noch Dateien ins Bundle, dadurch war die Signatur ungültig, und Live lehnte das VST3 als „kein Plugin“ ab. Behoben durch erneutes Signieren am Ende des Builds (PR #17). Die echte Signierung und Notarisierung muss deshalb ebenfalls erst laufen, wenn das Bundle komplett ist. |

### Host-Testliste

Diese Liste läuft in Phase 0 mit dem Prototyp und danach vor jedem Release. Während einer Phase testen wir nur in Live, Logic kommt am Ende jeder Phase dazu, bevor das Gate als bestanden gilt. Hosts: Live auf dem M3 (VST3 und AU), Logic Pro auf dem M3 (AU), Live auf dem Windows-Notebook (VST3), Standalone auf beiden Rechnern.

- **Scan und Start:** Das Plugin erscheint, lädt schnell und öffnet beim Scan keinen Port.
- **Speichern und Laden:** Projekt speichern, schließen, öffnen. Klang ist gleich, auch bei einem Bounce direkt nach dem Öffnen.
- **Automation:** Regler aufnehmen und abspielen. Würfel und Macros als Gesten. Eine Konstante umbenennen und löschen.
- **Bounce:** Echtzeit gegen Offline vergleichen, mit Hall-Schwanz und Wechsel der Blockgröße.
- **Transport:** Start, Stopp, Sprung, Loop, Tempo-Änderung. Noten bei stehendem Transport.
- **Tippen:** Lange Formel mit Leerzeichen, Klammern und Punkt in Live (Logic am Ende der Phase). Kopieren und Einfügen.
- **Fenster:** Öffnen, Schließen, Größe ändern, Monitor wechseln, zwei Instanzen gleichzeitig.
- **MIDI:** Pitch-Bend, Modrad, Sustain, Alle-Noten-aus, Legato und Mono.
- **Validatoren:** pluginval, VST3-Validator und auval ohne Fehler.
- **Standalone:** Gerätewechsel im Betrieb, Start ohne Audiogerät.

### Zu entscheiden

1. **Kennungen jetzt festlegen** (entschieden). Vorschlag: AU-Hersteller-Code „Klrw“, AU-Plugin-Code „Sqn1“, dazu eine feste VST3-Klassen-ID, die einmal erzeugt wird. Vor der Beta wird geprüft, ob die Codes schon vergeben sind. *(Entscheidung 27.12.2026: Die Prüfung entfällt für die Beta, die Codes bleiben fest.)*
2. **Interner Beat-Zähler bei stehendem Transport** (entschieden).
3. **Latenz fest bei null** (entschieden, mit Oversampling in minimaler Phase). Der Preis ist ein leicht anderer Phasengang, der bei einem Synth kaum zählt.
4. **Formelsprache nur mit runden Klammern, Potenz als pow() und ^** (entschieden).

## Bedienung und Oberfläche: Review des UI/UX-Designers

Der UI/UX-Designer hat die Abschnitte zu Canvas, Formeleditor, Themes, Macros und der Einfach-Ansicht gegen die Regeln aus den anderen Reviews gelegt. Ergebnis: sechzehn Befunde. Die meisten sind Lücken zwischen zwei Abschnitten, die einzeln stimmig sind, aber zusammen eine Bedienfrage offen lassen. Es wurde kein Prototyp gebaut. Die Regeln werden an den ersten klickbaren Entwürfen geprüft.

### Befunde und Regeln

| Thema | Befund | Regel |
| --- | --- | --- |
| Canvas und feste Slots | Das Canvas verspricht freies Ziehen von Knoten, die Engine kennt aber acht Slots mit festen Rollen und nur Verbindungen nach vorn. Ohne klare Regel wirkt das Canvas freier, als es ist, und Nutzer suchen den Fehler bei sich. | Das Canvas zeigt die Slots von links nach rechts in der Reihenfolge ihrer Nummer. Knoten lassen sich frei verschieben, die Reihenfolge bleibt aber an der Nummer sichtbar. Rückwärts-Ports sind ausgegraut, ein Kabel nach hinten ist unmöglich, und ein Hinweis nennt den Grund. |
| Konstanten an drei Stellen | Eine Konstante steht im Text, ist ein Pool-Regler und hat einen Kurvengriff. Wer an einer Stelle dreht, weiß nicht, was im Text steht und was gespeichert wird. | Eine Wahrheit: Die Zahl im Text ist der Standardwert, der Regler ist der aktuelle Wert, und der Kurvengriff bewegt den Regler. Weicht der Regler vom Text ab, zeigt der Editor einen Punkt neben der Zahl und ein Klick auf „Wert in Formel übernehmen“ gleicht den Text an. Ändert man die Zahl im Text, gilt der neue Standardwert und der Regler springt dorthin. |
| Macro-Zuweisung fehlt | Der Plan nennt acht Macros und sagt, jede Formel und jeder Regler könne sie nutzen, beschreibt aber nicht, wie man ein Macro an einen Regler bindet. Das ist die wichtigste Bedienung der Einfach-Ansicht. | Rechtsklick auf einen Regler, dann „Mit Macro verbinden“, oder ein Lernmodus: Macro anklicken, Regler bewegen. Der Regler zeigt einen Ring mit dem Bereich, den das Macro überstreicht, und der Bereich lässt sich ziehen. Pro Preset sind die Macros umbenennbar, und die Verbindungen sieht man in einer Liste. |
| Wann klingt eine Änderung | Wird die Formel bei jedem Tastendruck neu gebaut, klingt unfertiger Text. Wird zu spät übernommen, fragt man sich, ob die Änderung ankam. Rote Fehler mitten im Tippen schrecken Einsteiger ab. | Eine gültige Formel wird nach einer kurzen Pause ohne Tippen übernommen (Vorschlag: 400 Millisekunden), mit einer Anzeige „übernommen“. Fehler erscheinen erst nach einer längeren Pause (etwa 800 Millisekunden), vorher zeigt der Editor nur eine neutrale Markierung. Bis dahin spielt der letzte gültige Klang weiter. |
| Fenstergröße | Ein günstiges Windows-Notebook hat oft 1366 mal 768 Punkte, bei 125 Prozent Skalierung bleiben rund 1093 mal 614 nutzbare Punkte, abzüglich Titelleiste und Taskleiste. Ein Fenster, das größer ist, ragt aus dem Bild. | Standardgröße 960 mal 600 logische Punkte, Minimum 800 mal 500. Die Einfach-Ansicht muss im Minimum vollständig nutzbar sein, die Experten-Ansicht darf im Minimum scrollen. Beim Öffnen wird die Größe auf den Monitor begrenzt. |
| Kurve je Rolle | Eine Kurve „der Formel“ gibt es nicht: Ein Oszillator ist eine Wellenform über eine Periode, eine Amp-Hüllkurve läuft über Zählzeiten, ein Gate besteht aus Pulsen. | Die Anzeige wechselt mit der Rolle. Osc zeigt eine Periode, Pitch und Amp zeigen Verlauf über Zählzeiten, Gate zeigt Pulse, Note-Index zeigt Stufen. Achsen tragen Einheiten aus der Tabelle „Einheiten je Rolle“ (Halbtöne, linear, Umdrehungen). |
| Farbe allein reicht nicht | Die drei Signalfarben und Leuchteffekte sehen gut aus, aber Text auf leuchtendem Grund ist schlecht lesbar, und rund jeder zwölfte Mann hat eine Rot-Grün-Schwäche. | Signaltypen unterscheiden sich zusätzlich durch Linienstil (durchgezogen, gestrichelt, gepunktet) und Port-Form. Text braucht ein Kontrastverhältnis von mindestens 4,5 zu 1, Anzeigen und Griffe mindestens 3 zu 1. Der Theme-Prüfer meldet Verstöße, auch bei Custom Themes. |
| Navigation im Canvas | Viele Anwender spielen am Laptop mit dem Trackpad, und Mausrad, Mittelklick und Rechtsklick fehlen oder sind unbequem. | Zwei-Finger-Scrollen verschiebt, Zusammenziehen oder Strg/Cmd plus Rad zoomt, Leertaste plus Ziehen verschiebt. Ein Knopf „Alles zeigen“ und ein Knopf „Auf Auswahl zoomen“ stehen in der Kopfzeile. Kein Vorgang verlangt die mittlere Maustaste. |
| Regler-Bedienung | Ohne feste Regeln bedient jeder Regler anders. | Senkrecht ziehen ändert den Wert, Umschalt schaltet den Fein-Modus ein, Doppelklick setzt auf den Standardwert zurück, ebenso Alt oder Opt plus Klick; einen Wert tippt man ins Zahlenfeld (Maxx, 24.12.2026: Doppelklick bleibt Zurücksetzen). Der Wert steht beim Ziehen groß neben dem Regler. Das Mausrad wirkt nur bei gedrückter Taste, damit Scrollen in Panels keine Regler verstellt. |
| Warnungen und Rechenrate | Die Mathe-Regeln erzeugen Hinweise („Formel liefert ungültige Werte“, Slot wird auf schnelle Rechenrate gehoben). Ohne Platz in der Oberfläche bleiben sie unsichtbar. | Jeder Slot hat eine kleine Statusanzeige: grün (in Ordnung), gelb (Warnung, Klang läuft), rot (Fehler, letzter Klang läuft weiter). Ein Klick zeigt die Meldung in einfachen Worten. Die Rechenrate des Slots (langsam oder schnell) steht im Experten-Kopf, mit dem Grund, wenn sie angehoben wurde. |
| Änderungen durch die KI | Der MCP-Server ändert Patches, während du zusiehst oder gerade nicht. Unsichtbare Änderungen sind unheimlich und lassen sich schwer zurücknehmen. | Geänderte Knoten und Regler leuchten kurz auf. Ein Aktivitätsprotokoll listet die Befehle. Jede MCP-Anfrage ist ein eigener Schritt im Rückgängig-Verlauf, mit der Beschriftung „Von MCP“. Bei ausgeschaltetem MCP-Schalter zeigt die Kopfzeile nichts, bei eingeschaltetem eine kleine Anzeige. |
| Würfel | Der Plan nennt die Funktion, aber nicht, was zufällig wird und wie man einen guten Wurf behält. | Schloss-Symbole pro Slot und pro Regler (gesperrt bleibt, wie es ist), ein Stärke-Regler von „ähnlich“ bis „wild“, und ein Verlauf mit Zurück und Vor, damit der vorige Wurf nie verloren geht. Würfelt man nur, wenn man klickt, nie beim Laden. |
| Leerer Start | Ein leeres Canvas ist für Einsteiger eine Wand. Ein stummer Standard-Patch lässt vermuten, dass das Plugin kaputt ist. | Neue Patches beginnen mit einer Vorlagen-Auswahl: die zehn Vorlagen-Formeln, einige Instrumenttypen und „Leer“. Jede Vorlage klingt sofort. Das Plugin öffnet nie mit einem stummen Patch. |
| Funktionshilfe im Editor | Wer die Funktionsnamen nicht kennt, tippt ins Leere. Der Plan nennt Vorschläge beim Tippen, aber keine Funktionsliste. | Ein Panel „Funktionen“ mit Suche, sortiert nach Rolle und Kategorie. Ein Klick fügt an der Schreibmarke ein. Hovern zeigt Signatur, Einheit und ein Beispiel. Der Vorschlag beim Tippen zeigt dieselbe Zeile. |
| Rückgängig im Host | Die Tasten für Rückgängig gehören im Fokus oft dem Host, nicht dem Plugin. Ein Strg-Z kann das falsche Ding zurücknehmen. | Rückgängig und Wiederholen stehen als Knöpfe in der Kopfzeile. Die Tasten gelten nur im Plugin-Fenster mit Fokus. Das Plugin sagt in der Hilfe, dass der Verlauf pro Plugin-Instanz gilt und nicht der des Hosts ist. |
| Zeichnen im Hintergrund | Ein Fenster, das verdeckt ist oder nicht den Fokus hat, soll nicht unnötig zeichnen. Das kostet auf dem günstigen Notebook Rechenzeit für den Klang. | Das Fenster zeichnet nur, wenn es sichtbar ist, und Kurven nur so oft wie nötig (Maxx, 24.12.2026, statt fester 60 und 20 Bilder pro Sekunde). Bei verdecktem oder minimiertem Fenster ruht die Anzeige, und der Audio-Thread liefert keine Anzeigedaten. |
| Tastatur und Hilfen | Reglerbedienung nur mit der Maus schließt Menschen aus und erschwert das Testen. | Tab-Reihenfolge und sichtbarer Fokusrahmen sind Pflicht, Pfeiltasten ändern Regler. Die Barrierefreiheits-Schnittstelle von JUCE wird früh geprüft. Screenreader-Unterstützung ist kein Ziel von Version 1 und wird als offen vermerkt. |

### Ansichten im Überblick

- **Einfach (Standard):** Preset-Browser mit Suche und Pfeilen, acht benannte Macros, XY-Pad, Würfel mit Sperren, Effekte, Klanganzeige, Rückgängig und Wiederholen. Keine Formeln, keine Slots.
- **Experte:** Slot-Liste mit Statusanzeigen, Formeleditor mit Kurve und Funktionspanel, Regler mit Macro-Verbindungen, Aktivitätsprotokoll. Das Canvas ist die dritte Stufe und bleibt eine Erweiterung dieser Ansicht. Der Master-Regler ist bei 960×600 sichtbar, und der Knopf „Bibliothek“ sitzt fest in einer Leiste unter der Slot-Liste (Maxx, 24.12.2026).
- **Kopfzeile (immer da):** Preset-Name, Rückgängig und Wiederholen, Ansichtswechsel, Theme, MCP-Anzeige. CPU-Anzeige und MIDI-Lampe stehen rechts in der Statuszeile (Maxx, 25.12.2026).

### Zu entscheiden

1. **Canvas folgt den Slot-Nummern** (entschieden). Knoten stehen von links nach rechts in Slot-Reihenfolge und sind frei verschiebbar, rückwärts verbinden geht nicht.
2. **Eine Wahrheit für Konstanten** (entschieden). Text ist Standardwert, Regler ist aktueller Wert, Kurvengriffe bewegen den Regler.
3. **Standardfenster 960 mal 600, Minimum 800 mal 500** (entschieden).
4. **Signaltypen zusätzlich über Linienstil und Port-Form** (entschieden).

## Release und DevOps: Review des Release-Ingenieurs

Der Release-Ingenieur hat Build, CI, Signierung, Installer und Versionierung gegen die Entscheidungen im Plan gelegt. Ergebnis: achtzehn Befunde. Drei davon ändern etwas Bestehendes: Der Plan nimmt für Windows ein einfaches Zertifikat im GitHub-Secret an, das geht nach heutigen Regeln nicht mehr. Der Dauerlauf von acht Stunden passt nicht in einen GitHub-Job. Und die Regel „gleicher Klang auf Mac und PC“ braucht feste Compiler-Schalter. Nichts davon wurde ausprobiert. Die Aussagen zu Preisen, Runnern und Signierdiensten stammen aus einer Websuche im Dezember 2026 und werden vor dem Kauf oder der Einrichtung noch einmal geprüft.

### Befunde und Regeln

| Thema | Befund | Regel |
| --- | --- | --- |
| Compiler und gleicher Klang | Der Plan verlangt gleichen Klang auf Mac und Windows. Apple-Silicon-Prozessoren und Compiler verschmelzen Multiplikation und Addition standardmäßig zu einer Anweisung, was Ergebnisse in der letzten Stelle ändert. Dasselbe gilt für Fast-Math und für Builds mit -march=native. Das Windows-Notebook ist vermutlich ein sehr günstiges Gerät, dessen Prozessor die neueren Befehlssätze (AVX) eventuell nicht hat. | Im Audiopfad: Verschmelzen ausschalten (-ffp-contract=off), kein Fast-Math, kein -march=native. Die x86-Basis wird am Windows-Notebook festgelegt (Vorschlag: SSE4.2), zurückgestellt bis Windows wieder dran ist (Entscheidung 19.12.2026: Fokus auf Apple Silicon), schnellere Pfade nur per Laufzeit-Umschaltung. MSVC mit /fp:precise ohne Verschmelzung. Die genauen Schalter je Compiler werden geprüft. |
| Gleichheits-Test in der CI | Ohne Test fällt eine Abweichung erst bei einem Nutzer auf. | Eine CI-Stufe rendert auf dem macOS- und dem Windows-Runner dieselben Patches und vergleicht mit eingecheckten Referenzen. Zufallsgenerator, Chaos-Bausteine und die eigene Mathe-Bibliothek müssen exakt übereinstimmen, alles andere mit dem Grenzwert aus der Teststrategie. |
| Windows-Signierung | Seit dem 1. Juni 2023 muss der Schlüssel eines Code-Signing-Zertifikats in zertifizierter Hardware oder einem Cloud-Schlüsselspeicher liegen. Eine .pfx-Datei als GitHub-Secret ist damit nicht vorgesehen. Der Plan nannte nur Zertifikatspreise. | Drei Wege: (1) Das SignPath-Foundation-Programm für Open Source ist kostenlos. Bedingungen laut deren Seite und Erfahrungsberichten: OSI-Lizenz ohne Doppellizenz, automatisierter Build, Mehrfaktor-Anmeldung bei GitHub und SignPath, und der Herausgeber im Zertifikat ist die SignPath Foundation, nicht du. Ein Erfahrungsbericht nennt ein vorheriges Release als Voraussetzung. (2) Ein Cloud-Dienst, der den Schlüssel im Cloud-Schlüsselspeicher hält und aus GitHub Actions signiert (zum Beispiel SSL.com eSigner, OV laut Anbieter ab 129 US-Dollar im Jahr). (3) Ein Zertifikat auf einem USB-Token, signiert wird dann von Hand am Windows-Notebook. Vorschlag: Weg 1 beantragen, sobald ein erstes Release existiert. Die Beta läuft bis dahin unsigniert mit Hinweis auf die SmartScreen-Warnung. Für einen späteren Verkauf mit geschlossenem Code entfällt Weg 1, dann gilt Weg 2. |
| macOS-Signierung | **Vorerst ohne Konto, siehe „Signierung ohne Notarisierung“.** Mit Konto: Es braucht zwei verschiedene Zertifikate, eines für Programme und Bundles (Developer ID Application) und eines für das Installer-Paket (Developer ID Installer). Die Reihenfolge ist wichtig, sonst lehnt die Notarisierung ab. | Signiert wird erst, wenn das Bundle komplett ist, denn JUCE 9.0.7 schreibt nach dem Linken noch Dateien hinein (Befund aus dem Live-Test, siehe „Logic und Signierung“). Reihenfolge: Bundles mit gehärteter Laufzeit und Zeitstempel signieren, Paket bauen, Paket signieren, notarisieren, Beleg anheften. Notarisierung mit einem App-Store-Connect-Schlüssel statt mit dem Passwort deiner Apple-ID. In der CI ein temporärer Schlüsselbund, der nach dem Lauf verschwindet. Die Wartezeit der Notarisierung ist nicht vorhersehbar, der Job hat ein Zeitlimit und eine Wiederholung. |
| Freigabe des Releases | Wer den Signier-Job auslösen kann, kann in deinem Namen Software veröffentlichen. | Signierschlüssel liegen nur in einer GitHub-Umgebung („Environment“) mit Pflichtfreigabe durch dich. Release-Tags sind geschützt. Drittanbieter-Aktionen werden auf einen festen Commit festgelegt, die Rechte des Standard-Tokens sind minimal, und es gibt keinen Auslöser, der Fork-Code mit Secrets laufen lässt. |
| Konto und Besitz | Dein GitHub-Konto ist zugleich der Weg zur Signatur. Ein Wechsel von Konto oder Name bricht später Links und Verweise. Der Abschnitt „Projektplanung“ ist angepasst: öffentliches Repository im persönlichen Konto. | Das Repository liegt im persönlichen GitHub-Konto markus-fischbacher, ohne Organisation. Zwei-Faktor-Anmeldung mit Passkey oder Sicherheitsschlüssel, Wiederherstellungscodes offline. Die Sicherung des Quellcodes an einem zweiten Ort gilt wie im Abschnitt „Projektplanung“. Zertifikate, Schlüssel und Wiederherstellungsdaten liegen zusätzlich verschlüsselt außerhalb von GitHub. |
| Versionen | Hosts und Logic merken sich Plugin-Versionen. Eine Version, die zurückspringt, verwirrt den AU-Zwischenspeicher. | Versionsnummern nach SemVer mit Vorabversionen (zum Beispiel 0.1.0-beta.1). Die Nummer steht an einer einzigen Stelle in CMake, daraus entstehen Plugin-Version, AU-Version, Installer und Tag. Sie wird nie kleiner. Das Format des gespeicherten Zustands hat eine eigene Nummer. Jedes Release hat einen Eintrag in einer Änderungsliste. |
| Installer | Der Plan nennt „je Plattform ein Installer“ ohne Werkzeug und ohne Zielordner. | Mac: ein .pkg (mit den Bordmitteln pkgbuild und productbuild). VST3 nach /Library/Audio/Plug-Ins/VST3, AU nach /Library/Audio/Plug-Ins/Components, App nach /Applications. Windows: Inno Setup (kostenlos, per Skript in der CI), VST3 nach C:\\Program Files\\Common Files\\VST3. Werks-Presets und Themes liegen schreibgeschützt in einem Systemordner, eigene Presets in einem Benutzerordner, damit ein Update sie nie überschreibt. Die Deinstallation fragt, ob Benutzerdaten bleiben. Live scannt den VST3-Benutzerordner (`~/Library/Audio/Plug-Ins/VST3`) standardmäßig nicht, nur den Systemordner (Test 19.12.2026). Darum installiert der Installer in den Systemordner, oder er sagt klar, dass der Benutzerordner in Live eingeschaltet werden muss. **Entschieden (Maxx, 23.12.2026):** Werks-Presets bleiben fest im Programm eingebettet statt in einem Systemordner (`SPEC-presetverwaltung-v0.1.md`, Abschnitt 4). **Für die Beta (Maxx, 24.12.2026): ZIP; das `.pkg` kommt in Phase 5.** *(Maxx, 27.12.2026: Die Beta enthält beides.)* |
| Updates ohne Netz | Der Plan sagt „keine Netzwerkanfragen nach außen“. Ein Update-Hinweis im Plugin wäre eine. | Version 1 hat keinen automatischen Update-Check. Neue Versionen erscheinen als GitHub-Release, und das Plugin zeigt in der Hilfe die installierte Version und einen Verweis. Ein Update ist ein Überinstallieren. |
| Windows-Laufzeit | Plugins, die die Visual-C++-Laufzeit nicht mitbringen, laufen auf frischen Rechnern nicht. | Die Laufzeit wird statisch eingebunden (Mehrfach-Thread-Variante), damit kein Redistributable nötig ist. |
| Installation auf sauberen Rechnern | Der Plan verlangt „Installation auf sauberen Rechnern“. Gehostete Runner starten bei jedem Job frisch. | Die CI installiert das fertige Paket still auf frischen macOS- und Windows-Runnern, prüft die Dateien, lässt pluginval und auval über die installierte Kopie laufen und deinstalliert wieder. Der Test auf deinen echten Rechnern bleibt Pflicht. |
| Runner und Zeitlimits | macos-latest ist ein Apple-Silicon-Runner. Das macOS-14-Image wurde am 2. November 2026 eingestellt. Ein einzelner Job darf nach der GitHub-Dokumentation höchstens sechs Stunden laufen, der Plan fordert acht Stunden Dauerlauf. | Gebaut wird auf dem Apple-Silicon-Runner, ein Intel-Runner entfällt. Alle drei Monate ein Runner-Check, Dependabot für die Aktionen. Der Dauerlauf läuft nicht in der CI, sondern wird bei Bedarf gezielt lokal getestet. |
| Reproduzierbare Builds | Die Version von JUCE, Xcode und MSVC verändert sich sonst unbemerkt. | JUCE per Tag oder Commit festgelegt, Xcode- und MSVC-Version festgelegt, Mindest-macOS in Phase 0 festgelegt, Compiler-Zwischenspeicher gegen lange Bauzeiten, kein Kopieren nach dem Bauen in die Plugin-Ordner der CI. Pfadfilter und Abbruch überholter Läufe sparen Zeit. |
| Debug-Symbole | Ein Absturzbericht aus Live oder Logic enthält nur Adressen. Ohne Symbole der exakten Version lässt er sich nicht lesen. | Die ausgelieferten Dateien sind ohne Symbole. Die Symbole (dSYM und PDB) jeder Version werden als getrennte Datei aufbewahrt. |
| Herkunft und Prüfsummen | Nutzer und Tester sollen prüfen können, dass eine Datei aus dem Repository stammt. | Zu jedem Release SHA-256-Prüfsummen, die Stückliste (SBOM) aus dem Plan und ein Herkunftsnachweis von GitHub (Build-Attestation). |
| Beta-Verteilung | Ein öffentliches Repository hat öffentliche Releases. Eine „geschlossene Beta“ ist dann höchstens unbeworben, nicht geschlossen. | Die Beta erscheint als Vorabversion (Pre-Release) im öffentlichen Repository, der Link geht nur an Tester. Wer die Binärdateien wirklich beschränken will, braucht einen zweiten Weg und gibt dem Empfänger trotzdem den Quellcode. |
| Skripte statt Workflow-Logik | Steckt die Logik in der Workflow-Datei, lässt sich ein Release nicht lokal nachbauen, wenn die CI ausfällt. | Die Workflows rufen nur Skripte im Repository auf (bauen, testen, signieren, paketieren). Dieselben Skripte laufen am M3. Das ist der Notfallweg für ein Release. |
| Release-Probe früh | Identitätsprüfungen von Apple und der Signierdienste brauchen Tage bis Wochen, und Fehler in der Kette zeigen sich erst am Ende. | Am Ende von Phase 0 läuft der gesamte Weg mit dem Prototyp: Tag, Build, Signierung, Installer, GitHub-Release. Mac ad-hoc signiert ohne Notarisierung (kein Apple-Konto, Entscheidung 19.12.2026), Windows zunächst unsigniert. Die Notarisierung kommt später als ein Schritt dazu. Damit ist der Weg vor Meilenstein M1 erprobt. Die Probe lief am 19.12.2026 einmal erfolgreich (Tag `probe-v0.0.1`, Installation aus dem Browser-Download mit Quarantäne-Flag, Laden in Live). |
| Ablaufdaten | Zertifikate und Mitgliedschaften laufen ab, ein Ablauf kurz vor einem Release blockiert es. Windows-Zertifikate sind inzwischen auf 460 Tage begrenzt. | Alle Ablaufdaten (Apple-Mitgliedschaft, Developer-ID-Zertifikate, Windows-Zertifikat, Domain) stehen im Kalender mit Vorwarnung von vier Wochen. |

### Pipeline im Überblick

- **Bei jedem Push:** Bauen auf macOS (Apple Silicon), Windows und Linux, Modultests, Eigenschaftstests, pluginval, Gleichheits-Test auf macOS und Windows.
- **Nachts:** Fuzzing und Messtests. Dauerläufe nur bei Bedarf und lokal.
- **Bei einem Release-Tag:** Bauen, Freigabe durch dich, Signieren (Mac vorerst ad-hoc, Notarisieren erst mit Apple-Konto), Installer bauen, Installationstest auf frischen Runnern, GitHub-Release mit Prüfsummen, Stückliste und Herkunftsnachweis.
- **Lokal am M3:** Vor jedem Push oder Pull-Request wird lokal gebaut und getestet. Dieselben Skripte dienen als Notfallweg für ein Release. Dauerläufe laufen nur bei Bedarf.

### Zu entscheiden

1. **Windows-Signierung:** SignPath Foundation beantragen, sobald es ein erstes Release gibt, bis dahin unsignierte Beta mit Hinweis (entschieden). Für einen späteren Verkauf mit geschlossenem Code ein Cloud-Signierdienst.
2. **Compiler-Regeln für gleichen Klang:** Verschmelzen aus, kein Fast-Math, kein -march=native, x86-Basis aus Phase 0 (entschieden).
3. **Beta als öffentliche Vorabversion mit Link nur für Tester** statt echter geschlossener Beta (entschieden).
4. **Kein automatischer Update-Check in Version 1** (entschieden).
5. **Repository i**m persönlichen Konto markus-fischbacher, ohne Organisation (entschieden). Der Satz im Abschnitt „Projektplanung“ ist angepasst.
6. **Dauerlauf nur bei Bedarf, gezielt lokal getestet, nicht in der CI (entschieden). Vor jedem Push oder Pull-Request wird lokal gebaut und getestet, danach läuft die CI**.
7. **Signierung ohne Notarisierung (Entscheidung 19.12.2026):** Maxx hat kein bezahltes Apple-Developer-Konto und kauft vorerst keines. Ein kostenloses Apple-Konto hilft nicht, es signiert nur für die eigene Entwicklung, nicht für Verteilung oder Notarisierung. Deshalb sind die Mac-Builds bis auf Weiteres nur ad-hoc signiert und nicht notarisiert. Der Gatekeeper blockiert heruntergeladene Builds. Betas bekommen einen kurzen Installationshinweis: Systemeinstellungen → Datenschutz & Sicherheit → „Trotzdem öffnen“, oder `xattr -dr com.apple.quarantine`. Bauen und Starten auf dem eigenen Mac ist nicht betroffen. Die Release-Probe am Ende von Phase 0 läuft so: Tag, CI-Build, Ad-hoc-Signatur, unsigniertes `.pkg` in die System-Plugin-Ordner, GitHub-Vorabversion. Die Notarisierung kommt später als ein Schritt dazu. Das entspricht der Windows-Regel (unsignierte Beta mit SmartScreen-Hinweis). **Offen für Maxx, spätestens vor Phase 5:** Konto vor dem ersten öffentlichen Release kaufen oder SQN ohne Notarisierung mit Installationshinweis veröffentlichen. Bis dahin gilt das Gate-Kriterium „Mac-Build signiert und notarisiert“ nur bedingt. **Entschieden am 27.12.2026:** Die Beta erscheint ohne Konto, gekauft wird vor Release 1.0.

### Quellen

- [SignPath Foundation: Bedingungen für Open-Source-Projekte](https://signpath.org/terms)
- [SSL.com: Leitfaden zur Signierung in Pipelines (Regeln für Schlüsselspeicherung, Laufzeit)](https://www.ssl.com/resources/pipeline-signing-guide/)
- [SSL.com: eSigner für CI/CD](https://ssl.com/esigner/)
- [GitHub: macOS-14-Runner wird eingestellt](https://github.blog/changelog/2026-10-01-github-actions-macos-14-runner-image-retirement)
- [GitHub: macOS-13-Runner und Hinweis zur Intel-Architektur](https://github.blog/changelog/2025-09-19-github-actions-macos-13-runner-image-is-closing-down/)

## Dokumentation und Texte: Review des technischen Redakteurs

Der technische Redakteur hat Hilfe, Tooltips, Fehlermeldungen, Schnellstart, Glossar und die Benennung im Plan geprüft. Ergebnis: sechzehn Befunde. Der Plan nennt viele einzelne Texte, aber noch keine Regeln, wer was in welcher Sprache und aus welcher Quelle schreibt. Ohne diese Regeln widersprechen sich Oberfläche, Hilfe, Tooltips und Meldungen der KI-Schnittstelle bald. Ein Befund betrifft auch eine Stelle aus den bisherigen Reviews: Das Wort „Takt“ steht dort für drei verschiedene Dinge.

### Befunde und Regeln

| Thema | Befund | Regel |
| --- | --- | --- |
| Uneinheitliche Begriffe | Der Plan nutzt mehrere Wörter für dieselbe Sache (Regler, Pool-Regler, Konstante, Parameter; Baustein, Knoten, Slot) und ein Wort für mehrere Sachen: „Takt“ meint im UI-Review die Rechenrate eines Slots, im Host-Review den internen Beat-Zähler und in der Musik den Takt als Einheit (bar). | Eine Begriffstabelle (Deutsch und Englisch) entsteht in Phase 0 und gilt für Oberfläche, Hilfe, Doku, MCP und Code-Bezeichner. Für die Rechenrate gilt in der Oberfläche „Rechenrate: schnell oder langsam“, nie „Takt“. Takt bleibt der musikalische Takt. Ein Begriff pro Sache, ein neues Wort kommt nur mit Eintrag in die Tabelle. |
| Fehlende Dokumentarten | Genannt sind Schnellstart, Hilfe in der App, Videos und Fragen und Antworten. Es fehlen eine Referenz für Funktionen, Rollen und Einheiten, Anleitungen für typische Ziele (Kick, Bass, Arp), die Entwicklerdokumentation und Release-Notizen. | Fünf Dokumentarten: Schnellstart (eine Seite), Hilfe in der App (zum Element passend), Referenz (Funktionen, Rollen, Einheiten, Regler), Anleitungen (je ein Ziel, mit Preset zum Nachbauen), Entwicklerdoku (Formelsprache, Baustein-Format, MCP). Dazu README, CONTRIBUTING und Release-Notizen im Repository. |
| Eine Quelle für alles | Funktionsname, Einheit, Beispiel und Kurzbeschreibung würden sonst an vier Stellen stehen: Referenz, Editor-Hilfe beim Überfahren, Tooltip und MCP-Werkzeug. Diese Texte laufen früher oder später auseinander. | Die Metadaten der Funktionsbibliothek und der Bausteine sind die einzige Quelle (Name, Rollen, Einheit, Bereich, Beispiel, ein Satz, jeweils Deutsch und Englisch). Referenz, Editor-Hilfe, Tooltips und die Abfrage der Bausteine-Bibliothek per MCP werden daraus erzeugt. Ein CI-Test meldet jede Funktion ohne vollständigen Eintrag. |
| Sprache und Übersetzung | Version 1 erscheint auf Deutsch und Englisch, die Quellsprache ist nicht festgelegt. Deutsche Texte sind oft rund ein Drittel länger und sprengen Beschriftungen. Sätze aus Bruchstücken lassen sich nicht übersetzen. | Texte der Oberfläche und der Anleitung gibt es in beiden Sprachen. README, CONTRIBUTING, Issue-Vorlagen, Code, Code-Kommentare, Commit-Nachrichten und MCP-Beschreibungen sind Englisch, weil KI-Clients und Mitwirkende sie lesen. Die Entwicklerdoku (Formelsprache, Baustein-Format, MCP) und die Spezifikationen sind Deutsch, weil Maxx sie prüft und freigibt. Eine englische Übersetzung entsteht erst, wenn sie gebraucht wird, spätestens vor dem ersten öffentlichen Release (entschieden am 19.12.2026). Texte stehen in Sprachdateien, ganze Sätze mit Platzhaltern, keine zusammengesetzten Sätze, keine Schrift in Grafiken. Formeln haben immer den Dezimalpunkt. Layouts werden mit den längeren Texten geprüft. Parameter-IDs bleiben sprachunabhängig. |
| Fehlermeldungen | Der Plan nennt ein Beispiel („Klammer fehlt nach Position 12“), aber keinen Aufbau. Dazu kommen jetzt Meldungen aus dem Mathe-Review (ungültige Werte, Rate angehoben) und aus der KI-Schnittstelle. | Jede Meldung sagt in dieser Reihenfolge: Was ist passiert, wo, was kann man tun. Sie macht keine Vorwürfe und wertet nicht (kein „Fehler!“ im Ausruf). Jede Meldung hat eine Kennung in einem Katalog, mit Text in beiden Sprachen und einem Verweis auf eine Hilfeseite. Die Einfach-Ansicht zeigt den Alltagstext, die Experten-Ansicht zusätzlich Kennung und Fundstelle. MCP-Fehler tragen die Kennung maschinenlesbar plus englischen Text und einen Hinweis zur Abhilfe. Ein Test prüft, dass jede Kennung beide Sprachen und eine Hilfeseite hat. |
| Tooltips | Der Plan nennt „einen Satz“. Ohne Maß werden manche zu lang oder erklären nur, was das Ding ist, statt was es tut. | Ein Satz, höchstens etwa 80 Zeichen, mit Verb am Anfang und der Wirkung, die man hört. Regler nennen Einheit und Bereich („in Halbtönen“). Ein Fachwort braucht in der Einfach-Ansicht einen Alltagsbegriff, in der Experten-Ansicht einen Link „Was ist das?“. Alles, was ein Tooltip zeigt, ist auch per Tastatur und im Fokus lesbar, denn nicht jeder Host reicht Mausbewegungen zuverlässig durch. |
| Glossar | Das Glossar hat 15 Einträge und ist inhaltlich in Ordnung, aber es fehlen viele Wörter, die die Oberfläche selbst nutzt: Halbton, Hertz, Hüllkurve, Filter und Cutoff, Unison, Mono, Legato, Skala und Tonart, Macro, Morph, Seed, Pitch-Drop, Latenz, Bounce, Automation. | Jeder Begriff aus der Begriffstabelle, den die Oberfläche zeigt, hat einen Glossareintrag (ein Satz, ein Beispiel, wo möglich ein Anhören-Knopf). Ein Test prüft, dass jeder Begriff der Oberfläche im Glossar steht. Das Glossar ist Teil der Hilfe in der App. **Stand (Maxx, 24.12.2026):** Glossar vor der Beta als Hilfeseite (ein bis zwei Sätze je Begriff, Link zur erklärenden Seite); Anhören-Knopf und Vollständigkeits-Test sind nicht gebaut. |
| Schnellstart und Voraussetzungen | Mit der Entscheidung für nur Apple Silicon ist die wichtigste Voraussetzung neu. Ein Intel-Nutzer lädt sonst eine AU-Datei, die ohne Hinweis nicht erscheint. | Die Systemanforderungen stehen als erstes in Schnellstart, README und auf der Download-Seite: macOS nur Apple Silicon (Mindestversion aus Phase 0), Windows (Mindestversion aus Phase 0). Der Mac-Installer prüft die Architektur und zeigt auf einem Intel-Mac eine klare Meldung statt einer stillen Installation (technisch über die Verteilungsdatei des Pakets, wird in Phase 0 geprüft). Der Schnellstart führt in fünf Schritten zum ersten Klang: Installieren, im Host finden, Preset wählen, ein Macro drehen, speichern. |
| Hilfe offline und Darstellung | Das Plugin sendet nichts ins Netz, die Hilfe muss also mitgeliefert werden. Eine eingebettete Browser-Komponente (WebView) ist in Plugins heikel, weil sie Tastaturfokus und Fenster in manchen Hosts stört und auf Windows eine Zusatzkomponente braucht. | Die Hilfe liegt als Markdown im Plugin und wird mit einer einfachen eigenen Darstellung gezeigt (Überschriften, Listen, Tabellen, Bilder, interne Links). Ein Knopf öffnet dieselben Seiten zusätzlich im Browser des Systems. Ob die einfache Darstellung reicht, zeigt der Prototyp in Phase 2. |
| Bedienübersicht | Der UI-Review legt viele Gesten fest (Umschalt, Alt, Leertaste ziehen). Auf Mac und Windows heißen die Tasten anders. | Eine Übersicht „Bedienung“ in der Hilfe und als Overlay in der App. Die Doku nennt immer beide Tasten (Cmd oder Strg, Opt oder Alt). Sie wird aus derselben Liste erzeugt, die die Oberfläche nutzt. **Stand (Maxx, 24.12.2026):** Hilfeseite „Tasten und Maus“ vor der Beta, von Hand aus dem Code geschrieben; Overlay und gemeinsame Liste sind nicht gebaut. |
| KI und MCP | Die KI liest die Werkzeugbeschreibungen, und gute Beschreibungen entscheiden, ob sie den Synth richtig bedient. Nutzer wiederum brauchen eine Anleitung, wie sie Claude verbinden. | Werkzeugbeschreibungen sind Englisch, mit Einheiten, Wertebereichen, einem Beispiel und den Fehlerkennungen. Referenz (Funktionen, Rollen, Einheiten) ist für die KI abrufbar, aus derselben Quelle wie die Hilfe. Für Nutzer gibt es eine Seite „Claude verbinden“ mit Schalter, Adresse, Token, Firewall-Hinweis und den ersten Befehlen. |
| Release-Notizen und Migration | Die Formelsprache und das Zustandsformat haben eigene Versionen. Ändert sich etwas, brauchen Nutzer mit alten Patches eine Erklärung. | Jedes Release hat Notizen in Alltagssprache mit den Gruppen Neu, Geändert, Behoben. Ändert sich die Sprachversion oder das Zustandsformat, steht dort, was mit alten Patches passiert und wie man sie prüft. Die Notizen entstehen im Repository, die Version der Hilfe passt zur installierten Version. |
| Über-Dialog, Lizenzen, Hinweise | Die AGPL verlangt den passenden Quellcode zu jeder weitergegebenen Version. Dazu kommen Lizenzen für JUCE, die VST3-Dateien und die Schriften, der Datenschutztext zum MCP-Schalter und der Text zur Diagnosedatei. | Der Über-Dialog zeigt Version, Commit, einen Link zum Quellcode, die Lizenzliste und den Datenschutzhinweis. Marken wie VST, Audio Units, Ableton Live und Logic Pro werden nur zur Bezeichnung genannt, mit einem Hinweis auf die Inhaber (Wortlaut kommt in die Rechtsliste). Alle diese Texte sind früh geschrieben, weil sie Pflicht sind. |
| Bilder und Videos | Drei Themes und eine sich entwickelnde Oberfläche lassen Bilder schnell veralten. Videos kosten bei jeder Änderung neue Arbeit. | Alle Bilder und Videos zeigen das Standard-Theme (Neon Cyber). Videos entstehen erst nach dem Oberflächen-Stand von Phase 4. Der Text trägt die Anleitung, Bilder ergänzen sie nur. Bilder haben Beschriftung im Text, nicht im Bild. |
| Namen von Reglern, Macros und Presets | Hosts kürzen Parameternamen, und Tags im Preset-Browser brauchen ein festes Vokabular, sonst gibt es „dunkel“, „Dunkel“ und „dark“ nebeneinander. | Parameternamen höchstens etwa 14 Zeichen mit eindeutigem Anfang. Macro-Namen beschreiben die Wirkung („Punch“, „Länge“), nicht die Technik. Tags kommen aus einer festen Liste (Genre, Instrumenttyp, Stimmung), jeweils mit deutschem und englischem Wort. Preset-Namen sind einzigartig und ohne Sonderzeichen. |
| Stilregeln | Ohne Regeln mischen sich Anrede, Schreibweise und Ton. | Du-Form in Oberfläche und Anleitung. Aktive Sätze, ein Gedanke pro Satz, Handlungsverben. Namen von Bedienelementen in der Anleitung fett, Eingaben und Formeln als Code. Einheiten mit Leerzeichen („5 ms“). Abkürzungen beim ersten Auftreten erklären. Kein Humor in Fehlermeldungen. |
| Doku-Aufgaben ohne Termin | Texte werden erfahrungsgemäß erst vor dem Release geschrieben und sind dann lückenhaft. | Jede Phase hat eigene Doku-Aufgaben (siehe unten). Ein Phasen-Gate gilt nur, wenn die Texte der Phase da sind. |
| Prüfung der Texte | Der Plan hat einen Einsteiger-Test für die Bedienung, aber keinen für die Texte. | Der Einsteiger-Test bekommt eine Aufgabe nur mit dem Schnellstart (kein Gespräch mit dir) und eine Aufgabe nur mit der Fehlermeldung (ohne Hilfe). Wo jemand stockt, wird der Text geändert, nicht die Person gefragt. |

### Doku-Aufgaben je Phase

- **Phase 0:** Begriffstabelle, Stilregeln, Aufbau des Fehlerkatalogs, Metadaten-Format mit Pflichtfeldern, Spezifikation der Formelsprache als Entwicklerdoku.
- **Phase 1:** Fehlerkatalog für Parser und Prüfer, erste Referenz aus den Metadaten, README und Systemanforderungen.
- **Phase 2:** Hilfe-Gerüst mit Darstellung, Bedienübersicht, Tooltips der Oberfläche, Glossar-Grundstock.
- **Phase 3:** Tooltips und Anleitungen für das Science-Pack, Preset-Beschreibungen und Tags, Würfel-Hilfe.
- **Phase 4:** MCP-Dokumentation, Seite „Claude verbinden“, Werkzeugbeschreibungen.
- **Phase 5:** Schnellstart, Videos, Release-Notizen, Über-Dialog, Datenschutz- und Diagnosetext, Prüfung der Texte durch Einsteiger.

### Zu entscheiden

1. **Begriffstabelle als Pflicht in Phase 0, Rechenrate statt „Takt“ in der Oberfläche** (entschieden). Die bisherigen Review-Abschnitte sind angepasst.
2. **Sprachen:** Oberfläche und Anleitung zweisprachig. Code, Kommentare, README, CONTRIBUTING und MCP Englisch. Entwicklerdoku und Spezifikationen Deutsch als gültige Fassung, englische Übersetzung bei Bedarf, spätestens vor dem ersten öffentlichen Release (entschieden, geändert am 19.12.2026).
3. **Eine Quelle für Referenz, Tooltips, Editor-Hilfe und MCP**, erzeugt aus den Metadaten (entschieden).
4. **Fehlerkatalog mit Kennungen**, zweisprachig, jeder Eintrag mit Hilfeseite (entschieden).
5. **Hilfe als Markdown im Plugin, ohne Browser-Komponente** (entschieden).
6. **Du-Form** in Oberfläche und Anleitung (entschieden).

## Markt und Positionierung: Review des Produktmanagers

Der Produktmanager hat Zielgruppe, Wettbewerb, Preis, Vertrieb und Botschaft geprüft. Ergebnis: sechzehn Befunde. Die Marktangaben stammen aus einer Websuche im Dezember 2026 und aus öffentlichen Produktseiten, nicht aus Verkaufszahlen. Wo Preise oder Funktionen nicht zu finden waren, steht das so da. Der größte Befund: Der Plan beschreibt sehr genau, was gebaut wird, aber noch nicht, für wen und mit welchem Ziel. Das Ziel bestimmt Preis, Vertrieb und Aufwand.

### Wettbewerb im Überblick

| Produkt | Ansatz | Systeme und Formate | Preis und Modell |
| --- | --- | --- | --- |
| Theorem (Hivetune) | Wavetable-Synth, der aus Formeln Wellenformen erzeugt, mit Zeit- und Frequenzbereich | Windows und Mac, VST3 und AU | 40 USD/EUR laut früherer Recherche |
| Kmath Synthesizer (KMusicSoftware) | Modularer Synth mit mathematischen Ausdrücken | Windows und Mac, VST, AU, Standalone | Preis nicht ermittelt. Die Testversion läuft 60 Tage, danach jeweils 48 Stunden erneuerbar |
| Equations (Decent Samples) | Taschenrechner-Synth mit Ausdruckseditor, Graph und Wavetable, MPE | Mac, Windows, Linux, VST, VST3, AU, AAX, Standalone | Preis nicht ermittelt, erschien Anfang 2026 |
| Maths (SocaLabs) | Kostenloser Effekt, der Audio mit Formeln bearbeitet | Windows und Mac, VST und AU | Kostenlos |
| Sine Qua Non (Plan) | Formeln für alle Rollen eines Klangs, Quantisierer, Morphing, Würfel, EDM-Presets, KI-Zugang über MCP | Mac (nur Apple Silicon) und Windows, VST3, AU, Standalone | Offen |

Preisanker aus dem breiteren Markt: Surge XT ist kostenlos und quelloffen (GPLv3). Vital hat eine kostenlose Basisstufe mit 75 Presets und 25 Wavetables, die bezahlten Stufen beginnen laut Dubspot bei etwa 25 US-Dollar. SynthMaster One kostet 49 US-Dollar, Hive 2 149 Euro, Phase Plant und Pigments rund 199 US-Dollar, Serum 2 249 US-Dollar.

### Befunde und Regeln

| Thema | Befund | Regel |
| --- | --- | --- |
| Zielgruppe | Der Plan nennt Produzenten, Einsteiger und Experten gleichzeitig. Das sind verschiedene Menschen mit verschiedenen Erwartungen. | Primär: EDM-Produzenten, die Sounddesign mögen und etwas Eigenes suchen, in Live oder Logic. Sekundär: Neugierige und Lernende, die an der Mathematik hinter dem Klang interessiert sind. Zusätzlich: Nutzer von KI-Werkzeugen, die den Synth per MCP steuern wollen. Entscheidungen im Zweifel für die primäre Gruppe. |
| Botschaft | Das Wort „Mathe“ zieht Neugierige an und schreckt andere ab. Der Einsteiger-Review verlangt, dass Mathematik keine Voraussetzung ist. | Die Botschaft lautet: erst der Klang, dann die Formel. Ein Satz, der in Phase 0 geschrieben wird, zum Beispiel: „Ein Synthesizer, in dem jeder Klang eine Formel ist, ohne dass du Mathe können musst.“ Die Formel ist das Besondere, aber nie das Erste, was jemand hört. |
| Name braucht einen Zusatz | „Sine Qua Non“ sagt nicht, was das Produkt ist, und „SQN“ ist kein Suchbegriff. | Der Name steht immer mit Zusatz: „Sine Qua Non – Formel-Synthesizer“ (englisch: „formula synthesizer“). Das gilt für Webseite, Repository-Beschreibung, Shop-Einträge und Videotitel, damit man das Produkt über die Suche findet. |
| Wettbewerb | Zu Theorem und Kmath kommt Equations hinzu, das 2026 erschien, auf Mac, Windows und Linux läuft, MPE kann und sich als Taschenrechner präsentiert. Gegenüber den gefundenen Produkten fehlen im Plan Linux als getestetes Ziel, MPE (später) und AAX (aus Lizenzgründen ausgeschlossen). | Das sind bewusste Entscheidungen und werden offen kommuniziert. Der Unterschied liegt woanders: Formeln für alle Rollen eines Klangs (Tonhöhe, Lautstärke, Filter, Gate, Notenwahl), nicht nur für die Wellenform, dazu Skalen-Quantisierer, Verkettung, Morphing, Würfel und die Steuerung per MCP. Laut den gesichteten Produktseiten wird das bei den anderen nicht genannt. Das ist eine Lesart der Produktseiten und wird vor einer öffentlichen Behauptung gegen die Produkte selbst geprüft. |
| Preisanker | Formel-Synths liegen bei etwa 40 US-Dollar, große Synths bei 150 bis 250, kostenlose wie Surge XT und Vital sind sehr gut. Ein neuer unbekannter Synth muss sich zwischen diesen Polen einordnen. | Ein Preis über dem von Theorem braucht einen klaren Grund, den man hört. Ein Preis nahe null passt zur Open-Source-Lage. Nichts wird festgelegt, bevor der Klang gegen die Referenzen bestanden hat (siehe Produzenten-Review). |
| Geschäftsmodell und AGPL | Die AGPL erlaubt den Verkauf, aber Käufer dürfen Programm und Quellcode weitergeben. Ohne Beitragsvereinbarung kann das Projekt später nicht auf geschlossenen Code wechseln. | Drei Wege, die zusammenpassen: (A) kostenlos mit Quellcode, Spenden und Reichweite. (B) kostenlos, aber bezahlte Preset-Bänke und Erweiterungen, wie es der Markt bei Vital zeigt, wo laut Forumsbeiträgen vor allem die Presets bezahlt werden. (C) fester Preis für den signierten Installer mit Support und Updates, der Quellcode bleibt öffentlich. Geschlossener Code ist ein vierter Weg und braucht eine JUCE-Lizenz und die Zustimmung aller, die Code beigetragen haben. Darum gibt es bis dahin keine fremden Beiträge. |
| Zeitpunkt der Preisentscheidung | Eine Preisankündigung vor dem Hörbeweis bindet. Die Beta läuft ohnehin öffentlich. | Bis M3 gibt es keinen Preis, die Beta ist kostenlos. Die Entscheidung fällt am Gate nach Phase 3, mit dem Feedback der Tester und dem Klangvergleich. |
| Vertrieb | Große Shops verlangen Verträge und Provision und lohnen sich erst mit einem fertigen Produkt. | Start über die eigene Webseite und GitHub-Releases, dazu ein Eintrag bei KVR. Shops erst nach dem Release (M4), wenn Preis und Modell feststehen. |
| Webseite und Pflichten | Die Webseite ist der Ort, an dem Name, Hörbeispiele, Download, Systemanforderungen und Quellcode zusammenkommen. Sie braucht Pflichttexte. | Eine einfache Seite: Hörbeispiele zuerst, Download, Systemanforderungen (nur Apple Silicon), Quellcode-Link, Doku, Änderungsliste. Impressum und Datenschutzerklärung nach dem Recht deines Wohnorts kommen auf die Liste für den Anwalt. Keine Tracking-Cookies, damit kein Einwilligungsbanner nötig wird. |
| Marketing-Inhalte | Das Produkt lebt vom Hören und von der Überraschung „das war eine Formel“. Der Anlass des Projekts war selbst ein Kurzvideo mit Formeln. | Kurze Videos: eine Formel, ein Klang, 15 bis 30 Sekunden. Eigene Tracks von Klirrwerk, die mit dem Synth gebaut sind, sind der beste Beweis. Ein kurzer Entwicklungsbericht pro Phase im Repository oder als Video, nicht mehr, damit es nicht Zeit frisst. |
| Beta-Tester | Der Plan nennt das Gewinnen von Testern als Aufgabe mit Wartezeit, aber keine Orte und keine Auswahl. | Orte: Reddit (r/edmproduction, r/synthesizers), das KVR-Forum, Ableton- und Logic-Gruppen, Discord-Server von Produzenten. Ziel ist eine kleine, gemischte Gruppe (Vorschlag: 15 bis 30), mit Live, Logic und Windows. Jeder Tester bekommt einen kurzen Fragebogen und die Systemanforderungen. |
| Presets als Produkt | Der Plan sagt 100 Presets mit Schwerpunkt EDM. Presets entscheiden, ob jemand beim ersten Eindruck bleibt. | Die ersten zehn Presets sind die Hörprobe und die Videos. Die Preset-Bank bekommt einen eigenen Namen. *(Entscheidung Maxx, 24.12.2026: AGPLv3 statt eigener Lizenz; andere dürfen die Bank damit weitergeben und auch verkaufen.)* Sie ist der naheliegende Kandidat für Weg B oben. Qualitätsfilter und A/B-Vergleich stehen im Produzenten-Review. |
| KI-Botschaft | Der MCP-Zugang ist ein Unterschied, aber kein Grund, warum jemand einen Synth wählt. Der Markt reagiert gerade empfindlich auf KI-gebaute Plugins, wie ein Kommentar auf Sonic State im Oktober 2026 beschreibt. | Die Botschaft lautet „kann von KI gesteuert werden“, nicht „KI-gemacht“. MCP bleibt ein Zusatz in den Beschreibungen. Wird KI bei der Entwicklung genutzt, wird das offen gesagt, bevor jemand anders es entdeckt. |
| Support und Erwartungen | Du bist allein. Fragen von Nutzern können zur Dauerlast werden. | Ein Ort für Fragen und Fehler (GitHub Issues und Discussions). Eine kurze Antwort-Erwartung im README („wenn ich Zeit habe“). Keine Einzelhilfe bei Mathe oder DAW-Einrichtung, dafür die Doku und die Fragen und Antworten. |
| Erfolgskriterien | Der Synth sendet nichts, es gibt keine Nutzungszahlen. Ohne Ziel lässt sich nicht sagen, ob es gut lief. | Du legst bis Ende von Phase 0 fest, was „gut genug zum Veröffentlichen“ und „erfolgreich“ für dich heißt. Messbar ohne Tracking sind Downloads der Releases, Sterne im Repository, Beiträge in Foren, Aufrufe der Videos und das Feedback der Tester. |
| Plattformen und Erwartungen | Mit nur Apple Silicon und einem günstig getesteten Windows-Rechner ist die Zielgruppe kleiner als bei Konkurrenten, die auch Intel-Macs bedienen. Nach meinem Kenntnisstand ist macOS 26 die letzte Version für Intel-Macs, das Risiko ist also gering. | Die Einschränkungen stehen offen auf Webseite und README, nicht im Kleingedruckten. Linux wird nicht beworben. Wer fehlende Plattformen vermisst, wird auf das offene Repository hingewiesen, in dem er selbst bauen kann. |

### Zu entscheiden

1. **Ziel und Preiszeitpunkt:** Reichweite zuerst, kein Preis und kostenlose Beta bis M3, Entscheidung über das Modell am Gate nach Phase 3 (entschieden).
2. **Zielgruppen:** primär EDM-Produzenten mit Lust auf Sounddesign, sekundär Lernende, zusätzlich KI-Nutzer (entschieden).
3. **Name mit Zusatz:** „Sine Qua Non – Formel-Synthesizer“ überall, wo jemand das Produkt zum ersten Mal sieht (entschieden).
4. **Startvertrieb:** eigene Webseite, GitHub-Releases und KVR, Shops erst nach M4 (entschieden).
5. **Marketing-Kern:** Kurzvideos Formel zu Klang mit eigenen Klirrwerk-Tracks, höchstens ein Entwicklungsbericht pro Phase (entschieden).
6. **KI bei der Entwicklung offen benennen**, falls du sie nutzt (entschieden; steht seit dem 25.12.2026 in der README).
7. **Offene Frage an dich:** Was heißt für dich „gut genug zum Veröffentlichen“ und „erfolgreich“? Eine Antwort bis Ende von Phase 0 reicht. **Entschieden 27.12.2026:** „Gut genug“ ist das Gate aus `PLAN-phase5.md`; für „erfolgreich“ gibt es keine Zahl.

### Quellen

- [Rekkerd: Hivetune Theorem](https://rekkerd.org/hivetune-releases-theorem-wavetable-synthesizer-instrument/)
- [KVR: Kmath Synthesizer](https://www.kvraudio.com/marketplace/kmath-synthesizer-by-kmusicsoftware)
- [KVR: Equations (Decent Samples)](https://www.kvraudio.com/product/equations-by-decent-samples-decidedly) und [MATRIXSYNTH zu Equations](https://www.matrixsynth.com/2026/03/playing-around-with-equations-synth.html)
- [Bedroom Producers Blog: Maths von SocaLabs](https://bedroomproducersblog.com/2018/05/28/socalabs-maths/)
- [Dubspot: beste Synth-Plugins 2026 (Preise)](https://blog.dubspot.com/best-synth-vst-plugins-2026) und [Dubspot: beste kostenlose Synths 2026](https://blog.dubspot.com/best-free-synth-vsts-2026)
- [Sonic State: A Storm Coming to our Plugin Market?](https://sonicstate.com/news/2026/10/04/the-storm-coming-to-our-plugin-market/)
- [Surge XT: Über das Projekt](https://surge-synthesizer.github.io/about/)
- [Sweetwater: SynthMaster One (Preis)](https://www.sweetwater.com/store/detail/SynthMasterONE)

## Noch offene Reviews

Diese Rollen sollen den Plan noch prüfen. Die ersten drei hast du ausdrücklich vorgemerkt, die letzten drei sind meine Empfehlung und noch nicht beauftragt.

- **Plugin-Host-Experte (erledigt):** Eigenheiten von VST3 und AU in Live, Logic und weiteren DAWs: Parameterlisten, Latenzmeldung, Zustand speichern, Fenstergrößen, Tastaturfokus, Schwanzlänge. Das Ergebnis steht im Abschnitt „Plugin-Host: Review des Host-Experten“. Die Regeln fließen in die Phase-0-Tests.
- **Mathematiker (erledigt):** Korrektheit der Funktionsbibliothek, Einheiten, Chaos-Bausteine, numerische Stabilität und Genauigkeit der Quantisierung. Das Ergebnis steht im Abschnitt „Mathematik: Review des Mathematikers“. Die Regeln fließen in die Sprach-Spezifikation in Phase 0.
- **Technischer Redakteur (erledigt):** Hilfe, Tooltips, Fehlermeldungen, Schnellstart und Glossar. Das Ergebnis steht im Abschnitt „Dokumentation und Texte: Review des technischen Redakteurs“. Die Regeln fließen in die Phase-0-Spezifikation.
- **Release- und DevOps-Ingenieur (erledigt):** CI, Signierung, Notarisierung, Installer, Versionierung. Das Ergebnis steht im Abschnitt „Release und DevOps: Review des Release-Ingenieurs“. Die CI-Grundlagen entstehen in Phase 0.
- **Produktmanager und Marketing (erledigt):** Zielgruppe, Wettbewerb, Preis, Positionierung. Das Ergebnis steht im Abschnitt „Markt und Positionierung: Review des Produktmanagers“. Die Preisentscheidung fällt am Gate nach Phase 3.
- **UI/UX-Designer (erledigt):** Canvas, Einfach-Ansicht und Kabelbedienung im Detail. Das Ergebnis steht im Abschnitt „Bedienung und Oberfläche: Review des UI/UX-Designers“. Die Regeln fließen in die Oberflächen-Spezifikation vor Phase 2.

## Nicht-Ziele

Diese Punkte sind bewusst nicht Teil des Plans, damit der Umfang beherrschbar bleibt.

- **KI im Synth:** Kein API-Key, keine eingebaute KI-Funktion und keine Netzwerkanfragen nach außen. KI läuft ausschließlich über den MCP-Server.
- **Verbindung zu MidiShower:** Der Synth ist unabhängig.
- **Sampling:** Alle Klänge entstehen aus Formeln, es gibt keinen Sample-Player.
- **Feedback in Version 1:** Zyklen im Patch sind erst später erlaubt.
- **Akkord-Modus und alternative Stimmungen in Version 1:** Vorgesehen, aber nicht am Start.
- **Auslesen von Tonart oder Skala aus der DAW:** Tonart und Skala stellt der Nutzer im Plugin ein.
- **Eigener Server oder Konto-System:** Es gibt keine Cloud-Dienste des Plugins.

## Glossar: Mathe für Musiker

Die Begriffe in einem Satz, so wie sie ein Produzent hört.

| Begriff | Bedeutung |
| --- | --- |
| Formel | Eine Rechenvorschrift, die zu jedem Zeitpunkt eine Zahl liefert, wie eine frei gezeichnete Hüllkurve |
| Gauß-Kurve | Eine glockenförmige Kurve, gut für weiche Impulse wie Herzschlag und Kick |
| Sinus | Die reinste Schwingung, ein Ton ohne Obertöne |
| tanh | Ein weicher Begrenzer, der Spitzen abrundet. Je härter er getrieben wird, desto näher kommt der Sinus einem Rechteck |
| arcsin(sin(x)) | Verwandelt einen Sinus in ein Dreieck, praktisch für auf- und absteigende Arpeggios |
| 1/x-Sinus | Ein Sinus, der am Anfang rasend schnell schwingt und dann langsamer wird, ein Laser- oder Glitch-Effekt |
| Chirp | Ein Ton, dessen Höhe und Lautstärke zunehmen, wie bei der Gravitationswelle zweier verschmelzender Schwarzer Löcher |
| Minnaert-Resonanz | Die Tonhöhe einer Luftblase im Wasser: Je kleiner die Blase, desto höher der Ton |
| Phase | Wo in der Schwingung ein Oszillator gerade steht. Wer die Tonhöhe ändert, muss die Phase sauber mitführen, sonst knackt es |
| Aliasing | Störtöne, die bei zu steilen Kurven in digitalen Synths entstehen. Oversampling dämmt sie ein |
| Audio-Rate, Control-Rate | Schnelle Berechnung für den Klang selbst, langsamere für Verläufe wie Hüllkurven |
| Slot, Rolle | Ein Platz für eine Formel, und die Aufgabe, die diese Formel dort übernimmt (Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index) |
| Baustein | Eine fertige, benannte Formel mit Reglern, zum Beispiel `heartbeat()` |
| Patch-Graph | Alle Slots und ihre Verbindungen, das, was im Canvas als Knoten und Kabel erscheint |
| MCP | Ein offener Standard, über den eine KI wie Claude Programme bedienen kann, hier den Synth |
