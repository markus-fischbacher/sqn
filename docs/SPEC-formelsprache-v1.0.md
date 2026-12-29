# SQN-Formelsprache – Spezifikation v1.0

2026-12-20 · Markus Fischbacher

**Version:** 1.1.2 (21.12.2026), ergänzt um die späteren datierten Einträge unten (1.1.1 freigegeben von Maxx am 20.12.2026). Diese Spezifikation beschreibt die Sprachversion 1.

### Redaktionelle Korrektur (29.12.2026)

Angaben an den Stand des Codes angeglichen (Versionsangabe, Verweise auf Abschnitte, erledigte Arbeitspakete, „Slot löschen“). Keine Regel geändert.

### Gewichte der Kostenregel (28.12.2026)

Entscheidung E12 (`PLAN-phase5.md`): Die Stimmengrenze wird nach der Beta gelockert. Die Gewichte der schnell gewordenen Funktionen sind kleiner (Abschnitt „Rechenkosten und Stimmenzahl“). Grammatik, Klang und Budget bleiben; **kein Patch bekommt weniger Stimmen**. Bis zur Grenze der Beta klingt alles wie vorher.

### Beginn der Schwingung (24.12.2026)

Entschieden von Maxx am 24.12.2026, nach dem Hören: eine Einstellung je Patch, „Beginn der Schwingung: gleich / wechselnd“, Standard „gleich“. Die Grammatik, alle Eingänge und alle Hashes bleiben: **kein bestehender Patch ändert sich**. Regeln im Abschnitt „Filter, Unison und Ausgangsstufe“, unter der Tabelle; Dateiformat 5 (SPEC-patchformat).

### Änderungen in 1.1.2 (21.12.2026)

Slot aus (Bypass), Wunsch von Maxx am 21.12.2026. Die Grammatik, alle Eingänge und alle Hashes bleiben: **kein bestehender Patch ändert sich**, weil ein Slot ohne das Feld `bypass` an ist. Neuer Abschnitt „Slot aus (Bypass)“ unten, neues optionales Slot-Feld `bypass` (SPEC-patchformat, ohne Versionssprung) und 8 neue Host-Parameter „Slot 1 On“ bis „Slot 8 On“ (hinten angehängt).

### Änderungen in 1.1.1 (20.12.2026)

Modrad und Sustain-Pedal (Phase 2, Paket 15), entschieden von Maxx am 20.12.2026. Die Grammatik und alle bisherigen Eingänge ändern sich nicht: **kein bestehender Patch ändert sich, kein Hash ändert sich**. Ein Patch, der den neuen Namen nicht benutzt, klingt bitgleich wie vorher (ohne Pedal und ohne Rad im Spiel gibt es keinen neuen Rechenschritt, der eine Zahl ändert).

- Neuer Eingang `modwheel` (Modulationsrad, MIDI CC 1, 0 bis 1, geglättet). **Der Name ist nicht `mod`**, weil `mod(x, y)` schon eine Funktion ist und Namen von Eingängen und Funktionen einen gemeinsamen Namensraum haben (siehe „Entscheidungen (Maxx, 20.12.2026): Modrad und Sustain, 1.1.1“, Punkt 1).
- Neuer Abschnitt „Modrad und Sustain-Pedal (1.1.1)“ mit allen Regeln: Zustand „gehalten durch Pedal“ je Stimme, Verhalten in Poly, Mono und Legato, Stimmenklau, Unison, CC 120, 121 und 123, Block-Unabhängigkeit.
- Der Eingang `gate` bleibt 1, solange das Pedal eine losgelassene Taste hält. Kein bestehender Patch braucht deshalb eine Änderung, damit das Pedal funktioniert.
- Keine neuen Fehler-IDs, kein neuer Host-Parameter (die Parameterliste bleibt eingefroren), Patchformat unverändert.
- Der Ablauf-Test „Block-Unabhängigkeit“ gilt auch für Rad und Pedal.

### Änderungen in 1.1.0 (20.12.2026)

Morph-Knoten und XY-Pad (Phase 2, Paket 1, Teil A), freigegeben von Markus Fischbacher. Die Grammatik und alle bisherigen Funktionen und Eingänge ändern sich nicht: **kein bestehender Patch ändert sich, kein Hash ändert sich**. Neu sind Namen, die eine Formel lesen kann, und Knoten im Patch.

- Neuer Abschnitt „Morph-Knoten und XY-Pad (1.1.0)“ mit allen Regeln und am Ende den **Entscheidungen von Maxx**.
- Neue Eingänge `morph1` bis `morph4` (Ausgang eines Morph-Knotens), `xy` (Ausgang des XY-Pads), `xy_x` und `xy_y` (Position des Pads, 0 bis 1, geglättet).
- Zwei Morph-Verfahren: Ausgangs-Crossfade und Parameter-Morph. **Warp ist nicht Teil von 1.1** (Entscheidung Phase 2).
- Kostenregel: Die Stimmenzahl hängt nie von der Reglerstellung ab, beide Eingänge zählen voll (Abschnitt „Rechenkosten“ in der neuen Regel).
- Fehler-IDs `SQN-P036` bis `SQN-P039`. Patchformat: siehe `SPEC-patchformat-v1.0.md` (Dokument-Version 1.1.0).
- Der Plan fordert „Equal-Power **und** Phasenabgleich“; Mathe-Review Befund 11 löst den Widerspruch (gleiche Form: linear, verschiedene Formeln: Equal-Power, umschaltbar). Diese Spezifikation folgt Befund 11.

### Änderungen in 1.0.8 (20.12.2026)

Der Limiter der Ausgangsstufe ist schaltbar, entschieden von Maxx am 20.12.2026. Die Sprache selbst ändert sich nicht, kein Patch und kein Hash ändert sich.

- Neue Patch-Einstellung `limiter` (1 = an, 0 = aus, **Standard an**). Sie ist eine Einstellung des Patches wie `oversample`, **kein** Host-Parameter (die Liste der Host-Parameter bleibt eingefroren). Dateien ohne das Feld laden mit Limiter an, also verhalten sich alle bisherigen Patches und Presets wie vorher. Beim Speichern wird `limiter` nur geschrieben, wenn er **aus** ist; Dateien mit Limiter an bleiben Byte für Byte gleich.
- Aus: die Limiter-Stufe wird ganz übergangen. DC-Filter, Master, Patch-Pegel und der NaN-/Unendlich-Schutz bleiben; der Ausgang kann über 0 dBFS gehen, bleibt aber immer endlich.
- Das Umschalten im Betrieb blendet über etwa 10 ms ab (Abschnitt „Filter, Unison und Ausgangsstufe“, Zeile Limiter), damit nichts knackt.
- Oberfläche: Schalter „Limiter“ (An/Aus) im Klang-Tab; er ist ein Befehl wie jede Einstellung und lässt sich rückgängig machen.

### Änderungen in 1.0.7 (20.12.2026)

Die Rolle Note-Index, die Skalentabelle und zwei Korrekturen am Ausblenden einer abgelösten Stimme (Paket 4, Schritt c), entschieden im Auftrag von Markus Fischbacher. Die Formelsprache selbst (Grammatik, Funktionen) ändert sich nicht, kein Patch ändert sich, die Hashes von kick, bass und pad bleiben gleich.

- Neuer Abschnitt „Note-Index und Skalen (1.0.7)“: die Rolle liefert eine Stufe, die Skala macht daraus Halbtöne, das Ergebnis wirkt auf `freq`. Zwei neue Patch-Einstellungen `scale` und `scale_root` (additiv: Dateien ohne sie laden mit Chromatisch und C).
- Neue Fehler-ID `SQN-P035`: ein Note-Index-Slot darf `freq` und andere Slots nicht lesen.
- Das Ausblenden einer abgelösten Stimme (Stimmenklau, Mono-Neuanschlag, Absenken der Stimmenzahl) liegt jetzt **hinter** der 120-Hz-Weiche und dem Pan, nicht davor, und folgt einer Kosinus-Kurve statt einer Geraden (Abschnitt „Stimmen-Modi“). Vorher wurde die Stimme beim Pad mit Unison-Breite abgeschnitten, solange die Weiche noch Nachlauf hatte (Schritt etwa −33 dBFS), und die Gerade hatte am Ende einen kleinen Knick.
- Eine Korrektur an der Engine: Regler und Macros, die mit `setKnob`/`setMacro` aus einem anderen Thread gesetzt werden, kamen nie im Audio-Thread an (nur Ereignisse im Block). Sie werden jetzt zu Beginn jedes `process()`-Aufrufs übernommen, wie im Kopf von `engine.h` beschrieben.

### Änderungen in 1.0.6 (20.12.2026)

Die Kostenregel hat jetzt ihr konkretes Modell (Paket 3), entschieden im Auftrag von Markus Fischbacher. Die Sprache selbst ändert sich nicht, kein Patch ändert sich, kein Hash ändert sich.

- Der Abschnitt „Rechenkosten und Stimmenzahl“ ist neu geschrieben: Einheit, Budget, Gewichte, Aufschläge, Stimmenzahl, Ablehnung und die Grenzen des Modells.
- Die Stimmen-Obergrenze skaliert mit der Abtastrate des Hosts (Abschnitt „Abtastrate“); die Ablehnung bleibt bei 48 kHz festgelegt.
- Zwei neue Fehler-IDs: `SQN-P033` (Patch zu rechenintensiv, wird abgelehnt) und `SQN-P034` (gelb: Stimmenzahl gesenkt).
- Die Gewichte stehen in einer Tabelle im Kern (`core/src/cost.cpp`) und stammen aus Messungen an der echten Engine, nicht mehr aus dem Modell von Phase 0. Das Phase-0-Modell unterschätzte, weil seine Messung gleiche Teilausdrücke nur einmal zählte, die der Compiler zusammenfasst.

### Änderungen in 1.0.5 (20.12.2026)

Festlegungen zu Filter, Unison, Ausgangsstufe und dem automatischen Standard-Oversampling (Paket 4, Schritt b), im Auftrag von Markus Fischbacher. Die Sprache selbst ändert sich nicht. Kein Patch der Vorlagen ändert sich, außer dass `pad` wegen der neuen Unison-Startphasen und der 120-Hz-Weiche einen neuen Referenz-Hash hat (siehe `core/README.md`).

- Neuer Abschnitt „Filter, Unison und Ausgangsstufe (1.0.5)“: Filtertyp (Tiefpass, Hochpass, Bandpass), Resonanz, Unison mit Mono-Bass unter 120 Hz, DC-Filter, Master und Limiter.
- Neuer Abschnitt „Automatischer Oversampling-Faktor (1.0.5)“: Setzt ein Shaper-Slot keinen Faktor, wählt der Compiler 1-, 2- oder 4-fach nach einer festen Regel. Ein ausdrücklich gesetzter Faktor gilt immer.
- `t` und `t_off` sind in Oversampling-Slots jetzt auf der erhöhten Rate genau, nicht mehr als festgehaltene Kopie. `gate`, `freq`, `beat` und Control-Rate-Slots bleiben festgehaltene Kopien (siehe „Aliasing über dem Durchlassband“).

### Änderungen in 1.0.4 (20.12.2026)

Festlegungen zu Stimmen-Modi, Pitch-Bend, Stimmton und Patch-Tausch (Paket 4, Schritt a), entschieden im Auftrag von Markus Fischbacher. Die Sprache selbst ändert sich nicht, kein Patch ändert sich.

- Neuer Abschnitt „Stimmen-Modi und Eingänge (1.0.4)“: was `t`, `t_off`, `gate`, `note`, `vel` und `freq` in Poly, Mono und Legato bedeuten.
- `freq` ändert sich jetzt innerhalb eines Blocks (Pitch-Bend, Glide). Ein Shaper-Slot, der `freq` in `tanh` oder `clamp` verwendet, bekommt dafür ADAA, wie bei jedem veränderlichen Eingang.
- `mtof` und `ftom` lesen den Stimmton A4 der Engine zur Laufzeit und werden nie vorab ausgerechnet (auch nicht mit konstantem Argument).
- Der Patch-Tausch ist von der Block-Unabhängigkeit ausgenommen (Abschnitt „Block-Unabhängigkeit und Patch-Tausch“).

### Änderungen in 1.0.3 (20.12.2026)

Stabile Fehler-IDs und der Fehlerkatalog, entschieden im Auftrag von Markus Fischbacher (Paket 2, Schritt d). Die Sprache selbst ändert sich nicht, kein Patch ändert sich.

- Alle Fehler des Kerns haben jetzt IDs im Format `SQN-P` plus drei Ziffern (`SQN-P014`). Die alten Kennungen E101 bis E125 entfallen (Zuordnung im neuen Abschnitt „Fehler-IDs“). Weil manche alten Kennungen mehrere verschiedene Fälle hatten, sind es jetzt 32 statt 19 Kennungen.
- Der Fehlerkatalog steht in einer Datei (`core/errors/errors.json`). Daraus entstehen die Hilfeseiten (`docs/help/de/errors/`, `docs/help/en/errors/`) und die Tabelle im Kern. Ein Test prüft, dass jedes Beispiel seine ID auslöst.
- Der Kern liefert nur ID, Position und Werte für die Platzhalter. Die Texte in Deutsch und Englisch stammen aus dem Katalog.
- Die Grenze von 4096 Zeichen hat eine eigene ID (`SQN-P018`), getrennt von „zu viele Teile“ (`SQN-P019`).

### Änderungen in 1.0.2 (20.12.2026)

Festlegungen zu den Operatoren mit Zustand, entschieden von Markus Fischbacher. Kein Patch ändert sich, weil bisher keine Formel diese Operatoren nutzt. Details im neuen Abschnitt „Operatoren mit Zustand“.

- `integ` startet bei genau 0, `integ(1)` ist die Zeit seit dem Notenstart.
- `delay`: höchstens 0,1 s in Audio-Rate-Slots (Osc, Shaper), 1 s in Control-Rate-Slots, bei jeder Samplerate. Der Speicher wird für die höchste unterstützte Samplerate (192 kHz) berechnet, damit ein Patch nie von der aktuellen Samplerate abhängt.
- `smooth`: Zeitkonstante, startet beim ersten Eingangswert. `hold`: klassisches Sample-and-Hold bei steigender Flanke.
- Legato: Operatoren mit Zustand laufen weiter. Fehler-IDs: `SQN-P026` (mehr als 16) und `SQN-P032` (Delay-Grenze), seit 1.0.3.
- Die Grenze von 16 Operatoren ist gemessen (Abschnitt „Grenzen“): Die Kostenregel muss sie mitzählen.

### Änderungen in 1.0.1 (19.12.2026)

Klarstellungen zur Funktionsbibliothek, entschieden von Markus Fischbacher. Kein Patch ändert sich, weil bisher keine Formel diese Funktionen nutzt.

- `ramp` ist aus der Sprache gestrichen. `clamp` und `smoothstep` decken den Zweck ab.
- `saw` startet bei 0 (Abschnitt „Klarstellungen zur Funktionsbibliothek“).
- A4 für `mtof` und `ftom` ist eine Einstellung des Plugins, Standard 440 Hz.
- Festgelegt: `sign(0)`, `frac` bei negativen Zahlen, `gauss`, `smoothstep` mit `b ≤ a`, `x` im Shaper, Form von `tri` und `sqr`.

**Status:** Freigegeben am 19.12.2026 von Markus Fischbacher. Alle Entscheidungen getroffen.

## Zweck und Geltungsbereich

Diese Spezifikation legt die Sprachversion 1 der SQN-Formelsprache fest: Zeichen, Grammatik, Eingänge, Funktionen, Einheiten je Rolle und die Rechenregeln aus dem Mathe-Review. Sie ist das Phase-0-Ergebnis, auf dem Parser, Prüfer und Bytecode aufbauen, und seit dem 19.12.2026 freigegeben.

- **Quellen:** PLAN.md (Abschnitte Formelsprache, Engine und Rollen-Slots, Mathematik-Review, Host-Review, Redakteurs-Review) und CLAUDE.md, Stand 19.12.2026.
- **Stand der Entscheidungen:** Alle Vorschläge des Entwurfs (früher als Annahme gekennzeichnet) sind am 19.12.2026 bestätigt und gelten als Regeln. Der Abschnitt „Entscheidungen“ listet sie. Alle Entscheidungen sind getroffen.
- **Warum jetzt:** Jede spätere Änderung an der Sprache bricht gespeicherte Patches und braucht eine Migration. Deshalb wird alles, was Patches betrifft, vor dem ersten Code festgelegt.
- **Sprache der Endfassung:** Die deutsche Fassung ist gültig (entschieden am 19.12.2026). Eine englische Übersetzung entsteht erst bei Bedarf, spätestens vor dem ersten öffentlichen Release; sie liegt in `en/SPEC-formula-language-v1.0.md`.

## Begriffstabelle

Ein Begriff pro Sache, gleich in Oberfläche, Hilfe, Doku, MCP und Code. Die Tabelle beseitigt die Doppelungen, die der Redakteurs-Review gefunden hat (Regler, Pool-Regler, Konstante, Parameter; Baustein, Knoten, Slot; „Takt“ für drei Dinge). 

| Deutsch | Englisch | Bedeutung | Nicht verwenden für |
|---|---|---|---|
| Formel | formula | Der Text in einem Slot, der pro Moment eine Zahl liefert | Baustein |
| Ausdruck | expression | Ein Teil einer Formel, der einen Wert hat (`k1 * sin(ph)`) | — |
| Formelsprache | formula language | Die Regeln, nach denen Formeln geschrieben werden | Skript, Code |
| Sprachversion | language version | Ganze Zahl im Patch, die sagt, nach welcher Version eine Formel gelesen wird | Format-Version des Patches |
| Slot | slot | Einer der 8 Plätze der Engine, mit einer Formel und einer Rolle | Knoten, Baustein |
| Rolle | role | Die Aufgabe eines Slots, die festlegt, was seine Zahl bedeutet: Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index | Typ |
| Baustein | block | Fertige, benannte Formel mit Metadaten, in einer Formel aufgerufen wie eine Funktion (`heartbeat()`) | Slot, Knoten |
| Funktion | function | Eingebaute Rechenvorschrift der Sprache (`sin`, `clamp`, `mtof`) | Baustein |
| Operator mit Zustand | stateful operator | Eingebaute Funktion mit Gedächtnis pro Stimme (Integrator, Verzögerung, Glättung) | — |
| Eingang | input | Vorgegebener Name mit Wert, den jede Formel lesen kann (`t`, `beat`, `note`) | Variable, Parameter |
| Konstante | constant | Zahl, die du in eine Formel tippst | Regler |
| Regler | knob | Einer der 64 automatisierbaren Pool-Regler `k1` bis `k64`, den eine Formel liest; eine getippte Zahl wird nicht von selbst zum Regler | Pool-Regler, Parameter, Konstante |
| Macro | macro | Einer der 8 Regler `m1` bis `m8`, den jede Formel als Quelle nutzen kann | Regler |
| Parameter | parameter | Was die DAW sieht und automatisiert (Regler, Macros, XY, feste Parameter) | Regler, Konstante |
| Slot-Ausgang | slot output | Wert eines anderen Slots, gelesen als `s1` bis `s8` | Kabel |
| Verkettung | chaining | Ein Slot liest den Ausgang eines Slots mit kleinerer Nummer | Feedback |
| Knoten | node | Element im Patch-Canvas (Slot, Morph, Macro, Output) | Slot, Baustein |
| Morph-Knoten | morph node | Knoten im Patch, der zwei Slots stufenlos überblendet (`morph1` bis `morph4`) | Slot, Baustein |
| XY-Pad | XY pad | Knoten im Patch, der vier Eingänge (A bis D) nach der Position des Pads mischt | Morph-Knoten |
| Morph-Position | morph position | Wert 0 bis 1 eines Morph-Knotens: 0 = nur Eingang A, 1 = nur Eingang B | Macro |
| Crossfade | crossfade | Überblenden der **Ausgänge** zweier Slots; beide rechnen | Parameter-Morph |
| Parameter-Morph | parameter morph | Überblenden der **Reglerwerte** zweier Slots gleicher Form; es rechnet nur eine Formel | Crossfade |
| Kabel | cable | Sichtbare Verbindung zwischen Knoten im Canvas | — |
| Rechenrate schnell / langsam | compute rate fast / slow | In der Oberfläche für Audio-Rate und Control-Rate | Takt |
| Audio-Rate, Control-Rate | audio rate, control rate | Fachbegriffe in Doku und Code für dieselbe Sache | — |
| Beat | beat | Position im Song in Schlägen (Viertelnoten), Eingang `beat` | Takt, Schlag |
| Takt | bar | Musikalischer Takt, Eingang `bar` | Rechenrate, Beat-Zähler |
| Phase | phase | Wo eine Schwingung gerade steht, in Umdrehungen von 0 bis 1 | Winkel, Grad |
| Umdrehung | turn | Einheit der Phase: 1 Umdrehung ist eine volle Schwingung | Radiant |
| Halbton | semitone | Einheit für Tonhöhe und Tonhöhenabstand | — |
| Notennummer | note number | MIDI-Tonhöhe, 69 = A4 = 440 Hz, auch mit Nachkommastellen | Notenindex |
| Notenindex | note index | Stufe in Skala oder Akkord, ganze Zahl | Notennummer |
| Stimme | voice | Eine klingende Note mit eigener Zeit und eigenem Zustand | Unison-Stimme ist auch eine Stimme |
| Prüfer | validator | Teil des Compilers, der Grenzen, Verkettung und Raten prüft | Parser |
| Programm | program | Fertig übersetzter, unveränderlicher Bytecode, der in den Audio-Thread wechselt | Patch |
| Fehlerkennung | error ID | Kennung einer Meldung im Fehlerkatalog, zum Beispiel `SQN-P012` | — |
| Statusanzeige | status indicator | Grün, gelb oder rot pro Slot | — |
| Totale Funktion | total function | Liefert für jede Eingabe eine endliche Zahl | — |
| Kreisabstand | wrapped distance | Abstand auf einem Kreis, immer von −0,5 bis 0,5 | — |
| Klemmen | clamp | Einen Wert auf einen Bereich begrenzen | Abschneiden (truncate) |

## Syntax und Semantik

Eine Formel ist genau ein Ausdruck ohne Schleifen, Rekursion, Zuweisungen oder eigene Funktionen. Dadurch ist der Rechenaufwand pro Sample vor dem Abspielen bekannt, und weder du noch ein MCP-Client kann den Audio-Thread ausbremsen.

### Weg einer Formel

1. Du tippst den Text im Formeleditor (UI-Thread).
2. Der Parser baut daraus einen Syntaxbaum. Ein Fehler zeigt Kennung, Position und einen Korrekturvorschlag.
3. Der Prüfer kontrolliert Grenzen, Namen, Verkettung (nur kleinere Slot-Nummern) und Raten.
4. Der Compiler übersetzt in Bytecode. Neue Zahlen bekommen keinen Regler.
5. Das fertige Programm wechselt lock-free in den Audio-Thread. Bei einem Fehler klingt das alte Programm weiter.

### Zeichen und Zahlen

- **Zeichensatz:** Nur ASCII, damit keine Tottasten oder AltGr nötig sind (Host-Review). Leerzeichen und Zeilenumbrüche sind beliebig.
- **Klammern:** Nur runde Klammern `( )`. Eckige und geschweifte Klammern sind Fehler.
- **Zahlen:** Immer Dezimalpunkt, nie Komma (`0.5`). Das Komma trennt nur Argumente. Exponentschreibweise `1e-3` ist erlaubt. Eine Zahl braucht eine Ziffer vor dem Punkt (`0.5`, nicht `.5`), die Fehlermeldung schlägt die Korrektur vor.
- **Namen:** Kleinbuchstaben, Ziffern und `_`, Groß- und Kleinschreibung zählt. Alle Namen von Eingängen und Funktionen sind reserviert.
- **Kommentare:** Keine in Version 1. Sie lassen sich später ohne Migration ergänzen.

### Grammatik

```
formula    = expr
expr       = compare
compare    = additive [ ("<" | "<=" | ">" | ">=" | "==" | "!=") additive ]
additive   = term { ("+" | "-") term }
term       = unary { ("*" | "/" | "%") unary }
unary      = ["-" | "+"] power
power      = primary [ "^" unary ]
primary    = number | name | call | "(" expr ")"
call       = name "(" [ expr { "," expr } ] ")"
```

### Vorrang der Operatoren

| Stufe (hoch zuerst) | Operatoren | Regel |
|---|---|---|
| 1 | `^` | Rechts gebunden: `2^3^2` = `2^(3^2)` = 512 |
| 2 | Vorzeichen `-` `+` | `-2^2` = `-(2^2)` = −4, wie in der Mathematik |
| 3 | `*` `/` `%` | Links gebunden. `%` ist dasselbe wie `mod()` (Rest mit Rundung nach unten) |
| 4 | `+` `-` | Links gebunden |
| 5 | `<` `<=` `>` `>=` `==` `!=` | Liefern 1 oder 0, nicht verkettbar |

Vergleiche sind nötig, weil der Plan stückweise Formeln (Achterbahn) und Schwellen vorsieht, aber keine Bedingung nennt. Entschieden: `select(c, a, b)` liefert a, wenn c ≥ 0,5 ist, sonst b. Beide Zweige werden immer berechnet, damit der Aufwand fest bleibt.

### Eingänge

| Name | Bedeutung | Einheit | Genauigkeit |
|---|---|---|---|
| `t` | Zeit seit Notenstart | Sekunden | doppelt |
| `t_off` | Zeit seit dem Loslassen, 0 solange gehalten | Sekunden | doppelt |
| `gate` | Taste gehalten | 1 oder 0 | — |
| `beat` | Songposition (interner Zähler bei gestopptem Transport) | Beats | doppelt |
| `beat_frac` | Nachkommaanteil von `beat` | 0 bis 1 | einfach |
| `bar` | Position im Takt | 0 bis Taktlänge in Beats. Taktart aus der DAW, wenn alle Pflicht-DAWs sie zuverlässig melden, sonst im Plugin eingestellt | einfach |
| `note` | Gespielte Note | Notennummer | einfach |
| `freq` | Grundfrequenz einschließlich Pitch-Bend | Hz | einfach |
| `vel` | Anschlagstärke | 0 bis 1 | einfach |
| `sr` | Samplerate des Slots nach Oversampling | Hz | — |
| `ph` | Phase, nur in Osc-Slots | Umdrehungen 0 bis 1 | doppelt |
| `x` | Eingangssignal, nur in Shaper-Slots. Ausgang des nächsten Osc- oder Shaper-Slots darunter, 0 wenn keiner da ist | −1 bis 1 | einfach |
| `k1`–`k64` | Regler | Bereich je Regler | einfach |
| `m1`–`m8` | Macros | 0 bis 1 | einfach |
| `s1`–`s8` | Slot-Ausgänge, nur kleinere Slot-Nummern | Einheit der Rolle des Quellslots | einfach |
| `morph1`–`morph4` | Ausgang eines Morph-Knotens, nur wenn dessen Lage kleiner ist als der lesende Slot (Abschnitt „Morph-Knoten und XY-Pad“) | Einheit der Rolle der Knoten-Eingänge | einfach |
| `xy` | Ausgang des XY-Pads, gleiche Regel wie `morph1` | wie bei `morph1` | einfach |
| `xy_x`, `xy_y` | Position des XY-Pads, geglättet (nicht der rohe Host-Wert) | 0 bis 1 | einfach |
| `modwheel` | Modulationsrad (MIDI CC 1), geglättet, gilt für alle Stimmen gleich (Abschnitt „Modrad und Sustain-Pedal“) | 0 bis 1 | einfach |
| `pi`, `tau`, `phi`, `e` | Konstanten | — | doppelt |

### Funktionsbibliothek (Kern)

Jede Funktion ist total: Sie liefert für jede Eingabe eine endliche Zahl (Regeln im Abschnitt „Rechenregeln und die 15 Stolpersteine“). Name, Rollen, Einheit, Bereich, Beispiel und Satz auf Deutsch und Englisch stehen in den Metadaten, aus denen Referenz, Tooltips und MCP erzeugt werden.

| Gruppe | Funktionen |
|---|---|
| Grundrechnung | `abs` `sign` `min` `max` `clamp(x, lo, hi)` `floor` `ceil` `round` `frac` `mod(x, y)` `select(c, a, b)` |
| Potenz und Log | `pow(x, y)` und `^`, `exp` `exp2` `log` `log2` `sqrt` |
| Trigonometrie in Umdrehungen | `sin1` `cos1` (eine Umdrehung = eine Periode) |
| Trigonometrie in Radiant | `sin` `cos` `tan` `arcsin` `arccos` `arctan` `tanh` |
| Wellen in Umdrehungen | `tri` `saw` `sqr(ph, breite)` `wrapdist(x, c)` (Kreisabstand) |
| Kurven | `smoothstep(a, b, x)` `gauss(d, breite)` |
| Musik | `mtof(n)` (Notennummer zu Hz, A4 ist eine Plugin-Einstellung, Standard 440 Hz), `ftom(f)`, `db(x)` (dB zu linear) |
| Mit Zustand | `integ(x)` (Integrator, Ersatz für `∫ x dt`), `delay(x, sek)`, `smooth(x, sek)`, `hold(x, trig)` |
| Bausteine | Aufruf wie Funktionen, z. B. `heartbeat(...)`, Argumente laut Metadaten |

`round` rundet halbe Werte von null weg. Das muss festliegen, weil `round(0.5)` sonst je nach Bibliothek 0 oder 1 liefert.

#### Klarstellungen zur Funktionsbibliothek (1.0.1)

| Funktion | Festlegung | Warum |
|---|---|---|
| `sign(x)` | −1, 0 oder 1; `sign(0)` = 0 | Die übliche Definition, und 0 bleibt neutral |
| `frac(x)` | `x − floor(x)`, immer 0 bis 1; `frac(−0,25)` = 0,75 | Wie `mod(x, 1)`, damit beide dasselbe liefern |
| `tri(x)` | Eingang in Umdrehungen. 0 bei 0, +1 bei 0,25, 0 bei 0,5, −1 bei 0,75 | Gleiche Phasenlage wie `sin1`, und sie folgt `arcsin(sin)` aus dem Plan |
| `saw(x)` | `2·frac(x + 0,5) − 1`. 0 bei Phase 0, steigt bis kurz vor 0,5 auf +1, springt auf −1, steigt zurück auf 0 | Kein Sprung am Notenanfang, gleiche Phasenlage wie `sin1` und `tri` |
| `sqr(x, breite)` | +1 solange `frac(x)` kleiner als `breite` ist, sonst −1; `breite` wird auf 0 bis 1 begrenzt | Pulsbreite einstellbar, 0,5 ist ein normales Rechteck |
| `gauss(d, breite)` | `exp(−0,5·(d/breite)²)`, Spitze 1, `breite` ist die Standardabweichung. `breite` 0 folgt der Divisionsregel | Die übliche Glockenkurve, die Spitze bleibt bei 1 |
| `smoothstep(a, b, x)` | Bei `a == b` eine harte Stufe bei `a`, bei `b < a` die fallende Kurve (Divisionsregel) | Nie ein Fehler oder NaN, und beide Richtungen sind brauchbar |
| `mtof`, `ftom` | A4 ist eine Einstellung des Plugins (Name „Stimmton A4“), Standard 440 Hz, keine Eingabe der Formel | Ein Stimmton gilt für das ganze Instrument, nicht für eine einzelne Formel |

`tri`, `saw` und `sqr` sind einfache (naive) Kurven und nicht bandbegrenzt. Bandbegrenzte Wellen gibt es als eingebaute Funktionen seit Sprachversion 2 (`SPEC-formelsprache-v2.0.md`, 23.12.2026).

### Verkettung und Raten

- Slot n liest nur `s1` bis `s(n−1)`. Ein Verweis auf den eigenen oder einen höheren Slot ist ein Prüferfehler.
- Osc und Shaper rechnen in Audio-Rate, alle anderen Rollen in Control-Rate. Die Control-Rate ist eine feste Blockgröße, etwa 32 Samples.
- Liest ein Audio-Rate-Slot einen Control-Rate-Slot, wird linear über den Block interpoliert. Ohne Interpolation entstehen hörbare Stufen.
- Meldet ein Baustein eine höhere Frequenz, als die Rate des Slots tragen kann, hebt der Prüfer den Slot auf Audio-Rate und zeigt eine gelbe Warnung (Befund 8).

**Pitch zu Osc:** Jeder Osc-Slot wählt einen Pitch-Slot als Quelle. Dessen Halbtöne werden zur Note addiert, in Hz umgerechnet und zur Phase `ph` aufintegriert. Ohne Auswahl gilt die Note plus Pitch-Bend.

**Rechengenauigkeit:** Der Interpreter rechnet in einfacher Genauigkeit (schneller, SIMD). Zeit, Beat und Phase sind doppelt genau. Die Messung in Phase 0 bestätigt das.

### Grenzen

Pro Slot gelten diese Grenzen (entschieden am 19.12.2026):

- Höchstens 256 Knoten im Syntaxbaum, Verschachtelungstiefe 32, 32 Zwischenwerte und 4096 Zeichen.
- Höchstens 16 Operatoren mit Zustand pro Slot (Fehler `SQN-P026`), weil jeder Speicher pro Stimme belegt. Gemessen am Produktcode (32 Stimmen, 16 Operatoren in jedem Slot, 25-Prozent-Budget): 1,2-faches Budget bei einem realistischen Slot-Mix, 1,5-faches bei 8 Osc-Slots und 3,0- bis 3,1-faches bei 1 Osc plus 7 Shapern. Die Grenze von 16 schützt also das Rechenbudget nicht. Die Kostenregel zählt Operatoren mit Zustand deshalb mit.
- Ein Aufruf mit falscher Argumentzahl oder unbekanntem Namen ist ein Parserfehler mit Vorschlag des nächsten passenden Namens.

**Warum diese Grenzen:** Sie begrenzen die Übersetzungszeit von Parser und Compiler, nicht die Rechenlast. Die Messung am schlimmsten Fall hat gezeigt, dass die Tiefe keine Rechenzeit kostet und eine Formel mit 256 Knoten höchstens etwa 8 Zwischenwerte braucht. Die Rechenlast steuert die Kostenregel im nächsten Abschnitt.

### Operatoren mit Zustand (1.0.2)

`integ(x)`, `delay(x, sek)`, `smooth(x, sek)` und `hold(x, trig)` haben ein Gedächtnis, und zwar pro Stimme und pro Slot. Sie werden nie vorab ausgerechnet, auch nicht bei konstanten Argumenten. In `select` werden beide Zweige berechnet, deshalb läuft auch der Zustand im nicht gewählten Zweig weiter. Der Zeitschritt ist 1 durch die Rate des Slots (Audio-Rate, Rate nach Oversampling oder Abstand der Control-Ticks), darum klingt eine Formel bei jeder Samplerate gleich.

| Regel | Festlegung | Warum |
|---|---|---|
| Notenstart | Jede neue Note beginnt mit leerem Zustand: `integ` bei 0, `delay` leer, `smooth` und `hold` ohne Vorgeschichte. Eine Stimme, die abgewürgt wird, behält ihren Zustand während der 2 ms Ausblendung, die neue Note bekommt frischen Zustand | Jede Note klingt gleich, egal was vorher gespielt wurde |
| `integ(x)` | Summe von `x` mal Zeitschritt, begrenzt auf ±10 000, Zustand in doppelter Genauigkeit. Der Ausgang ist die Summe vor dem Addieren des aktuellen `x`, er beginnt also genau bei 0 und `integ(1)` ist die Zeit seit dem Notenstart | Der Wert ist die Fläche unter der Kurve seit dem Notenstart, und er passt zu `t` |
| `delay(x, sek)` | `x` von vor `sek` Sekunden, mit Interpolation zwischen den Samples. `sek` ist auf 0 bis 0,1 s in Audio-Rate-Slots und 0 bis 1 s in Control-Rate-Slots begrenzt, bei jeder Samplerate. Am Anfang liefert er 0, bis genug Samples da sind | Die Grenze in Sekunden hält Patches zwischen Sampleraten gleich. Länger als 0,1 s braucht bei Audio-Rate zu viel Speicher pro Stimme |
| Speicher von `delay` | Der Ring wird für die höchste unterstützte Samplerate (192 kHz) mal Oversampling-Faktor berechnet, nicht für die aktuelle Rate. Pro Stimme und Patch sind höchstens 262 144 Werte (1 MiB) erlaubt, sonst Fehler `SQN-P032`. Das sind 13 Delays in Osc-Slots, 3 in einem 4-fach-Shaper, 1 in einem 8-fach-Shaper, oder alle 128 Delays eines Patches in Control-Rate-Slots. Ein Patch ist damit bei jeder Samplerate gleich gültig. Speicher gibt es für 64 Stimmen (32 klingende plus bis zu 32 ausblendende); Patches mit Delay begrenzen die Stimmenzahl auf 32. Höchstens 64 MiB pro Plugin-Instanz | Der Audio-Thread darf nie Speicher anfordern, und ein Patch darf nicht allein wegen der Samplerate des Hosts ungültig werden. Mehr als 32 klingende Stimmen gibt es im Produkt nicht, jede Note, die eine Stimme verdrängt, hinterlässt für 2 ms eine ausblendende |
| `smooth(x, sek)` | Tiefpass erster Ordnung. `sek` ist die Zeitkonstante: Nach `sek` Sekunden hat der Ausgang 63 % einer Stufe erreicht, nach 3 mal `sek` etwa 95 %. `sek` kleiner oder gleich 0 reicht `x` unverändert durch. Der Ausgang startet beim ersten Eingangswert | Die 63-%-Regel ist die übliche Bedeutung einer Zeitkonstante. Der Start beim ersten Wert verhindert ein Hochgleiten von 0 am Notenanfang |
| `hold(x, trig)` | Klassisches Sample-and-Hold: Steigt `trig` durch 0,5, wird `x` übernommen und bis zur nächsten steigenden Flanke gehalten. Vor der ersten Flanke ist der Wert 0. Ist `trig` schon im ersten Sample hoch, zählt das als Flanke | Gleiche Schwelle wie bei `select`, und der Wert bleibt zwischen den Flanken ruhig |
| Legato | Ohne neuen Anschlag laufen alle Zustände weiter (umgesetzt in 1.0.4, siehe „Stimmen-Modi und Eingänge“) | Ein Legato-Übergang ist keine neue Note, also gibt es keinen Neustart |
| Fehler-IDs | `SQN-P026` (mehr als 16 Operatoren in einem Slot) und `SQN-P032` (Delay-Speicher des Patches zu groß) | Seit 1.0.3 im Format `SQN-P012`, siehe „Fehler-IDs“ |

### Stimmen-Modi und Eingänge (1.0.4)

Die Engine kennt drei Modi. Einstellungen (Plugin, nicht Formel): Modus, Glide-Zeit in Sekunden (0 bis 10, 0 = aus), Pitch-Bend-Bereich in Halbtönen (0 bis 24, Standard 2), Stimmton A4 (400 bis 480 Hz, Standard 440), Stimmenzahl (1 bis 32, Standard 16). Alle Einstellungen gelten ab dem nächsten Block, nie mitten in einem Block.

| Eingang | Poly | Mono | Legato |
|---|---|---|---|
| `t` | Sekunden seit dem Anschlag der Stimme | wie Poly: jede neue Taste startet die Stimme neu, `t` beginnt bei 0 | läuft bei einem überlappenden Anschlag **weiter**, neu bei 0 nur wenn vorher keine Taste gehalten war |
| `t_off` | 0 solange gehalten, danach Sekunden seit dem Loslassen | wie Poly (die abgelöste Stimme blendet in 2 ms aus) | bleibt 0 bei einem überlappenden Anschlag und beim Zurückfallen auf eine noch gehaltene Taste, zählt erst nach dem Loslassen der letzten Taste |
| `gate` | 1 solange die Taste gehalten wird | 1 solange irgendeine Taste gehalten wird, Neustart der Stimme bei jedem Wechsel | bleibt 1 solange irgendeine Taste gehalten wird, auch beim Wechsel |
| `note`, `vel` | Taste und Anschlagstärke | die der gerade klingenden Taste | `note` wechselt beim Übergang **sofort** auf die neue Taste (`freq` gleitet), `vel` behält den Wert der Note, die die Stimme gestartet hat (kein Sprung in Amp-Formeln, kein Knacken) |
| `freq` | Grundfrequenz mit Pitch-Bend | wie Poly | gleitet in der Glide-Zeit zur neuen Tonhöhe |
| Zustand (`integ`, `delay`, `smooth`, `hold`) | leer bei jedem Anschlag | leer bei jedem Anschlag (neue Stimme) | läuft beim Übergang weiter, leer nur beim ersten Anschlag nach Stille |

- **Mono:** eine Stimme (mit Unison, alle Unison-Stimmen zählen als eine), letzte Taste gewinnt. Gehaltene Tasten liegen auf einem Stapel. Wird die klingende Taste losgelassen und eine andere ist noch gehalten, klingt diese (neu angeschlagen, mit ihrer eigenen Anschlagstärke). Wird eine nicht klingende Taste losgelassen, verlässt sie nur den Stapel. Wird die letzte Taste losgelassen, beginnt die Release-Phase (`gate` = 0). Kein Glide.
- **Legato:** wie Mono, aber ein Anschlag bei gehaltener Taste (und das Zurückfallen auf eine gehaltene Taste) startet keine neue Note. Die Stimme spielt weiter und gleitet in der Glide-Zeit zur neuen Tonhöhe (konstante Zeit, geradlinig in Halbtönen, unabhängig vom Intervall). Der erste Anschlag nach Stille gleitet nicht. Klingt eine Stimme nur noch nach (Taste losgelassen), startet ein neuer Anschlag eine neue Stimme, weil es nichts gibt, woran man bindet.
- **Poly:** jede Taste bekommt eigene Stimmen, die ältesten weichen bei der Stimmengrenze mit 2 ms Ausblenden (genau 2 ms in Samples, unabhängig von der Blockgröße). Glide gilt nicht.
- **Ende einer losgelassenen Stimme (E11, 27.12.2026):** Eine losgelassene Stimme endet, wenn ihr Amp `32/48000` Sekunden lang (etwa 0,67 ms; 32 Samples bei 48 kHz, 64 bei 96 kHz) unter 0,00001 war, frühestens 10 ms nach dem Loslassen, spätestens nach 30 Sekunden. **Warum in Sekunden:** Bei einer festen Sample-Zahl endete sie bei hohen Raten früher, und ein Klang, dessen Amp zwischen zwei Schritten zugeht, verlor bei 96 kHz seinen Ausklang.
- **Stimmen-Vorrat (E10, 27.12.2026):** Das Plugin hat 64 Stimmen: 32 klingende plus bis zu 32 ausblendende. Sind alle belegt und eine neue Note braucht eine, wird die älteste ausblendende Stimme sofort abgeschnitten (ohne Rest ihrer Ausblendung); eine klingende Stimme trifft das nie. **Warum:** Jede ausblendende Stimme rechnet 2 ms weiter. Ohne feste Grenze stapeln sich bei sehr vielen Anschlägen im selben Augenblick so viele, dass ein Block länger rechnet als er dauert. Der Schnitt kann knacken, tritt aber erst auf, wenn innerhalb von etwa 2 ms (beim Wechsel ganzer Patches 10 ms) mehr Stimmen verdrängt werden, als neben den klingenden Platz haben (bei 32 klingenden also mehr als 32).
- **Ausblenden (1.0.7):** Die Verstärkung ist `0,5 + 0,5·cos(π·k/L)` mit `k` = Anzahl der schon ausgeblendeten Samples und `L` = Länge in Samples (96 bei 48 kHz): 1 am ersten Sample, Steigung 0 an beiden Enden (kein Knick). Sie wirkt auf den **Ausgang der Stimme**, hinter Unison-Weiche und Pan. Grund: Die 120-Hz-Weiche hat einige Millisekunden Nachlauf; blendete man vor ihr aus und gäbe die Stimme am Ende der Ausblendung frei, würde dieser Nachlauf abgeschnitten (Schritt von etwa −33 dBFS beim Pad). Stimmen, die nicht ausgeblendet werden, bleiben bitgleich (der Faktor 1,0 ändert keine Zahl).
- **Moduswechsel** gelten ab dem nächsten Block. Der Tastenstapel wird beim Wechsel geleert. Stimmen, die vorher gehalten wurden, werden von ihrer eigenen Taste losgelassen wie in Poly.
- **Pitch-Bend** (−1 bis +1 mal Bereich) wird mit etwa 5 ms geglättet, damit es nicht knistert. `freq` enthält ihn; auch ein Osc-Slot mit Pitch-Slot als Quelle bekommt ihn (Note + Bend + Halbtöne des Pitch-Slots). Der Bend gilt für alle Stimmen gleich.
- **Stimmton A4:** `freq` ist `A4 · 2^((Note + Bend − 69) / 12)`, und `mtof`/`ftom` verwenden dasselbe A4. Ändert man A4 während des Spielens, springt die Tonhöhe sofort (kein Glätten, weil es eine Einstellung ist und keine Spielgeste).
- **Takt-Zähler:** `beat` ist die Songposition des Hosts, solange der Transport läuft. Steht der Transport, läuft ein interner Zähler im zuletzt bekannten Tempo (ohne bekanntes Tempo 120 BPM) weiter und rastet auf die Host-Position ein, sobald der Transport startet oder die Position springt. Das Aufnahme-Flag des Hosts wird nie benutzt. **Ausnahme Standalone-App** (Maxx, 21.12.2026): Die App hat keinen Host, ihr eigener Transport ist der einzige. Dort friert „Stopp“ `beat`, `beat_frac` und `bar` ein, bis „Start“ (setzt auf 0) gedrückt wird; die App öffnet mit laufendem Transport. Im Plugin gilt weiter die Regel oben. Die Sprachversion bleibt 1: Das ändert keine Formel-Bedeutung und kein Patchformat, nur das Transportverhalten der App (die Versionsregel verlangt eine Migration nur für geänderte Formelsemantik). `bar` läuft von 0 bis zum Zähler der Taktart (Standard 4).

#### Block-Unabhängigkeit und Patch-Tausch

Der Klang darf nicht davon abhängen, in welche Blöcke der Host die Zeit zerlegt: derselbe Notenverlauf gibt bitgleiche Ausgabe bei Blockgröße 1, 128 oder 2048 (Test mit zufälligen Blöcken). Das gilt für Noten (sampleexakt innerhalb des Blocks), Pitch-Bend, Modrad, Sustain-Pedal, Glide, Modi, Stimmenklau und Beat-Zähler. **Ausgenommen ist der Patch-Tausch:** er geschieht am Anfang des nächsten `process()`-Aufrufs. Der Grund: Ein Tausch kommt aus einer Änderung in der Oberfläche, nicht aus der Zeitleiste des Hosts, und es gibt keinen „richtigen“ Sample, an dem eine Bedienung stattfinden müsste. Beim Laden eines Projekts wird der Patch vor dem ersten Block gesetzt, deshalb bleibt ein Bounce identisch. Laufende Stimmen behalten ihren alten Patch bis zum Ende, neue Noten nutzen den neuen.

### Modrad und Sustain-Pedal (1.1.1)

Zwei Spielhilfen, die fast jede Tastatur hat. Beide kommen als MIDI-Controller (CC) vom Host oder vom Gerät. Sie sind **keine Host-Parameter** (die Liste ist eingefroren) und stehen nicht im Patch: Sie sind eine Spielgeste, wie die Tasten selbst.

#### Modrad: Eingang `modwheel`

| Teil | Festlegung | Warum |
|---|---|---|
| Quelle | MIDI CC 1, Wert 0 bis 127, abgebildet auf 0 bis 1 (`Wert / 127`). **Nur das MSB**; CC 33 (LSB) wird in 1.1.1 ignoriert | 127 Stufen genügen, weil die Glättung die Stufen verwischt (nächste Zeile). Fast kein Gerät sendet das LSB. Wer mehr braucht, bekommt es später, ohne dass ein Patch sich ändert |
| Glättung | Tiefpass erster Ordnung, **10 ms Zeitkonstante, je Ausgabe-Sample** gerechnet, mit derselben Formel wie die Morph-Regler: `s += (ziel − s) · (1 − e^(−1/(0,010 · sr)))` | Ein Rad springt in Stufen von 1/127. Ohne Glättung hörst Du jede Stufe als feines Knistern („Zipper-Rauschen“), wenn das Rad einen Filter oder eine Lautstärke steuert. Je Sample gerechnet bleibt der Klang unabhängig von der Blockgröße |
| Geltung | **Global**: ein Wert für alle Stimmen und alle MIDI-Kanäle (Omni). Es gibt **einen** Glättungszustand, nicht einen je Stimme | Eine Hand, ein Rad. Neue Stimmen sehen sofort den aktuellen geglätteten Wert, ohne bei 0 zu beginnen (sonst klänge jede Note beim Anschlag anders, wenn das Rad oben steht). Kanal-Trennung gehört zu MPE und kommt später |
| Wertebereich | 0 bis 1, immer endlich | Eine Formel darf sich auf diesen Bereich verlassen, wie bei `vel` |
| Startwert | **0** beim Laden des Plugins, bei `prepareToPlay` (Samplerate- oder Blockgrößen-Wechsel) und nach CC 121 „Controller zurücksetzen“ | Ein Rad hat keinen Zustand, den das Plugin kennen könnte, bevor das erste CC kommt. 0 ist die Ruhestellung der meisten Räder |
| Patch-Wechsel | Das Rad behält seinen Wert (kein Zurücksetzen) | Das Rad steht in Deiner Hand, nicht im Patch. Ein Presetwechsel mitten im Spiel darf den Klang nicht plötzlich ändern |
| Rollen | **Alle Rollen** dürfen `modwheel` lesen, auch Pitch und Note-Index (Eingänge der Pitch-Rolle verbieten nur `freq`, `ph`, `x`, `s1`…`s8`; die des Note-Index ebenso, siehe Zeile „Eingänge“) | Das Rad ist ein reiner Spielwert ohne Abhängigkeit von anderen Slots, deshalb gibt es keinen Grund für eine Einschränkung |
| Rate | In Audio-Rate-Slots je Sample, in Control-Rate-Slots der Wert am Tick (wie die anderen geglätteten Eingänge) | Die Rechenrate eines Slots folgt seiner Rolle, nicht dem Eingang |
| Kosten | Wie ein Regler (ein Ladevorgang), kein Zuschlag | Der Wert wird einmal je Sample für alle Stimmen gerechnet |

#### Sustain-Pedal (CC 64)

**Pedalzustand:** Wert 64 bis 127 = unten, 0 bis 63 = oben (Schwelle genau 64, wie der MIDI-Standard sie nennt). Das Pedal ist **global** (alle Kanäle). Es gibt nur diese zwei Zustände, kein Halbpedal. Beim Start des Plugins und nach `prepareToPlay` ist es oben.

**Warum ein dritter Stimmenzustand?** Ohne Pedal hat eine Stimme zwei Zustände: gehalten (Taste unten) und losgelassen (Release läuft). Das Pedal macht aus „Taste losgelassen“ ein „noch nicht wirklich losgelassen“. Deshalb gibt es jetzt drei Zustände:

| Zustand | Taste | Pedal | `gate` | `t_off` |
|---|---|---|---|---|
| gehalten | unten | egal | 1 | 0 |
| **gehalten durch Pedal** | oben | unten | **1** | **0** |
| losgelassen | oben | oben (oder war schon beim Loslassen oben) | 0 | zählt hoch |

Für jede Formel sieht eine Stimme, die das Pedal hält, **genau so aus wie eine gedrückte Taste**. Das ist Absicht: Die Stimme klingt weiter wie ein gehaltener Ton, ohne dass ein Patch etwas über das Pedal wissen muss. Der Übergang „gehalten durch Pedal“ nach „losgelassen“ geschieht im Sample, in dem das Pedal oben ankommt, und ist dann ein ganz normales Loslassen (`gate` auf 0, `t_off` beginnt bei 0).

**Regeln:**

1. **Taste loslassen bei Pedal unten:** Die Stimme geht in „gehalten durch Pedal“. Nichts ändert sich im Klang.
2. **Taste loslassen bei Pedal oben:** wie bisher, die Stimme wird losgelassen. **Wichtig:** Ob das Pedal beim Loslassen unten war, entscheidet der Moment des Loslassens. Wird das Pedal erst später gedrückt, kommt eine schon losgelassene Stimme nicht zurück (sie klingt im Release aus). Das entspricht jedem Klavier.
3. **Pedal hoch:** Alle Stimmen in „gehalten durch Pedal“ werden im selben Sample losgelassen. Tasten, die noch physisch unten sind, bleiben gehalten.
4. **Pedal runter:** Sonst nichts. Die gerade gehaltenen Tasten halten ihre Stimmen ab jetzt über das Loslassen hinaus.
5. **Poly, dieselbe Taste noch einmal anschlagen, während ihre Stimme durch das Pedal gehalten wird:** Die gehaltene Stimme dieser Taste wird **normal losgelassen** (Release, kein Abwürgen, kein Ausblenden in 2 ms), und die Taste bekommt eine **neue Stimme**. Empfehlung und Grund: Ein Neustart derselben Stimme müsste ihre Phase und den Zustand von `integ`/`delay` mitten im Ton zurücksetzen und würde knacken. Eine neue Stimme ist dasselbe wie jeder andere Anschlag und damit schon getestet. Die alte loszulassen verhindert, dass bei schnell wiederholten Noten mit gehaltenem Pedal die Stimmen sich stapeln: Höchstens eine pedalgehaltene Stimme je Taste (und Unison-Gruppe).
6. **Stimmenklau (Stimmengrenze erreicht):** Die Reihenfolge, wen eine neue Note verdrängt, ist: (a) Stimmen, die schon im Release sind (wie bisher, falls der Kern heute anders ordnet, gilt zuerst das Bestehende und die Umsetzung meldet die Abweichung), (b) Stimmen „gehalten durch Pedal“, die älteste zuerst, (c) wirklich gespielte Stimmen, die älteste zuerst. **Grund:** Eine Stimme, deren Taste schon oben ist, vermisst man weniger als eine, die Du gerade noch drückst. Die Ausblendung bleibt 2 ms.
7. **Unison:** Alle Unison-Stimmen einer Note sind eine Einheit. Sie gehen gemeinsam in „gehalten durch Pedal“ und gemeinsam heraus, und sie zählen wie bisher einzeln zur Stimmengrenze (Regel 6 verdrängt sie also einzeln, die älteste zuerst, wie bei jedem Stimmenklau).
8. **Mono:** Eine pedalgehaltene Taste **bleibt auf dem Tastenstapel**, als wäre sie noch gedrückt (Zustand „gehalten durch Pedal“ der Taste). Die letzte Taste gewinnt weiter. Die Stimme verlässt die Release-Phase nicht, solange eine Taste gedrückt **oder** durch das Pedal gehalten ist. Pedal hoch: alle durch das Pedal gehaltenen Tasten verlassen den Stapel. Ist danach keine Taste mehr physisch unten, beginnt das Release (`gate` 0). Ist noch eine unten und ist sie nicht die klingende, springt der Klang auf sie zurück (wie beim normalen Loslassen der obersten Taste, neu angeschlagen mit ihrer Anschlagstärke). Dieselbe Taste noch einmal anschlagen heißt wie in Mono immer: Stimme startet neu (kein Sonderfall, die Taste liegt dann nur einmal, ganz oben, auf dem Stapel).
9. **Legato:** Wie Mono, und eine durch das Pedal gehaltene Taste zählt für „überlappenden Anschlag“ als gehalten. Mit gedrücktem Pedal bindet also **jeder** neue Anschlag an die klingende Stimme und gleitet (`t` läuft weiter, `gate` bleibt 1, Zustand von `integ` und `delay` läuft weiter). Das ist die erwartete Wirkung eines Pedals im Legato-Modus; nach Pedal hoch fällt der Klang auf eine noch gedrückte Taste zurück oder löst aus.
10. **CC 123 „Alle Noten aus“:** Alle gehaltenen und pedalgehaltenen Stimmen werden normal losgelassen (Release, kein hartes Abschneiden). Der Pedalzustand wird dabei auf „oben“ gesetzt. Ein später eintreffendes CC 64 mit Wert 64 oder mehr drückt das Pedal wieder. **Grund:** Hosts schicken CC 123 bei Transport-Stopp, damit nichts hängen bleibt; ein Pedal, das dabei „unten“ bliebe, ließe die nächsten Noten ewig stehen.
11. **CC 120 „Alles Klingende aus“:** Alle Stimmen werden mit 2 ms Ausblendung abgelöst (wie beim Stimmenklau), Pedal oben. **Grund:** Das ist der „Panik“-Befehl, er soll sofort schweigen, ohne zu knacken.
12. **CC 121 „Controller zurücksetzen“:** Pedal oben (also Regel 3: pedalgehaltene Stimmen werden losgelassen), `modwheel` auf 0 (wird weich geglättet, springt nicht), Pitch-Bend auf 0 (ebenfalls schon geglättet). Gehaltene Tasten bleiben gehalten. Das steht so im Plan („Alle-Noten-aus und Controller-Reset“) und hängt eng mit dem Pedal zusammen.
13. **Transport Stopp und Start:** keine Wirkung auf Pedal und Rad. Hosts schicken bei Bedarf selbst CC 123 und CC 64 mit Wert 0 (siehe Regel 10). Ohne diese Nachricht bleibt das Pedal, wo es ist: Der Zustand gehört zum Spielen, nicht zur Zeitleiste.
14. **Patch-Tausch und Moduswechsel:** Der Pedalzustand bleibt. *(Ab Phase 3 gilt für den Wechsel ganzer Patches stattdessen `SPEC-presetverwaltung-v0.1.md`, 9.1, entschieden 23.12.2026.)* Beim Patch-Tausch behalten laufende Stimmen ihren alten Patch bis zum Ende (Regel aus „Block-Unabhängigkeit und Patch-Tausch“), also auch pedalgehaltene. Beim Moduswechsel wird der Tastenstapel geleert (alte Regel) und pedalgehaltene **Stimmen** bleiben gehalten, bis das Pedal oben ist; pedalgehaltene Tasten im Stapel entfallen mit dem Stapel, ihre Stimmen werden dabei behandelt wie „von ihrer eigenen Taste losgelassen“ und bleiben deshalb vom Pedal gehalten, falls es unten ist.
15. **Polyphonie-Grenze und Kosten:** Pedalgehaltene Stimmen sind ganz normale klingende Stimmen und zählen zur Grenze (Stimmenzahl 1 bis 32) und zu den Kosten. Die Stimmenzahl hängt nie vom Pedal ab. Ein Patch mit sehr langem Release und gedrücktem Pedal belegt die Stimmen so lange, bis das Pedal oben ist oder sie verdrängt werden (Regel 6).

#### Zeitliche Genauigkeit und Block-Unabhängigkeit

- **Sampleexakt:** CC 1, 64, 120, 121 und 123 kommen mit einem Zeitpunkt (Offset im Block) wie Noten und werden in genau diesem Sample wirksam. Das Pedal schaltet daher auch mitten im Block, nicht erst am Blockanfang.
- **Gleicher Zeitpunkt:** Mehrere Ereignisse im selben Sample laufen **in der Reihenfolge, in der der Host sie liefert**. Eine Note-Off vor einem Pedal-Down im selben Sample lässt die Stimme los, umgekehrt hält das Pedal sie. Der Kern sortiert nicht um, sonst wäre das Ergebnis vom Host abhängig.
- **Deterministisch offline:** `modwheel` (Glättung je Sample) und der Pedalzustand sind reine Funktionen von Ereignisliste und Samplerate. Derselbe Verlauf liefert bitgleiche Ausgabe bei Blockgröße 1, 128 oder 2048 und beim Bounce. Der Test mit zufälligen Blöcken umfasst CC 1, 64, 120, 121 und 123.
- **Beginn eines Bounce:** Das Plugin beginnt mit Rad 0 und Pedal oben (siehe oben). Steht das Rad oder Pedal im Projekt schon vor der Startposition, ist es Sache des Hosts, den Zustand vor dem Start zu senden („Chase“). Das Plugin errät ihn nicht.
- **Standalone-App:** Ereignisse von einem MIDI-Gerät gelten wie im Plugin. Weil nicht jeder Nutzer ein Rad oder Pedal hat, siehe „Entscheidungen (Maxx, 20.12.2026): Modrad und Sustain, 1.1.1“, Punkt 5.
- **Nach MIDI-Kanal:** CC 1 und 64 gelten für alle Kanäle gleich (Omni). Eingehende MIDI-Daten werden vom Kern **geprüft und begrenzt** (Werte 0 bis 127, andere Controller ignoriert, wie bisher): Der Fuzz-Test `checkEvents` wird um diese Controller erweitert.

### Filter, Unison und Ausgangsstufe (1.0.5)

Das sind Einstellungen von Patch und Plugin, keine Formeln. Die Rolle Filter liefert weiter nur den Cutoff in Halbtönen relativ zur Note.

| Teil | Festlegung | Warum |
|---|---|---|
| Filtertyp | Tiefpass, Hochpass oder Bandpass, eine Einstellung des Patches (Standard Tiefpass). Zustandsvariablen-Filter in der Form von Zavalishin (TPT) | Diese Form bleibt stabil, auch wenn der Cutoff schnell wechselt, und die drei Antworten kommen aus demselben Filter |
| Cutoff | Note mal 2^(Halbtöne/12), untere Grenze 20 Hz, obere Grenze 0,45 mal Samplerate. Pitch-Bend und Glide wirken mit, das Unison-Detune nicht | Der Filter folgt der gespielten Tonhöhe. Über 0,45 mal Samplerate wird die Rechnung ungenau |
| Resonanz | 0 bis 1, die Dämpfung ist `k = 2 − 2·min(Resonanz, 0,98)`, also Güte Q = 1/k von 0,5 bis 25. Bei 0 Gain 0,5 (−6 dB) am Cutoff, Butterworth (−3 dB) bei 0,293, bei 1 Güte 25 | Es gibt keine Selbst-Schwingung, die Pole bleiben für jeden Cutoff im stabilen Bereich. NaN und Unendlich erreichen den Ausgang nie |
| Resonanz am Macro (Maxx, 24.12.2026) | Ein Macro kann die Resonanz steuern: `min + m · (max − min)`, mit 10 ms geglättet, auch bei gehaltenen Noten. Die feste Resonanz wirkt dagegen nur auf neu angeschlagene Noten. Datei: `SPEC-patchformat-v1.0.md`, Format 5 | Aufdrehen beim Spielen; ohne Glätten knackten Sprünge der Automation |
| Gain am Cutoff | Tiefpass und Hochpass 1/k, Bandpass genau 1 | Der Bandpass ist auf 1 am Cutoff normiert, damit er nicht mit der Güte lauter wird |
| Samplerate | Der Cutoff liegt bei 44,1, 48 und 96 kHz an derselben Stelle (Abweichung am Cutoff unter 0,001 dB, eine Oktave daneben höchstens 0,3 dB gegen die analoge Kurve) | Derselbe Patch klingt bei jeder Samplerate gleich. Der Filter rechnet vorverzerrt (bilinear), deshalb stimmt der Cutoff genau |
| Unison | 1 bis 8 Stimmen pro Note, Detune 0 bis 100 Cent (gesamte Spreizung −x bis +x), Breite 0 bis 1. Die Stimmen zählen zum Limit. Pegel `1/√N`. Pan mit konstanter Leistung (−3 dB in der Mitte). Einstellbar am Patch oder am Synth (gilt für neue Noten) | Mehr als 8 Stimmen kosten Rechenzeit, ohne dass es besser klingt |
| Startphasen | Jede Unison-Stimme hat eine feste Startphase aus einer Tabelle (Stimme 0 bei 0). Dieselbe Note klingt in jedem Lauf und bei jedem Anschlag gleich | Gleichmäßig verteilte Phasen löschen sich bei Detune 0 aus (8 Stimmen im Abstand 1/8 Umdrehung ergeben null). Die Tabelle ist unregelmäßig und so gesucht, dass N Stimmen für N = 2 bis 8 auf höchstens 2,6 dB an `√N` herankommen |
| Mono-Bass | Bei Breite > 0 trennt eine Weiche (Linkwitz-Riley, 4. Ordnung, 24 dB pro Oktave, Eckfrequenz 120 Hz) jede Stimme. Der Teil darunter geht gleich laut in beide Kanäle, nur der Teil darüber wird verteilt | Bass wird sonst bei Mono-Wiedergabe schwächer oder löscht sich aus. Gemessen: Seitensignal bei 58 Hz und tiefer unter −30 dB, bei 77 Hz −19 dB, bei 120 Hz −6 dB (Eckfrequenz); die Mitte weicht höchstens 0,2 dB von der ohne Breite ab |
| DC-Filter | Hochpass erster Ordnung bei 5 Hz, **einmal auf der Summe** hinter allen Stimmen und vor dem Limiter | Er ist linear, die Summe der Ergebnisse je Stimme wäre dasselbe, aber mit 2 statt bis zu 64 Filtern. Er sitzt vor dem Limiter, damit Gleichanteil keinen Spielraum frisst |
| Master | In dB, −90 oder weniger = Stille, höchstens +12, Standard −6,02 dB (Faktor 0,5, Spielraum für die Stimmensumme). Weich über etwa 10 ms, sodass es nicht knackt | Die Oberfläche braucht einen Master-Regler, und ein Sprung im Pegel würde knacken |
| Limiter | Weicher Knick ohne Vorausschau (keine Latenz): unter der halben Ceiling passiert nichts, darüber biegt `tanh` weich zur Ceiling, die nie überschritten wird. Ceiling einstellbar von −24 bis 0 dBFS, **vorläufiger Standard 0,891 = −1 dBFS** (Wert aus dem Plan). **Schaltbar (1.0.8):** Patch-Einstellung `limiter`, Standard an. Aus = die Stufe wird übergangen, der Ausgang kann über 0 dBFS gehen. Beim Umschalten wechselt ein Anteil (0 bis 1) linear in etwa 10 ms, je Sample weitergerechnet (unabhängig von der Blockgröße); der Ausgang ist dazwischen die Mischung aus unbegrenztem und begrenztem Signal. Der Wechsel greift am Anfang des nächsten `process()`-Aufrufs | Er fängt Unfälle ab und macht nichts lauter. **Die endgültigen Pegelziele legt Maxx nach dem Hörtest fest** (Paket 9) |
| Schutz | Die Summe wird je Sample auf ±1e30 begrenzt, NaN wird 0. Danach Master, DC-Filter, Limiter (wenn an), und ein Endcheck lässt nur endliche Werte durch, auch bei ausgeschaltetem Limiter | Viele riesige Stimmen können Float zu Unendlich überlaufen lassen; die Grenze hält den Filterzustand endlich und das Ergebnis unabhängig von der Blockgröße |

**Beginn der Schwingung: gleich / wechselnd** (Einstellung `start_phase` des Patches, Standard 0 = gleich; Entschieden von Maxx am 24.12.2026). *Gleich* ist das Verhalten der Tabelle oben. *Wechselnd* addiert bei jedem neuen Anschlag je Stimme eine Verschiebung (0 bis kurz unter 1 Umdrehung) auf die Startphase, **dieselbe für alle Osc-Slots dieser Stimme** (ihr Verhältnis zueinander bleibt) und eine eigene je Unison-Stimme (zusätzlich zur Tabelle).

| Frage | Regel | Warum |
|---|---|---|
| Woraus entsteht die Verschiebung? | Aus dem eigenen Zufallsgenerator (SPEC v2 2.2) mit **gespielter Taste, Unison-Stimme und Position des Anschlags im Song** (auf 1/960 Beat gerundet). Keine Uhrzeit, kein globaler Zustand | Abspielen und Offline-Bounce an derselben Stelle klingen gleich, bei jeder Blockgröße |
| Clip im Song verschoben | Er klingt etwas anders, an der neuen Stelle wieder jedes Mal gleich | Die Position geht ein. Eine wiederholte Schleife klingt in jedem Durchlauf gleich |
| DAW gestoppt | Der interne Beat-Zähler läuft weiter: Jeder Anschlag ist anders, aber nicht gezielt wiederholbar | Regel „bei gestopptem Transport zählt der interne Zähler“ |
| Standalone-App mit gestopptem Transport | Der Zähler steht; zusätzlich geht die Zahl der Anschläge seit dem Start der Audio-Ausgabe ein | Sonst begänne dieselbe Taste jedes Mal gleich |
| Was ändert sich nicht? | `t`, `phasor()`, `noise()`, `randstep()` und die anderen Zufallsfunktionen (sie hängen weiter nur an Slot, Aufruf, Taste und Unison-Stimme). Legato und Glide: kein Sprung, die Stimme läuft weiter | Nur `ph` ist „die Schwingung“ des Oszillators |
| Anschlag ohne Knacken | Bei *wechselnd* steigt die Lautstärke nie schneller als in einer Regelperiode (etwa 0,7 ms) von 0 auf 1. Eine Amp-Formel, die dort ohnehin ansteigt, bleibt unverändert | Eine Welle, die mitten in der Schwingung beginnt, träfe bei `gate` als Amp mit einem Sprung ein |
| Preis | Breite Klänge (Unison) setzen unterschiedlich laut ein (bei 7 Stimmen Sägezahn mehrere dB von Anschlag zu Anschlag) | Die feste Tabelle war gerade so gewählt, dass nichts schwankt |

### Note-Index und Skalen (1.0.7)

Die Rolle **Note-Index** wählt die Stufe in einer Skala (oder einem Akkord), relativ zur gespielten Note. Das ist die Rolle für Arpeggios: ein Slot, der zählt (`mod(floor(beat * 4), 4)` gibt 0 1 2 3 0 1 …), und eine Skala, die aus der Zahl einen Ton macht. Es darf höchstens ein Note-Index-Slot im Patch stehen (sonst `SQN-P028`, wie bei Amp, Filter und Gate).

| Teil | Festlegung | Warum |
|---|---|---|
| Wert | Eine ganze Zahl: das Ergebnis der Formel, gerundet (`round`, halb von null weg), auf −1000 bis 1000 begrenzt. Danach auf die Stufen −64 bis 64 begrenzt. NaN wird 0 | Eine Stufe ist eine ganze Zahl. Ohne Grenze könnte eine absurde Zahl den Ton in einen Bereich schieben, den es nicht gibt |
| Rate | Langsam (Control-Rate). Der gerundete Wert wird an jedem Tick **gehalten**, nicht zwischen den Ticks interpoliert | Eine Rampe zwischen zwei Stufen würde die Töne dazwischen spielen. Die Stufe springt am Tick, auf etwa 0,7 ms genau |
| Eingänge | Alles außer `freq`, `ph`, `x` und `s1`…`s8`: also `t`, `t_off`, `gate`, `beat`, `beat_frac`, `bar`, `note`, `vel`, `sr`, Regler und Macros. Sonst Fehler `SQN-P035` | Der Slot setzt die Tonhöhe und läuft deshalb **vor allen anderen Slots** (egal an welcher Stelle er steht). `freq` hängt von ihm selbst ab, und ein anderer Slot ist zu diesem Zeitpunkt noch nicht gerechnet. Die Regel kann in einer späteren Version gelockert werden |
| Gelesen von anderen | Andere Slots dürfen `sN` des Note-Index-Slots lesen (vorwärts wie immer). Sie sehen die gehaltene ganze Zahl, auch in Audio-Rate-Slots (keine Interpolation) | Zum Beispiel ein Akzent auf Stufe 0 in der Amp-Formel |
| Skala und Grundton | Zwei Einstellungen des Patches: `scale` (Nummer in der Tabelle unten, Standard 0 = Chromatisch) und `scale_root` (0 bis 11, 0 = C). Beide ganzzahlig. Das Plugin liest keine Tonart aus der DAW | Entschieden im Plan („Skalen-Quantisierer“): Tonart und Skala gelten global und werden im Plugin eingestellt |
| Regel | Die gespielte Note zählt als Stufe `d0` = der nächste Skalenton **auf oder unter** ihr (in der Tonart des Grundtons). Stufe `n` ist der Skalenton `d0 + n`; hinter dem letzten Ton einer Oktave geht es in der nächsten Oktave weiter, negative Stufen gehen abwärts (Rest und Division mit Abrunden, keine Spiegelung an 0). Der Versatz in Halbtönen ist (Ton `d0 + n`) minus (Ton `d0`). **Stufe 0 ist immer genau die gespielte Note**, auch wenn sie nicht in der Skala liegt (dann behält sie ihren Abstand zum Ton darunter) | Eine Note in der Tonart ist genau ihre Stufe, die Arpeggio-Töne bleiben in der Tonart. Dass Stufe 0 die gespielte Note ist, hält Einzelnoten unverändert. Ganze Zahlen rechnen auf jedem System gleich |
| Wirkung | Der Versatz in Halbtönen wird zur Tonhöhe der Stimme addiert, **vor** Pitch-Bend und Pitch-Slot: `freq = A4 · 2^((Halbton + Versatz + Bend − 69)/12)`. `freq` enthält ihn also für **alle** Slots, die Filter-Keytracking-Rechnung eingeschlossen, und ein Osc-Slot mit Pitch-Slot als Quelle addiert die Halbtöne des Pitch-Slots darauf. Die Tonhöhe bleibt zwischen 0 und 127 (MIDI), `note` bleibt die gespielte Note | Pitch-Slot und Bend sind kleine Bewegungen um die Stufe herum (Vibrato, Drop), der Index wählt den Ton |
| Glide (Legato) | Der Versatz wird relativ zur **neuen** Note gerechnet, sobald sie angeschlagen ist; der Glide bringt die Tonhöhe zur neuen Note, der Versatz kommt als Sprung darauf (Stufen springen immer, auch mit Glide) | Eine Stufe ist ein Treppenschritt, kein Gleiten. Die Skala gehört zur Note, die gerade gilt |
| Kosten | Die Rechenkosten kommen aus den Befehlen der Formel (Control-Rate) plus 1,0 ns je Stimme und Ausgangs-Sample für Halten, Skalen-Nachschlagen und `freq` je Sample. Der Zuschlag ist nicht einzeln gemessen, sondern ein vorsichtiger Wert (die Kosten der Formel selbst stecken im Modell) | Der Schätzer soll nie unter der Messung liegen |
| Offen | Skalen-Stärke 0 bis 100 % und Glide zwischen Stufen (Plan „Skalen-Quantisierer“), die kontinuierliche Eingangsart, Kick-auf-Grundton, Akkord-Modus aus gehaltenen MIDI-Noten und eigene Tonlisten gehören **nicht** zu Phase 1 | Die Tonliste kommt aus einer Tabelle (`core/include/sqn/scale.h`), die später austauschbar wird |

Tabelle der Skalen (Nummer = Wert von `scale`; neue Einträge kommen nur hinten dazu, sonst ändern alte Patches ihren Klang): 0 Chromatisch, 1 Dur, 2 Natürlich Moll, 3 Harmonisch Moll, 4 Dorisch, 5 Phrygisch, 6 Pentatonik Dur, 7 Pentatonik Moll, 8 Dreiklang Dur (0 4 7), 9 Dreiklang Moll (0 3 7). Akkorde sind Skalen mit weniger Tönen: Stufe 3 eines Dreiklangs ist der Grundton eine Oktave höher.

### Automatischer Oversampling-Faktor (1.0.5)

Setzt ein Shaper-Slot keinen Faktor (Standard), wählt der Compiler einen aus der fertigen Formel. Die Regel ist fest und hängt nur von der Formel ab, nicht vom Patch, von der Samplerate oder von Reglerwerten.

| Formel im Shaper-Slot | Faktor | Warum |
|---|---|---|
| Keine Verzerrung: nur `+ − × ÷`, oder Funktionen, die nur auf Zeit, Regler oder Control-Rate-Slots wirken (`x * exp(-t * 5)`) | 1-fach | Nichts erzeugt neue Obertöne |
| Weiche Verzerrung (`tanh`, `clamp`, `min`, `max`, `abs`, `sin`, `cos`, `exp`, `pow`, `tri`, `smoothstep` und ähnliche) auf dem Signal, **und** die größte Zahl in der Formel ist höchstens 4. Ein Produkt zweier Audio-Signale (Ringmodulation) zählt auch als weich | 2-fach | Leichte Verzerrung erzeugt wenige Obertöne, 2-fach plus ADAA reicht (gemessen für k = 3) |
| Weiche Verzerrung mit einer Zahl über 4, oder ein Regler `k1`–`k64` oder Macro `m1`–`m8` in der Formel (zählt als 30, die höchste erlaubte Stärke, weil man ihn beim Spielen aufdrehen kann) | 4-fach | Das ist der Standard aus dem Plan für verzerrende Shaper: 4-fach plus ADAA |
| Eine Unstetigkeit auf dem Signal: `sign`, `round`, `floor`, `ceil`, `frac`, `mod`, `select`, Vergleiche, `saw`, `sqr`, `wrapdist`, `hold` | 4-fach | Sprünge erzeugen unendlich viele Obertöne, ADAA hilft dort nicht |

- „Auf dem Signal“ heißt: ein Argument stammt aus einer Audio-Rate-Quelle (`ph`, `x`, ein Osc- oder Shaper-Slot). `tau` zählt als 6,28.
- 8-fach wird nie automatisch gewählt, es ist die Qualitätsoption und muss gesetzt werden.
- Ein ausdrücklich gesetzter Faktor (1, 2, 4, 8) gilt immer, in beiden Richtungen. Auch wenn er schlechter klingt als die Automatik, entscheidet der Nutzer.
- Nur Shaper-Slots haben Oversampling, bei allen anderen Rollen bleibt es 1-fach (ein gesetzter Faktor 2, 4 oder 8 ist weiter der Fehler `SQN-P031`).
- Die Oberfläche zeigt den gewählten Faktor an (im Patch als „automatisch“ markiert).
- **Warum nicht aus den Reglerwerten:** Der Faktor soll sich beim Spielen nie ändern, sonst würde sich beim Drehen an einem Regler die Latenz des Pfades und der Zustand der Filter ändern und es klickt.

### Aliasing über dem Durchlassband (1.0.5, offener Punkt aus dem Prototyp geschlossen)

Die Halbband-Filter des Oversamplings sind für 48 kHz entworfen. Ihr Durchlassband endet bei 0,4167 mal der Samplerate des Slots, das sind **18,4 kHz bei 44,1 kHz, 20,0 kHz bei 48 kHz, 36,8 kHz bei 88,2 kHz und 40,0 kHz bei 96 kHz**. Oberhalb davon wird der Pegel zur halben Samplerate hin abgesenkt, nicht ganz unterdrückt: Obertöne zwischen dem Ende des Durchlassbandes und der halben Samplerate können in dieses schmale Band zurückfalten. Das ist bei 44,1 kHz der Bereich 18,4 bis 22,05 kHz. Entschieden: Die Koeffizienten bleiben, weil der hörbare Bereich bis 18 kHz bei jeder Samplerate geschützt ist und ein eigener Satz je Samplerate Latenz, Hashes und Tests vervielfacht. Das Aliasing-Maß der Messtests zählt bis 20 kHz.

Festgehaltene Kopien in Oversampling-Slots: `gate`, `freq`, `beat`, `beat_frac`, `bar` und Control-Rate-Slots ändern sich langsam und werden für die Samples des Faktors gleich gehalten. Das ist hörbar nicht von einer Interpolation zu unterscheiden, weil jede dieser Größen nur auf der Basis-Samplerate Sprünge haben kann. `t` und `t_off` sind genau (siehe oben).

### Fehler-IDs (1.0.3)

Jede Meldung von Parser, Prüfer und Patch-Prüfer hat eine feste ID im Format `SQN-P012`. Das **P** steht für „Parser und Prüfer“ (Formeltext und Patch). Andere Bereiche bekommen später eigene Buchstaben (zum Beispiel M für den MCP-Server), jeweils mit drei Ziffern.

Regeln, damit IDs verlässlich bleiben:

- Eine ID wird nie wiederverwendet und nie umnummeriert, auch wenn der Fehler entfällt. Ein entfallener Eintrag wird in der Liste `retired` des Katalogs geführt. Ein Test (`gen_errors.py --check`) schlägt fehl, wenn eine Nummer fehlt oder doppelt vergeben ist. Bis zum ersten Release (vor der ersten Beta) darf noch umnummeriert werden, danach nicht mehr.
- Eine Meldung nennt nach dem Muster aus dem Plan: was ist passiert, wo, was tun. Jede ID hat eine Hilfeseite in Deutsch und Englisch.
- Der Kern gibt nur die ID, die Fundstelle (Position und Länge in Bytes) und die Werte der Platzhalter zurück. Die Oberfläche, die Hilfe und der MCP-Server holen sich die Texte aus dem Katalog.

| Neue ID | Alt | Bedeutung |
|---|---|---|
| `SQN-P001` | E101 | Unbekanntes Zeichen |
| `SQN-P002` | E101 | Einzelnes `=` oder `!` |
| `SQN-P003` | E109 | Eckige oder geschweifte Klammer |
| `SQN-P004` | E108 | Ziffern nach dem Dezimalpunkt fehlen (`1.`) |
| `SQN-P005` | E108 | Zahl beginnt mit einem Punkt (`.5`) |
| `SQN-P006` | E108 | Zahl zu groß |
| `SQN-P007` | E102 | Formel ist leer |
| `SQN-P008` | E102 | Unerwartetes Komma |
| `SQN-P009` | E102 | Schließende Klammer fehlt |
| `SQN-P010` | E102 | Schließende Klammer an falscher Stelle |
| `SQN-P011` | E102 | Formel endet zu früh |
| `SQN-P012` | E102 | Rechenzeichen fehlt |
| `SQN-P013` | E102 | Wert fehlt |
| `SQN-P014` | E103 | Unbekannter Name |
| `SQN-P015` | E103 | Unbekannte Funktion |
| `SQN-P016` | E104 | Falsche Anzahl Argumente |
| `SQN-P017` | E104 | Funktion ohne Klammern |
| `SQN-P018` | E105 | Formeltext länger als 4096 Zeichen |
| `SQN-P019` | E105 | Mehr als 256 Teile |
| `SQN-P020` | E106 | Verschachtelung tiefer als 32 |
| `SQN-P021` | E107 | Slot liest einen Slot, der nicht unter ihm liegt |
| `SQN-P022` | E110 | Zu viele verschiedene Werte (Sicherung, mit den heutigen Grenzen nicht auslösbar) |
| `SQN-P023` | E110 | Zu viele Zwischenwerte (Sicherung, mit den heutigen Grenzen nicht auslösbar) |
| `SQN-P024` | E111 | Verkettete Vergleiche |
| `SQN-P025` | E112 | `x` oder `ph` in der falschen Rolle |
| `SQN-P026` | E113 | Mehr als 16 Operatoren mit Zustand in einem Slot |
| `SQN-P027` | E120 | Patch hat 0 oder mehr als 8 Slots |
| `SQN-P028` | E121 | Rolle doppelt (Amp, Filter, Gate) |
| `SQN-P029` | E122 | Kein Osc-Slot |
| `SQN-P030` | E123 | Ungültige Tonhöhen-Quelle |
| `SQN-P031` | E124 | Ungültige Überabtastung |
| `SQN-P032` | E125 | Delay-Speicher des Patches zu groß |
| `SQN-P035` | neu | Note-Index-Slot liest `freq` oder einen anderen Slot (1.0.7) |

### Slot aus (Bypass, 1.1.2)

Jeder Slot lässt sich ausschalten, ohne seine Formel zu löschen. Ein ausgeschalteter Slot „ist nicht da“: Er liefert seinen **neutralen Wert**, und alle, die ihn lesen, sehen diesen Wert. **Warum ein neutraler Wert statt Stummschalten:** Ein ausgeschalteter Filter oder Shaper soll das Signal unverändert durchlassen, nicht schweigen. Würde „aus“ überall 0 liefern, wäre ein Patch mit ausgeschaltetem Amp stumm und ein ausgeschalteter Shaper ein Loch im Signalweg.

**Entschieden (Maxx, 21.12.2026):** der neutrale Wert je Rolle, die kurze Überblendung und die abgeblendete Darstellung (Oberfläche).

| Rolle | Neutraler Wert (ausgeschaltet) | Was ein Leser `sN` sieht |
| --- | --- | --- |
| Osc | trägt 0 bei (still) | 0 |
| Pitch | 0 Halbtöne (reine Note, auch als Tonhöhen-Quelle eines Osc) | 0 |
| Amp | 1 (Lautstärke unverändert) | 1 |
| Filter | Signal läuft unverändert durch | 0 (Halbtöne) |
| Shaper | y = x (das Signal, das in den Shaper läuft) | x |
| Gate | 1 (offen) | 1 |
| Note-Index | reine Note (Schritt 0) | 0 |

**Regeln:**

1. **Kein Klick (Entschieden, Maxx, 21.12.2026: kurze Überblendung).** Beim Umschalten geht der Slot in einer kurzen Überblendung zwischen „läuft“ und „neutral“ über. *Freigegeben (Maxx, 21.12.2026): 8 ms, linear, ein Gewicht pro Slot und Sample.* Das Gewicht rechnet pro Sample, also hängt das Ergebnis nicht von der Blockgröße ab. Die Überblendung läuft im Audio-Thread ohne Sperre und ohne Speicheranforderung. Halten Stimmen noch einen älteren Patch fest (gehaltene Note), hören auch sie den Schalter.
2. **Kosten (Freigegeben, Maxx, 21.12.2026).** Ein Slot, der den ganzen Block über aus ist, wird **nicht ausgewertet** (er kostet fast nichts), und die Kostenregel (Abschnitt „Rechenkosten und Stimmenzahl“) rechnet ihn nicht mit: Kostenanzeige und höchste Stimmenzahl sinken entsprechend. Zustand in diesem Slot (`integ`, `delay`, `smooth`, `hold`, Phase eines Osc) steht, solange er aus ist, und läuft beim Einschalten dort weiter. Ein Filter, der aus ist, setzt seinen Filterzustand auf 0.
3. **Amp aus und das Ende einer Stimme (Freigegeben, Maxx, 21.12.2026).** Ein ausgeschalteter Amp verhält sich wie ein Patch ohne Amp-Slot: Nach dem Loslassen der Taste blendet die Stimme in 2 ms aus (wie heute ohne Amp), statt von der Amp-Hüllkurve beendet zu werden. Wird der Amp ausgeschaltet, während eine Stimme gerade ausklingt, endet sie ebenso. Warum: Mit dem neutralen Wert 1 würde sonst nichts je still, und die Stimme hinge 30 Sekunden.
4. **Lesen (`sN`) und Knoten.** Ein Slot, der einen ausgeschalteten liest, bekommt den neutralen Wert der Tabelle. Ein Crossfade-Morph-Knoten liest ebenfalls den neutralen Wert. Ein Parameter-Morph rechnet die Formel von Slot A im Knoten selbst; von Slot B nimmt er nur die Reglerwerte. Sein Ergebnis ändert deshalb weder der Schalter von Slot A (Freigegeben, Maxx, 21.12.2026) noch der von Slot B (Freigegeben, Maxx, 23.12.2026).
5. **Ausgeschaltet bleibt ausgeschaltet beim Verschieben.** Der Schalter gehört zum Slot (er wandert mit, auch bei Rollenwechsel), nicht zur Position.
6. **Host-Parameter (Entschieden, Maxx, 21.12.2026):** „Slot 1 On“ bis „Slot 8 On“ (`slot1_on` bis `slot8_on`), je ein Schalter, Standard an, hinten an die eingefrorene Liste angehängt (nach den Effekten). **Zuordnung nach Position (s1 bis s8), nicht nach Slot-`id`.** Eine Position ohne Slot: der Parameter ist da und tut nichts. Beim Laden und Wechseln eines Patches nehmen die Parameter den Zustand des Patches an. Automation schaltet den Slot mit derselben Überblendung, innerhalb eines Blocks, ohne Sperre im Audio-Thread; sie landet wie andere Host-Werte nicht im Undo-Verlauf. Ein Schalter der Oberfläche meldet sich dem Host als Geste, damit Automation aufgenommen werden kann. MIDI-Lernen ist nicht nötig.

### Rechenkosten und Stimmenzahl

Feste Grenzen pro Slot können das Rechenbudget nicht garantieren. Gemessen am schlimmsten Fall: Ein Patch, der alle Grenzen ausreizt, liegt mit einem 4-fachen Shaper beim 1,5-Fachen des Budgets, wenn er nur billige Rechenschritte nutzt, und beim 15- bis 86-Fachen mit teuren Funktionen wie `sin`, `exp` oder vor allem `pow` (mit 8-fachem Shaper bis zum 172-Fachen). Die Referenz-Patches liegen weit darunter (kick, bass und pad brauchen 5 bis 7 % eines Kerns bei 32 Stimmen).

Deshalb schätzt der Prüfer die Kosten eines Patches aus seinen Befehlen, bevor er ihn abspielt, und leitet daraus die höchste Stimmenzahl ab.

**Budget (entschieden am 19.12.2026):** 32 Stimmen bei 48 kHz und 128 Samples unter 25 % eines Kerns des M3 Pro. Das sind pro Ausgabe-Sample 25 % von 1/48 000 s = **5208 ns für alle Stimmen zusammen**.

**Einheit:** Die Schätzung rechnet in „ns pro Stimme und Ausgabe-Sample auf dem M3 Pro bei 48 kHz“. Das ist ein Modell, keine Messung zur Laufzeit: Derselbe Patch ergibt auf jedem Rechner dieselbe Zahl. Warum so: Der Patch soll überall gleich viele Stimmen bekommen (ein Preset klingt dann auf dem Mac und auf dem Windows-Notebook gleich), und ein Messwert zur Laufzeit würde schwanken, sobald der Rechner nebenbei etwas anderes tut.

**Kosten einer Stimme** = Sicherheitsfaktor 1,15 × (Grundkosten der Stimme 5,0 + Summe über alle Slots + Filter 9,0 falls ein Filter-Slot da ist + Unison-Weiche 7,5 falls Unison größer 1 und Breite größer 0). Jeder Slot kostet:

- **Audio-Rate-Slot (Osc, Shaper):** 2,2 plus die Summe der Gewichte seiner Befehle, pro Sample. Ein Shaper mit Oversampling-Faktor N rechnet seine Befehle N-mal pro Ausgabe-Sample, die Summe zählt also N-fach. Dazu kommt die Oversampling-Kette (2-fach 3,0 / 4-fach 7,5 / 8-fach 27,5) und je gelesenem Audio-Rate-Slot eine eigene Hochrechnung (3,5 / 5,8 / 8,0).
- **Control-Rate-Slot (Pitch, Amp, Filter, Gate):** 0,6 plus die Summe der Control-Gewichte seiner Befehle, geteilt durch die Control-Periode von 32 Samples. Ein Control-Befehl kostet pro Auswertung etwas mehr als ein Audio-Befehl pro Sample (Aufruf-Aufwand für wenige Werte), wird aber nur alle 32 Samples ausgewertet.
- **Gewichte der Befehle** (Audio-Rate, ns pro Stimme und Sample, gemessen an der echten Engine; alle anderen Funktionen in der Tabelle im Kern): `+ - * min max`, Vergleiche, `select`, `clamp` 0,2 · `abs` 0,35 · `/` 0,8 · `floor` 0,5 · `mod` 1,0 · `log` 1,6 · `exp` 2,2 · `sin` 2,2 · `cos` 2,3 · `tanh` 3,2 (mit ADAA 7,5) · `sin1`, `cos1` 4,0 bis 4,3 · `tan` 8,3 · `pow` 9,5. `pow` ist damit etwa das 47-Fache eines billigen Schritts, wie im Plan vorhergesagt.
- **Operatoren mit Zustand** (`integ`, `delay`, `smooth`, `hold`): 2,3 / 3,2 / 7,0 / 0,5. Das sind die gemessenen Werte plus die Hälfte, weil der Zustand jeder Stimme und die Delay-Speicher (bis 1 MiB pro Stimme) im Prozessor-Cache oft nicht mehr Platz haben und die Laufzeit dann stärker schwankt.
- **Unison:** Jede Unison-Stimme zählt als eigene Stimme. Die Kosten einer Stimme gelten für eine einzelne Stimme des Pools, die Unison-Weiche (7,5) kommt dazu. Eine Note mit 8 Unison-Stimmen braucht also 8 von den erlaubten Stimmen; erlaubt der Patch weniger als 8, bekommt die Note so viele Unison-Stimmen, wie erlaubt sind.

**Sicherheitsfaktor und Eichung:** Die Schätzung soll nicht unter der Messung liegen, sonst gäbe es doch Aussetzer. Eingestellt ist sie an 22 Fällen der echten Engine (die zehn Fälle von `sqn_bench --worst-case`, drei Fälle mit 16 Zustandsoperatoren pro Slot, die drei Referenz-Patches mit Varianten und fünf typische Patches). Verglichen wird mit dem niedrigsten von fünf Messwerten (der Mittelwert von neun Läufen je Messwert; der Rechner ist nie ganz leer, Störungen machen die Messung nur langsamer). Ergebnis: Die Schätzung liegt in allen 22 Fällen über der Messung, am knappsten beim 1,21-Fachen, bei den schlimmsten Fällen bis zum 1,6-Fachen. Die Zahlen und die Messung stehen in `core/README.md`; `sqn_bench --cost` wiederholt sie. **Nachtrag 28.12.2026:** Die Messung an weiteren Patches zeigt, dass solche, die fast nur `pow` oder `tan` rechnen, die Schätzung erreichen oder bis 5 % darüber liegen; sie brauchen an ihrer Grenze etwa das ganze Budget von 25 %. Die Funktionen mit neuen Gewichten sind mindestens doppelt so hoch bepreist wie gemessen (`messwerte-phase5.md`, 1a). Ein Test (`sqn_cost_tests`) hält die Modellzahlen fest, damit eine Änderung eines Gewichts eine bewusste Entscheidung ist.

**Stimmenzahl:** Höchste Stimmenzahl des Patches = Budget geteilt durch die Kosten einer Stimme, abgerundet, mindestens 1 und höchstens 32. Eingeschaltete Effekte ziehen ihren Anteil vorher vom Budget ab (`SPEC-effekte-v1.0.md`, Abschnitt „8. Rechenbudget“). Gespielt werden höchstens so viele Stimmen wie der kleinere Wert aus der Einstellung „Stimmen“ und dieser Grenze. Die Einstellung selbst bleibt unverändert; wird der Patch billiger oder die Einstellung kleiner, gilt sie wieder. Wechselt ein Patch zu einem mit kleinerer Grenze, geben die ältesten Stimmen mit dem 2-ms-Ausblenden nach (wie bei jeder Stimmenzahl-Senkung). Die Anpassung braucht keinen Speicher und keine Sperre.

**Meldung:** Ist die Grenze kleiner als die Einstellung, zeigt SQN den Patch **gelb** mit der Meldung `SQN-P034` („Dein Patch ist rechenintensiv: SQN spielt höchstens N Stimmen gleichzeitig“). Die Meldung ist eine Warnung, kein Fehler: Der Patch klingt, wie er ist, es spielen nur weniger Stimmen gleichzeitig. Mit ihr meldet die Sitzung (`Session::status().cost`) die Kosten pro Stimme, die Grenze und ob sie wirkt.

**Abtastrate:** Dieselbe Stimmenzahl braucht bei 96 kHz doppelt so viel Rechenzeit pro Sekunde wie bei 48 kHz. Deshalb gilt die **Obergrenze der Stimmen für die Abtastrate des Hosts**: Budget × 48 000 / Abtastrate geteilt durch die Kosten einer Stimme, abgerundet, 1 bis 32 (44,1 kHz: etwas mehr als bei 48 kHz, 96 kHz: etwa die Hälfte, 192 kHz: etwa ein Viertel). Der Synth rechnet sie beim Setzen der Abtastrate und im Betrieb nur mit einer Division (kein Speicher, keine Sperre); die Sitzung meldet die Grenze für die aktuelle Rate. Warum nur die Grenze und nicht die Ablehnung: Ein Patch darf **nie** von der Abtastrate abhängen, ob er gültig ist (gleiches Prinzip wie bei der Delay-Regel). Ein gültiger Patch (Kosten bis 5208 bei 48 kHz) hat deshalb bei jeder Rate mindestens eine Stimme, bei sehr hohen Raten oft nur wenige.

**Ablehnung:** Ein Patch wird **nur abgelehnt, wenn schon eine einzelne Stimme das ganze Budget überschreitet** (Kosten einer Stimme über 5208). Das ist `SQN-P033`. Der Slot mit dem größten Anteil an den Kosten wird markiert; wie bei jedem Formelfehler bleibt dort die letzte Fassung, die ging (oder `0`), und die anderen Slots laufen weiter.

**Grenzen des Modells in Version 1:**

- Das Budget gilt für den M3 Pro. Ein langsamerer Rechner wird nicht angepasst: dort kann ein Patch mit voller erlaubter Stimmenzahl mehr als 25 % eines Kerns brauchen. Der Rechner wird nicht gemessen, damit dieselbe Zahl überall gilt.
- Die Unison-Einstellung, die ein Aufrufer am `Synth` mit `setUnison` über den Patch legt, geht nicht in die Schätzung ein (das Produkt nutzt sie nicht; der Wert kommt aus dem Patch).
- Vorschlag für später (nicht gebaut): ein Regler „Rechenbudget“ in den Einstellungen (zum Beispiel 25 % als Standard, einstellbar bis 100 %), der das Budget skaliert. Das ist eine Zeile im Kern.

### Morph-Knoten und XY-Pad (1.1.0)

**Status:** Freigegeben (Maxx, 20.12.2026). Quellen: `PLAN.md` (Abschnitte „Morph-Baustein und XY-Pad“, „Verkettung“, „Automatisierung“, Mathe-Review Befund 11) und `PLAN-phase2.md`. Wo der Plan schweigt, stehen die Entscheidungen am Ende des Abschnitts („Entscheidungen“).

Ein Knoten gehört dem Patch, nicht einem Slot: Es gibt weiter genau 8 Slots. Ein Knoten liest Ausgänge von Slots (oder anderen Knoten) und liefert einen eigenen Ausgang, den eine spätere Formel unter einem Namen liest (wie `s1`).

| Knoten | Anzahl | Eingänge | Steuerung | Ausgang (Name) |
|---|---|---|---|---|
| Morph-Knoten | bis zu 4 | 2 (A, B) | Morph-Position `p` von 0 bis 1 | `morph1` bis `morph4` |
| XY-Pad | 1 | 4 (A, B, C, D) | `xy_x`, `xy_y`, je 0 bis 1 | `xy` |

Der Klang kommt weiter vom **letzten** Osc- oder Shaper-Slot. Ein Knoten ist kein Klangausgang: Soll ein Morph hörbar sein, liest ihn ein späterer Osc- oder Shaper-Slot (zum Beispiel Slot 4 mit der Formel `morph1`). Das ist dasselbe Muster wie beim Final Boss (Slot 3 ist `s1 + s2`).

#### Rollen und Einheiten

Alle Eingänge eines Knotens haben dieselbe **Einheit** (Abschnitt „Einheiten je Rolle“): Osc und Shaper zählen als eine Gruppe „Audio“ (beide −1 bis 1, Audio-Rate), Pitch, Amp und Filter sind je eine eigene Gruppe. Der Ausgang hat die Einheit und die Rechenrate der Gruppe. **Gate und Note-Index sind nicht erlaubt.** Gemischte Gruppen sind der Fehler `SQN-P036`.

**Warum:** Eine Überblendung von Halbtönen mit Lautstärke wäre sinnlos. Ein Gate ist eine Ja-Nein-Entscheidung und ein Note-Index eine ganze Zahl: das Mittel zweier Stufen wäre ein Wert, den keiner der beiden Slots wollte. Dafür gibt es `select` in der Formel.

#### Verfahren 1: Crossfade (beide Eingänge rechnen)

Der Knoten bildet `out = gA · A + gB · B` mit den Gewichten `gA`, `gB` aus der geglätteten Morph-Position `p`. An den Enden ist `p = 0` exakt „nur A“ und `p = 1` exakt „nur B“.

| Mischart (`mix`) | Gewichte | Wann |
|---|---|---|
| `equal_power` | `gA = cos(p · π/2)`, `gB = sin(p · π/2)` | verschiedene Formeln. `gA² + gB² = 1` an jeder Stelle |
| `linear` | `gA = 1 − p`, `gB = p` | gleiche Form, nach Phasenabgleich |
| `auto` (Standard) | `linear` bei gleicher Form, sonst `equal_power` | Befund 11 |

**Warum zwei Arten (in einfachen Worten):** Zwei **unabhängige** Klänge (Herzschlag und Sirene) addieren sich nicht in der Lautstärke, sondern in der Leistung, also im Quadrat. Eine gerade Überblendung (`1 − p` und `p`) fiele deshalb in der Mitte um etwa 3 dB ab. Mit Kosinus und Sinus bleibt die Summe der Quadrate immer 1, die Lautstärke gleich. Zwei **fast gleiche** Klänge (derselbe Sinus mit anderer Breite) liegen nach dem Phasenabgleich übereinander und addieren sich in der Lautstärke: dort würde Equal-Power die Mitte um bis zu 3 dB anheben, die gerade Überblendung bleibt gleich laut. `mix` lässt sich im Knoten umstellen (Plan: „Der Nutzer kann umschalten“). `sin` und `cos` kommen aus der eigenen Mathe-Bibliothek (bitgleich auf Mac und Windows).

**Gleiche Form:** Zwei Slots haben die gleiche Form, wenn sie dieselbe Rolle haben und ihre Syntaxbäume sich **nur in Zahlen unterscheiden, die einen Regler haben** (Abschnitt „Konstanten und Regler“). Zahlen ohne Regler (alle getippten Zahlen, die an keinem Regler hängen, auch 0, 1, 2 und Exponenten) müssen gleich sein. Der Plan spricht von „gleichem Bausteintyp“; auch seit es Bausteine gibt (Science-Pack, Phase 3), gilt diese prüfbare Definition.

**Phasenabgleich (nur Osc-Slots, deren Phase `ph` der Knoten liest):** Ein Slot, der nicht gebraucht wird, schläft (Abschnitt „Enden“). Wacht ein Osc-Slot auf, übernimmt er die **Phase des anderen Eingangs** (beim XY-Pad: des Eingangs mit dem größten Gewicht, der gerade rechnet). Danach laufen beide mit ihrer eigenen Tonhöhenquelle weiter. **Warum:** Zwei Sinus gleicher Tonhöhe, die gegeneinander verschoben starten, löschen sich bei einer Verschiebung um eine halbe Umdrehung in der Mitte der Überblendung aus. Weil die Phase in Umdrehungen (0 bis 1) gespeichert ist, ist der Abgleich eine einfache Kopie der Zahl. Gibt es keinen laufenden anderen Osc-Eingang (zum Beispiel ist der andere ein Shaper), startet die Phase wie bei einem Notenstart.

#### Verfahren 2: Parameter-Morph (eine Formel rechnet)

`method = params`: Beide Slots müssen die **gleiche Form** haben, sonst `SQN-P038`. Der Knoten rechnet **eine** Formel, die des Slots A, aber jede Reglerkonstante hat den Wert `wertA + (wertB − wertA) · p`. Die Werte sind die aktuellen Werte der Regler von A und B (also auch deren Automation). Rolle, Oversampling und ADAA bestimmt Slot A; die von B zählen nicht.

**Warum:** Das klingt am glattesten (ein breiter weicher Herzschlag wird stetig zum schmalen harten) und kostet keine zusätzliche Rechenzeit. **Warum linear in den Reglerwerten:** Die Regler sind in der Oberfläche linear; ein Morph, der anders läuft als der Regler, wäre schwer zu verstehen (Entscheidung 7).

Ein Slot rechnet „was gelesen wird“: Liest außer dem Parameter-Morph noch eine andere Formel `s_A`, rechnet A zusätzlich mit seinen **eigenen** Reglerwerten; B rechnet nur, wenn ihn etwas anderes liest.

#### Steuerung und Glättung

- **Morph-Position:** Ein eigener automatisierbarer Host-Parameter `morph1` bis `morph4` (0 bis 1, Standard 0, hinten an die eingefrorene Liste angehängt). Zusätzlich kann der Knoten eine **Steuerformel** haben (eine Formel mit denselben Regeln wie ein Control-Rate-Slot, Ergebnis auf 0 bis 1 geklemmt). Ist sie gesetzt, **ersetzt** sie den Parameter; die Oberfläche zeigt den Regler dann abgeblendet. Die Formel darf `t`, `beat`, `note`, `vel`, `gate`, `k`, `m`, `xy_x`, `xy_y` lesen (so wird eine Note vom Herzschlag zur Sirene) und `s`/`mo` nach der Vorwärtsregel. Sie läuft pro Stimme.
- **Rollen der Namen:** `xy_x` und `xy_y` sind überall lesbar (jede Rolle), wie Macros. `morph1` bis `morph4` und `xy` sind lesbar wie `s1` bis `s8`: in jeder Rolle außer Note-Index (die Rolle läuft vor allem anderen, wie bei `SQN-P035`).
- **Glättung aller Morph-Regler:** Morph-Position (aus Parameter **und** Formel), `xy_x` und `xy_y` laufen durch einen Tiefpass erster Ordnung mit **10 ms Zeitkonstante**, **je Stimme und je Ausgabe-Sample** gerechnet: `s += (ziel − s) · (1 − e^(−1/(0,010 · sr)))`. Mit Zeitkonstante ist die Glättung bei jeder Samplerate gleich; je Sample gerechnet bleibt der Klang unabhängig von der Blockgröße (Regel „Block-Unabhängigkeit“). **Warum überhaupt:** Ein Regler, der in Stufen springt (DAW-Automation, Steuerformel alle 32 Samples), ändert die Gewichte sprunghaft, und das knackt. Bei einem Notenstart beginnt die Glättung **beim Zielwert**, nicht bei 0 (sonst fährt jeder Anschlag einmal durch den ganzen Morph). Wie die Gewichte intern gerechnet werden (je Sample oder je Control-Tick mit Interpolation) legt Paket 2 fest, solange sie stetig und blockgrößen-unabhängig sind.

#### Enden: nur ein Eingang wird gerechnet

Liegt die geglättete Position bis auf **1e-4** an einem Ende, wird sie auf das Ende **eingerastet** (exakt 0 oder 1, das Gewicht des anderen Eingangs ist dann exakt 0). Der Eingang mit Gewicht 0 **schläft**: seine Formel läuft nicht. Beim XY-Pad gilt das je Achse, es rechnen nur die Ecken mit Gewicht über 0 (in einer Ecke eine, am Rand zwei, innen vier). Der Eingang wacht auf, sobald das Gewicht über 0 liegt; sein erstes Gewicht ist höchstens 1,6e-4 (etwa −76 dB), das ist nicht hörbar.

Ein Slot schläft **nur**, wenn er (a) ausschließlich von Knoten gelesen wird (nicht von einem anderen Slot, nicht über `x`, nicht als `pitchSource`) und (b) **keinen Operator mit Zustand** enthält (`integ`, `delay`, `smooth`, `hold`). **Warum (b):** Ein schlafender Operator hätte beim Aufwachen entweder leeren Zustand (dann wäre `integ(1)` nicht mehr die Zeit seit Notenstart, und derselbe Patch klänge je nach Reglerweg anders) oder müsste weiterrechnen (dann spart das Schlafen nichts). Die Regel hält den Klang vom Reglerweg unabhängig (Entscheidung 3).

#### XY-Pad

Vier Eingänge in den Ecken (Lesereihenfolge: **A oben links, B oben rechts, C unten links, D unten rechts**), die Position `(x, y)` mischt sie bilinear, `x` nach rechts, `y` nach oben (0 bis 1).

| Mischart | Gewicht der Ecken A, B, C, D |
|---|---|
| `linear` | `(1−x)·y`, `x·y`, `(1−x)·(1−y)`, `x·(1−y)` (Summe immer 1) |
| `equal_power` | je Achse Kosinus und Sinus wie im Crossfade, dann multipliziert: `cos(x·π/2)·sin(y·π/2)` usw. (Summe der Quadrate immer 1) |

`mix` und `auto` gelten wie im Crossfade (`linear`, wenn alle vier die gleiche Form haben). **Warum so statt der Quadratwurzel der linearen Gewichte:** Die Wurzel hätte an den Enden unendliche Steigung, ein Eingang käme beim Aufwachen sofort mit hoher Lautstärke. Kosinus und Sinus steigen sanft an. Ein Pad ohne Eingänge (nur die Position als Eingänge `xy_x`, `xy_y`) ist erlaubt; die Ecken sind entweder **alle vier** gesetzt oder keine. Eingänge der Ecken sind Slots oder Morph-Knoten (kein Parameter-Morph über vier Eingänge in 1.1).

#### Verkettung: nur vorwärts

Jeder Knoten hat eine **Lage**: die größte Slot-Nummer unter seinen Eingängen (bei Knoten als Eingang zählt deren Lage). Ein Slot `n` darf einen Knoten nur lesen, wenn dessen Lage **kleiner als n** ist, sonst `SQN-P037`. Ein Morph-Knoten darf nur Slots und Morph-Knoten mit **kleinerer Nummer** lesen, das XY-Pad liest Slots und Morph-Knoten, aber kein Knoten liest das XY-Pad. Damit gibt es keine Schleife, kein Feedback (wie in Version 1 verlangt), und die Reihenfolge der Berechnung bleibt die sortierte Liste des Plans. Beim Verschieben von Slots prüft der Prüfer die Regel neu.

#### Rechenkosten und Stimmenzahl

- **Die Stimmenzahl hängt nie von der Position ab.** Der Prüfer rechnet den **schlimmsten Fall**: Beim Crossfade zählen beide Eingänge voll, beim XY-Pad alle vier, auch wenn sie an einem Ende schlafen. **Warum:** Hinge die Stimmenzahl von der Position ab, würde ein Regler in die Mitte gezogen mehr Rechenzeit brauchen als das Budget erlaubt, genau die Aussetzer, die die Kostenregel verhindern soll. Die Ersparnis an den Enden ist echte Entlastung des Prozessors, aber kein Grund für mehr Stimmen.
- **Parameter-Morph:** Es zählt Slot A einmal, B nur, wenn ihn etwas anderes liest, A ein zweites Mal, wenn ihn etwas anderes liest (siehe oben).
- **Knoten selbst:** ein fester Zuschlag je Knoten und Stimme (Mischen, Glättung, Phasenabgleich), im Kern in der Gewichte-Tabelle (`core/src/cost.cpp`) und **gemessen**, nicht geschätzt. Sicherheitsfaktor 1,15 und Eichung gelten unverändert. Eine Steuerformel kostet wie ein Control-Rate-Slot.
- **Warnung:** Senkt ein Morph die Stimmengrenze unter die Einstellung, gilt wie bisher die gelbe Meldung `SQN-P034`; ein Patch wird abgelehnt (`SQN-P033`), wenn eine Stimme im schlimmsten Fall das ganze Budget überschreitet.

#### NaN, Unendlich und Fehler

- Jeder Eingang des Knotens wird vor dem Mischen auf **±1e30 begrenzt, NaN wird 0** (wie die Summe in der Ausgangsstufe). **Warum:** Ein Slot kann bis zur Float-Grenze liefern; zwei solche Werte addiert wären Unendlich, und Unendlich mal Gewicht 0 ergibt NaN.
- Eine Steuerformel mit NaN setzt die Position auf den letzten gültigen Wert (am Notenstart 0); Unendlich wird auf 0 bis 1 geklemmt. Die Gewichte sind immer endlich und höchstens 1.
- Hat ein Eingang-Slot einen Formelfehler, liefert er wie bisher die letzte funktionierende Fassung oder 0, der Knoten rechnet weiter. Hat ein Knoten selbst einen Fehler (`SQN-P036` bis `SQN-P038`), liefert er 0 und der Patch läuft sonst weiter, wie bei jedem Formelfehler.
- Ändert sich ein Patch im Betrieb, gilt die Regel „Patch-Tausch“ (Abschnitt „Block-Unabhängigkeit“): laufende Stimmen behalten den alten Knoten, neue Noten den neuen. Für den Wechsel eines ganzen Patches gilt die Ausnahme aus „Modrad und Sustain-Pedal (1.1.1)“, Regel 14.

#### Neue Fehler-IDs (entschieden; Texte und Hilfeseiten stehen im Katalog)

| ID | Bedeutung |
|---|---|
| `SQN-P036` | Knoten-Eingänge haben verschiedene Einheit oder eine nicht erlaubte Rolle (Gate, Note-Index) |
| `SQN-P037` | Slot liest einen Knoten, dessen Lage nicht kleiner ist (Vorwärtsregel), oder ein Knoten liest einen späteren |
| `SQN-P038` | Parameter-Morph: die Slots haben nicht die gleiche Form |
| `SQN-P039` | Steuerformel des Knotens ungültig (Fehler im Text; Position bleibt wie zuletzt) |

Dokumentregeln (Eingang zeigt auf einen Slot, den es nicht gibt; Slot löschen, den ein Knoten liest) haben eigene `SQN-C`-Nummern (`SQN-C025` bis `SQN-C027`). Ein Slot, den ein Knoten liest, lässt sich nicht löschen, bis der Knoten ihn nicht mehr braucht. Im Canvas gilt seit dem 25.12.2026 „Slot löschen“ aus `SPEC-oberflaeche-v1.0.md`: Kann der Eingang des Knotens auf eine andere Quelle wechseln, wird der Slot gelöscht; sonst wird nichts gelöscht, und die Meldung nennt den Knoten. **Warum:** Wie bei Bindungen soll keine Automation und kein Morph still verloren gehen.

#### Entscheidungen (Maxx, 20.12.2026)

Alle zehn Empfehlungen der Entwurfsfassung sind angenommen, außer dass die Namen anders lauten (Punkt 2). Ebenfalls entschieden: die Host-Parameter `morph1` bis `morph4`, die Steuerformel, das Löschverbot für Slots, die ein Knoten liest, und die Fehler-IDs `SQN-P036` bis `SQN-P039`.

1. **Morph-Knoten:** 4 (`morph1` bis `morph4`). Mehr lässt sich später hinten anhängen, weniger nicht.
2. **Namen in Formeln:** `morph1` bis `morph4` (Ausgang des Knotens), `xy`, `xy_x`, `xy_y`. **Nicht** `mo1`: das wäre leicht mit dem Macro `m1` zu verwechseln, und die Vervollständigung im Editor macht den langen Namen billig. `morph1` heißt in einer Formel immer der **Ausgang** des Knotens; die Position steckt im gleichnamigen Host-Parameter und ist in Formeln nicht lesbar.
3. **Slots mit Zustand schlafen nie.** Das gilt nur für die Ersparnis, nicht für die Stimmenzahl.
4. **Kein Knoten als direkter Klangausgang:** Ein Durchreich-Slot (`morph1`) kostet fast nichts und lässt Engine und Ausgangsstufe unverändert.
5. **Eckenreihenfolge des XY-Pads:** Lesereihenfolge (A oben links).
6. **Glättungszeit:** fest 10 ms; einstellbar nur, wenn der Hörtest es verlangt.
7. **Parameter-Morph:** linear in den Reglerwerten; logarithmisch später als Zusatzoption.
8. **Steuerformel ersetzt den Parameter.** Wer beides will, baut ein Macro (`m1`) in die Formel ein.
9. **Gate und Note-Index sind keine Morph-Eingänge** (später lockerbar).
10. **Format-Version nur bei Bedarf erhöhen:** `formatVersion` 2 nur, wenn der Patch Morph oder ein vom Standard abweichendes XY-Pad enthält. Siehe `SPEC-patchformat-v1.0.md`.

### Konstanten und Regler

Eine getippte Zahl wird **nicht** von selbst zum Regler (Entscheidung Maxx, 24.12.2026: Eine Formel mit zehn Zahlen hätte auf einen Schlag zehn namenlose Regler). Regler kommen aus `k1` bis `k64` in der Formel, aus Bausteinen, aus Vorlagen und aus dem Würfel. Zahlen, die schon an einem Regler hängen, behalten ihre feste Kennung im Patch: Ändert sich der Text, behalten unveränderte Zahlen ihren Regler und ihre Automation. Die frühere Regel (jede Zahl außer 0, 1, 2 und Exponenten bekommt einen Regler, festpinnen möglich) gilt nicht mehr.

**Zahl zum Regler machen (Entscheidung Maxx, 24.12.2026).** Rechtsklick auf eine Zahl in der Formel eines Slots (Tastatur: Umschalt+F10 mit der Schreibmarke in der Zahl). Regeln:

1. Die Zahl wird im Text durch `k<n>` ersetzt; `n` ist der kleinste Regler, den keine Formel liest, der an keinem Macro und keiner Zahl hängt, nicht gesperrt und nicht verändert ist (Wert 0, ohne Namen, Bereich 0 bis 1). Er bleibt ohne Namen.
2. Wert und Vorgabe sind die Zahl. Bereich wie bei jeder Zahl, die einen Regler übernimmt: 0 bis 1 oder 0 bis 10ⁿ. Gäbe der Host (er speichert 0 bis 1 des Bereichs) die Zahl darin nicht bitgenau zurück, ist das obere Ende die nächste Zweierpotenz.
3. Ein Minus davor bleibt in der Formel (`-0.5` wird `-k3`, der Regler steht auf 0,5).
4. Formel und Regler sind **ein** Rückgängig-Schritt. Kennungen an Zahlen dahinter rücken mit.
5. **Der Klang ist bitgenau gleich**, und das wird vor dem Ändern geprüft (kompilierte Programme beider Fassungen). Ein Test macht jede Zahl jedes Werks-Presets und jeder Vorlage zum Regler und vergleicht die Ausgabe Sample für Sample.
6. Wählt SQN wegen des Reglers selbst ein anderes Oversampling (Shaper) oder eine andere Mischung (Morph-Knoten, Pad), wird die bisherige fest eingetragen.
7. Gesperrt ist der Eintrag, mit Grund darunter: Die Stelle würde anders gerechnet (Hochzahlen 0 bis 4 werden ausmultipliziert und was davon abhängt), die Zahl hat schon einen Regler, ein Morph-Knoten braucht sie fest, der Patch würde weniger Stimmen spielen, die Zahl ist zu groß. Kein freier Regler oder ein Formelfehler: Der Eintrag ist wählbar, die Meldung steht in der Statuszeile.

### Version im Patch

Jeder Patch speichert eine Sprachversion für alle seine Formeln (zunächst 1). Eine neue Version bringt eine Migration und Tests mit alten Patches.

## Rechenregeln und die 15 Stolpersteine

Alle 15 Befunde des Mathe-Reviews sind hier als verbindliche Regel der Sprache festgelegt: zehn aus den Vorlagen-Formeln, fünf aus bestehenden Plan-Abschnitten. Sie stehen vor dem ersten Code fest, weil sie sich später nur mit Migration ändern lassen.

### Allgemeine Rechenregeln

| Regel | Festlegung | Warum |
|---|---|---|
| Division | Nenner mit Betrag unter 1e-9 wird zu ±1e-9 (Vorzeichen des Nenners, bei genau 0 wird es +1e-9) | Division durch null würde unendlich liefern |
| log | Argument mindestens 1e-30 | log(0) ist minus unendlich |
| sqrt | Argument mindestens 0 | Wurzel aus negativen Zahlen ist keine Zahl |
| pow | Ganzzahliger Exponent: Vorzeichen der Basis bleibt. Sonst Betrag der Basis. Basis genau 0: `0^0` = 1, `0^y` = 0 für y > 0, `0^y` für y < 0 wie Division durch 0 (rund 1e9) | Negative Basis mit krummem Exponenten ist keine Zahl. Ein Regler, der auf 0 fährt (`pow(k1, 0)`, `k1^(-1)`), darf nie unendlich liefern |
| arcsin, arccos | Argument auf −1 bis 1 geklemmt | Rundung liefert sonst 1,0000001 und damit NaN |
| mod und `%` | x − y·floor(x/y), Ergebnis immer von 0 bis y, auch für negative x | C++ rundet zur Null hin, dann stimmen negative Werte nicht |
| Notbremse | Ist ein Ergebnis trotzdem NaN oder unendlich, wird es 0, der Slot wird gelb: „Formel liefert ungültige Werte“ | NaN darf nie den Ausgang erreichen |
| Denormale Zahlen | Flush-to-zero im Audio-Thread, auch auf Apple Silicon | Winzige Zahlen rechnen 10- bis 100-mal langsamer |
| Phase | Umdrehungen 0 bis 1, doppelte Genauigkeit, nach jedem Sample reduziert. FM integriert, PM addiert | Große Phasenwerte verlieren Genauigkeit |
| Integrator `integ` | Startet bei jeder Note bei 0, Obergrenze ±10 000, innerer Zustand in doppelter Genauigkeit (entschieden am 19.12.2026) | Ein Gleichanteil lässt ihn sonst endlos wachsen. Über etwa 10 000 wird der Wert in einfacher Genauigkeit zu grob (Auflösung bei 10 000 etwa 0,001) |
| Höchste Frequenz | Jeder Baustein deklariert sie, Verzerrer auch den Grad der Nichtlinearität | Der Prüfer kann Unterabtastung erkennen |
| ADAA | Zusätzlich zum Oversampling für tanh, Clip und Wavefolder, mit Rückfall bei winzigen Unterschieden | Oversampling allein reicht bei starker Verzerrung nicht. Standard bei verzerrendem Shaper-Slot: 4-faches Oversampling plus ADAA. 2-fach genügt bei leichter Verzerrung, 8-fach gibt es als Qualitätsoption (sprengt bei 32 Stimmen das Rechenbudget) |
| Mathe-Bibliothek | Eigene Funktionen aus +, −, ×, ÷, Genauigkeit etwa relativ 1e-7, gegen mpmath getestet | Systembibliotheken weichen in den letzten Stellen ab |

**Regel für pow:** Ist der Exponent eine ganze Zahl, rechnet pow normal mit Vorzeichen: `(-2)^3` = −8, `(-2)^2` = 4. Bei einem krummen Exponenten gilt der Betrag der Basis: `(-8)^(1/3)` = 2. Ein Exponent zählt als ganzzahlig, wenn er genau eine ganze Zahl ist. Dadurch verhält sich `^` bei ganzen Exponenten wie in der Schulmathematik und liefert trotzdem nie NaN.

**Regel für pow(0, y)** (entschieden am 19.12.2026): `0^0` = 1, `0^y` = 0 für y > 0, und `0^y` für y < 0 gilt wie `1 / 0` mit der Divisionsregel: Der Nenner wird zu ±1e-9, das Ergebnis ist endlich und liegt bei etwa 1e9, nie unendlich. Das gilt nur für eine Basis, die genau 0 ist. Es ist wichtig, wenn ein Regler auf 0 fährt, zum Beispiel bei `pow(k1, 0)` oder `k1^(-1)`.

**Regel für `integ(x)`** (entschieden am 19.12.2026): Der Integrator summiert `x` über die Zeit und startet bei jeder Note bei 0. Sein Wert ist auf ±10 000 begrenzt, sein innerer Zustand wird in doppelter Genauigkeit geführt. Warum: Hat `x` einen Gleichanteil, wüchse der Wert sonst ohne Ende. Und über etwa 10 000 wird eine Zahl in einfacher Genauigkeit zu grob, denn bei 10 000 beträgt die Auflösung nur noch etwa 0,001.

### Befunde in den Vorlagen-Formeln

| Nr. | Formel | Problem im Rechner | Regel der Sprache |
|---|---|---|---|
| 1 | Herzschlag (Gauß) | Wiederholung über den Nachkommaanteil schneidet die Glocke am Periodenrand ab, das ergibt einen Sprung | `wrapdist(x, c)` = (x − c) − round(x − c), periodische Kurven rechnen damit |
| 2 | Wassertropfen (Minnaert) | Liefert nur eine Frequenz (etwa 3,26 Hz geteilt durch den Radius in m), keine Welle | Baustein mit Radius als Zeitverlauf, läuft als Pitch-Kurve, Phase wird integriert |
| 3 | Sirene (Kosinus) | Springt r, springt der Kosinus mitten in der Schwingung, es knackt | Frequenzwechsel immer über aufintegrierte Phase, nie über ein geändertes r im Kosinus |
| 4 | Arpeggio (arcsin(sin)) | sin liegt durch Rundung knapp über 1, arcsin liefert NaN. Stufen kommen als 0,9999999 | arcsin klemmt, Stufen werden gerundet statt abgeschnitten, eingebautes `tri()` ohne Trigonometrie |
| 5 | Achterbahn (stückweise) | Negative Skalenindizes wie −7 runden in C++ zur Null hin, die Oktave stimmt nicht | Skalenindizes mit floor-Division und floor-Rest. Der Sprung am Zyklusende gehört zur Vorlage |
| 6 | Klavier 2^((n−49)/12) | Wiederholtes Multiplizieren mit 2^(1/12) häuft Rundungsfehler an | `mtof()` rechnet direkt mit exp2, A4 einstellbar |
| 7 | Distortion tanh(k·sin)/tanh(k) | Bei k nahe 0 entsteht 0/0. Bei k = 27 fast ein Rechteck, Aliasing bei hohen Tönen | Unter k = 0,001 linear, k nach oben auf 30 begrenzt (entschieden am 19.12.2026), zusätzlich ADAA. Standard ist 4-faches Oversampling mit ADAA |
| 8 | 1/x-Sinus | Höchste Momentanfrequenz rund 1.240 Hz bei 140 BPM, Control-Rate tastet zu grob ab | Baustein nennt seine höchste Frequenz, Prüfer warnt oder hebt auf Audio-Rate |
| 9 | Gravitationswelle (Chirp) | (t_c − t)^(−3/8) wird bei t_c unendlich | Abstand nach unten begrenzt, Phase geschlossen proportional zu −(t_c − t)^(5/8), kein Integrator |
| 10 | Final Boss | Vorlage nennt nur den Herzschlag, Beats und Sekunden vermischt | Herzschlag steuert Lautstärke und Drive eines verzerrten Oszillators. `beat` und `t` sind getrennte Eingänge |

### Korrekturen an bestehenden Plan-Stellen

| Nr. | Stelle | Problem | Regel |
|---|---|---|---|
| 11 | Morph-Crossfade | Equal-Power nach Phasenabgleich hebt die Mitte um bis zu 3 dB an | Gleicher Baustein-Typ nach Phasenabgleich: linear. Verschiedene Formeln: Equal-Power. Umschaltbar |
| 12 | Pegel bei Unison | 1/√N gilt nur für zufällige Startphasen | Bei Phase-Reset (Kick, Percussion) gilt 1/N, der Limiter ist nur Sicherheitsnetz |
| 13 | Quantisierer | Rechnen in Hz und harte Schwelle führen zu Flattern | In Halbtönen, Glide exponentiell in Halbtönen, Totbereich etwa 0,1 Halbton, y = x + s·(q(x) − x), Skalenperiode als Parameter (12) |
| 14 | Chaos-Bausteine | Bibliotheksfunktionen liefern auf jedem System andere Folgen | Nur +, −, × in doppelter Genauigkeit. Lorenz mit RK4 und festem Zeitschritt, Ausgabe mit festen Konstanten auf −1 bis 1. Logistisch: r von 3,57 bis 4, Wert zwischen 1e-6 und 1 − 1e-6 |
| 15 | Feedback (später) | Rückkopplung kann instabil werden | Begrenzer wie tanh in der Schleife, Verstärkung unter 1, Zufallstest. In Version 1 verbietet der Prüfer Zyklen |

### Einheiten je Rolle

| Rolle | Eingang | Ausgang | Rate |
|---|---|---|---|
| Osc | `ph` in Umdrehungen, 0 bis 1 | −1 bis 1 | schnell |
| Pitch | — | Halbtöne relativ zur Note, Hz nur über `mtof()` | langsam |
| Amp | — | linear 0 bis 1, `db()` als Hilfe. Muss den Ausklang nach dem Loslassen definieren | langsam |
| Filter | — | Cutoff in Halbtönen relativ zur gespielten Note (Keytracking). Für einen festen Cutoff zieht die Formel `note` ab, z. B. `69 - note` für 440 Hz. Typ (Tiefpass, Hochpass, Bandpass) und Resonanz sind Einstellungen des Patches, siehe „Filter, Unison und Ausgangsstufe“ | langsam |
| Shaper | `x` von −1 bis 1 | −1 bis 1 | schnell |
| Gate | — | 0 oder 1, Schwelle 0,5 mit Hysterese, etwa 0,45 und 0,55 | langsam |
| Note-Index | — | ganze Zahl, gerundet (halb von null weg), Stufe in der Skala; wirkt auf die Tonhöhe, siehe „Note-Index und Skalen (1.0.7)“ | langsam |

## Entscheidungen

Alle zehn Fragen sind am 19.12.2026 entschieden. Die Annahmen des Entwurfs sind alle bestätigt (siehe unten).

### Entscheidungen vom 19.12.2026

- [x] **1. Determinismus:** Mathe-Bibliothek, Zufall und Chaos-Bausteine sind auf Mac und Windows bitgleich, der Ausgang des ganzen Patches darf um weniger als −100 dB abweichen. Jede eingebaute Funktion nutzt die eigene Mathe-Bibliothek.
- [x] **2. pow mit negativer Basis:** Bei ganzzahligem Exponenten bleibt das Vorzeichen (`(-2)^3` = −8), sonst gilt der Betrag der Basis.
- [x] **3. Bedingungen:** Vergleichsoperatoren und `select(c, a, b)` gehören zur Sprache.
- [x] **4. Konstanten als Regler:** ~~Alle Zahlen außer 0, 1, 2 und Exponenten bekommen einen Regler.~~ Ersetzt (Entscheidung Maxx, 24.12.2026): Eine getippte Zahl wird nicht von selbst zum Regler.
- [x] **5. Verbindung Pitch zu Osc:** Jeder Osc-Slot wählt einen Pitch-Slot als Quelle, ohne Auswahl gilt die Note plus Pitch-Bend.
- [x] **6. Filter-Cutoff:** Halbtöne relativ zur gespielten Note, `note` hilft bei festen Werten.
- [x] **7. Taktart:** Aus der DAW, wenn alle Pflicht-DAWs sie zuverlässig melden, sonst im Plugin eingestellt. Geprüft im Host-Test in Phase 0. **Entschieden:** Live und Logic melden die Taktart (Test 19.12.2026), sie kommt aus der DAW. Die Einstellung im Plugin bleibt als Rückfall für Hosts, die sie nicht melden.
- [x] **8. Rechengenauigkeit:** Einfache Genauigkeit, nur Zeit, Beat und Phase doppelt. Messung in Phase 0.
- [x] **9. `sr` bei Oversampling:** `sr` ist die Samplerate des Slots nach Oversampling.
- [x] **10. Grenzwerte:** Obergrenze von k ist entschieden: k ≤ 30, weil die Kurve ab etwa k = 27 fast ein Rechteck ist und das Aliasing bei jeder Verdopplung von k nur noch um 3 bis 6 dB wächst. Standard für einen verzerrenden Shaper-Slot ist 4-faches Oversampling mit ADAA (2-fach bei leichter Verzerrung, 8-fach als Qualitätsoption). Integrator-Obergrenze (±10 000), Grenzen pro Slot und Kostenregel sind am 19.12.2026 entschieden (siehe Abschnitte Grenzen und Rechenkosten).

### Bestätigt am 19.12.2026 (früher Annahmen)

Alle zehn Vorschläge des Entwurfs sind bestätigt und gelten als Regeln der Sprachversion 1.

| Bereich | Regel |
|---|---|
| Zahlen | Exponentschreibweise erlaubt, Ziffer vor dem Punkt Pflicht |
| Namen | Kleinbuchstaben, Groß- und Kleinschreibung zählt, keine Kommentare in Version 1 |
| Vorrang | `-2^2` = −4, `^` rechts gebunden, Vergleiche nicht verkettbar |
| Eingänge | `t_off` ist 0 solange gehalten, `vel` und `m1`–`m8` von 0 bis 1, Shaper-Eingang heißt `x` |
| Funktionen | `sin1`/`cos1` in Umdrehungen, `gauss`, `delay`, `smooth`, `hold` als Namen, `round` von null weg (Regeln der Operatoren mit Zustand: Abschnitt „Operatoren mit Zustand“) |
| Raten | Control-Rate etwa alle 32 Samples, lineare Interpolation an der Kante zu Audio-Rate |
| Grenzen | 256 Knoten, Tiefe 32, 32 Zwischenwerte, 4096 Zeichen, höchstens 16 Operatoren mit Zustand pro Slot |
| Gate | Hysterese bei 0,45 und 0,55 |
| Begriffe | „Baustein“ heißt englisch „block“, Fehlerkennungen nach dem Muster `SQN-P012` |
| Division | Nenner genau 0 wird zu +1e-9 |

Nebenbei: CLAUDE.md nennt „8 role slots“ und zählt sieben Rollen auf. Das ist kein Widerspruch (8 Slots, 7 Rollen), sollte dort aber klarer formuliert werden.

## Entscheidungen (Maxx, 20.12.2026): Modrad und Sustain, 1.1.1

Alle neun Empfehlungen sind angenommen (Maxx, 20.12.2026). Die Fragen stehen unten mit ihrer Begründung; jeweils die *Empfehlung* gilt als Regel.

1. **Name des Eingangs: `modwheel` statt `mod`?** Es gibt schon die Funktion `mod(x, y)`, und Namen von Eingängen und Funktionen sind ein gemeinsamer, reservierter Namensraum. Ein Eingang `mod` würde die Funktion verdecken oder zu Fehlern führen (`mod(x, 1)` wäre unklar). *Empfehlung:* `modwheel` (eindeutig, passt zu `morph1`, `xy_x`). Alternativ `mw`, aber das liest keiner. Der Entwurf benutzt `modwheel`.
2. **14 Bit (CC 33 als Feinanteil)?** *Empfehlung:* nein in 1.1.1. 127 Stufen mit 10 ms Glättung klingen glatt, und kaum ein Gerät sendet das LSB. Nachrüsten geht später ohne Patch-Änderung.
3. **Eingang für das Pedal selbst (`pedal`, 0 oder 1)?** Der Plan nennt das Sustain-Pedal unter den „Formel-Eingängen“, doch dieser Entwurf lässt `gate` 1, solange das Pedal hält, und braucht deshalb keinen. *Empfehlung:* jetzt nicht. Wer Pedal-abhängigen Klang will (z. B. Resonanz bei Pedal), bekommt `pedal` später als reine Ergänzung, ohne dass irgendetwas bricht. Sag Bescheid, wenn Du ihn schon jetzt willst; er wäre global, 0 oder 1, ungeglättet. **Nachtrag (Entscheidung Maxx, 24.12.2026):** Das Pedal als Formel-Eingang entfällt.
4. **Dieselbe Taste noch einmal bei Pedal unten (Poly):** alte Stimme normal loslassen und neue Stimme starten (Regel 5), oder beide weiterklingen lassen? *Empfehlung:* wie im Entwurf. Beide klingen zu lassen stapelt bei schnellen Wiederholungen Stimmen, und der Stimmenklau (Regel 6) müsste öfter eingreifen. Ein Neustart derselben Stimme würde knacken.
5. **Standalone ohne Rad und Pedal:** Der Plan sagt dazu nichts. Die Testperson hat keine DAW und wahrscheinlich keine Controller-Hardware. *Empfehlung:* In der Bildschirm-Klaviatur ein senkrechter Schieber „Mod“ (0 bis 1) neben dem Pitch-Rad und ein Schalter „Sustain“ (Umschalter, Tastenkürzel Leertaste). Beide senden dasselbe interne Ereignis wie ein MIDI-Gerät (und werden gespeichert wie die anderen Einstellungen der App nicht, weil es Spielgesten sind). Gehört zu Paket 10 (Standalone-App).
6. **Pedal bei Transport-Stopp zurücksetzen?** Entwurf: nein, nur CC 123 und CC 121 setzen es zurück (Regeln 10 bis 13). *Empfehlung:* so lassen. Hosts, die beim Stopp nichts senden, würden sonst ein absichtlich gehaltenes Pedal (Live-Spiel, Pause im Song) abrupt loslassen. Falls im Live-Test ein Host hängende Stimmen hinterlässt, wird das gemessen und neu entschieden.
7. **Stimmenklau-Reihenfolge (Regel 6):** ausklingende, dann pedalgehaltene, dann gespielte Stimmen. *Empfehlung:* so. Falls der Kern heute anders ordnet (Prüfung bei der Umsetzung), bleibt das Bestehende für „ausklingend“ und nur (b) kommt neu dazu.
8. **Controller-Reset CC 121 (Regel 12):** Der Plan nennt ihn im Host-Test, aber die Aufgabe nennt nur CC 1, 64, 120, 123. *Empfehlung:* mit aufnehmen (dieselbe Mechanik, wenig Aufwand, manche Hosts schicken ihn beim Start).
9. **Host-Test:** In Live (VST3) prüfen, dass CC 1 und 64 wirklich als MIDI ankommen (VST3 bildet Controller teils über eine Zuordnungsschnittstelle ab; der Pitch-Bend ist ein Beispiel, das schon geht). Wichtig, weil die Host-Parameter eingefroren sind und **kein** Parameter für Rad oder Pedal dazukommen darf. *Empfehlung:* eigener Eintrag im Handtest-Fenster (Paket 12) und im Live-Skript.
