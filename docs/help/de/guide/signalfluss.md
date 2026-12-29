# Der Weg des Klangs: Signalfluss von der Taste bis zum Ausgang

Diese Seite erklärt in einfachen Worten, was in Sine Qua Non (Formel-Synthesizer) passiert, vom Tastendruck bis zum Ton aus dem Lautsprecher. Du brauchst weder Synthesizer-Wissen noch eine DAW. Etwas Mathe hilft, mehr nicht. Lesezeit: etwa 10 Minuten. Neu hier? Fang mit [Erste Schritte](erste-schritte.md) an.

**Schütz Deine Ohren:** Ein Synthesizer kann plötzlich sehr laut werden, also fang mit kleiner Lautstärke an, besonders mit Kopfhörern.

Die kurze Fassung:

```
Taste (Computer-Tastatur, Bildschirm-Klaviatur, MIDI)
  |  Notennummer, Anschlagstärke, Rad, Pedal
  v
Stimme (je Note eine, bei Unison mehrere)
  |  jede Stimme rechnet Deine Formeln aus (bis zu 8 Slots):
  |
  |   Note-Index --> Tonhöhe
  |   Pitch ------->  (Halbtöne dazu)
  |   Osc  (Signal, ph)   [Shaper (x)  verformt es]
  |        |
  |        v
  |      Filter --> Gate --> Amp  --> (Ausblenden, falls verdrängt)
  |        |
  |        v
  |      Unison: Verteilung links/rechts
  v
Summe aller Stimmen (links und rechts)
  v
Effekte: Chorus --> Delay --> Hall
  v
Master-Pegel --> Gleichanteil-Filter --> Limiter (-1 dBFS)
  v
Ausgang (Lautsprecher, Aufnahme)
```

## 1. Eine Taste wird gedrückt

Egal, woher die Taste kommt, am Ende steht immer dasselbe: eine **Notennummer** und eine **Anschlagstärke**.

| Quelle | Was passiert |
|---|---|
| Computer-Tastatur (nur Standalone-App) | A S D F G H J K L sind die weißen Tasten, W E T Z U O P die schwarzen. Y und X ändern die Oktave. A ist in der Grundstellung das C4 (Notennummer 60). Die Anschlagstärke ist fest 0,8. |
| Bildschirm-Klaviatur | Klick auf eine Taste, ebenfalls Anschlagstärke 0,8. |
| MIDI-Keyboard | Die Anschlagstärke kommt von Deinem Spiel. Ein angeschlossenes MIDI-Gerät wird automatisch eingeschaltet. |

- **Notennummer:** eine ganze Zahl pro Taste. 69 ist das A4 mit 440 Hz. Jede Zahl mehr ist ein **Halbton** höher. Formeln lesen sie als `note`, die Frequenz in Hz als `freq`.
- **Anschlagstärke:** 0 bis 1, in Formeln `vel`.
- **Mod-Rad** (Schieber „Mod“ oder MIDI-Controller 1): in Formeln `modwheel`, 0 bis 1. Es gilt für alle Stimmen gleich und wird über etwa 10 ms geglättet, damit es nicht knistert.
- **Pitch-Rad:** verbiegt die Tonhöhe aller klingenden Töne, standardmäßig um bis zu ±2 Halbtöne (einstellbar bis ±24). Es fließt in `freq` ein, wird über etwa 5 ms geglättet und federt beim Loslassen zurück.
- **Haltepedal** (Schalter „Halten“, Leertaste oder MIDI-Controller 64): Lässt Du eine Taste los, während das Pedal unten ist, klingt der Ton weiter, als wäre die Taste noch gedrückt (`gate` bleibt 1). Erst wenn das Pedal hoch geht, beginnt der Ausklang.

### Stimmen

Eine **Stimme** ist eine klingende Note mit eigener Uhr und eigenem Gedächtnis. Jeder Tastendruck startet eine neue Stimme, die bei null anfängt: Ihre Zeit `t` zählt die Sekunden seit dem Anschlag. Lässt Du die Taste los, zählt `t_off` die Sekunden seit dem Loslassen, und `gate` wird 0.

- **Polyphonie** ist die Zahl der Stimmen, die gleichzeitig klingen dürfen (1 bis 32, Standard 16). Sind alle belegt, **weicht die älteste Stimme**: Sie wird in 2 ms ausgeblendet (kein Knacken). Zuerst trifft es Stimmen, die schon im Ausklang sind, dann solche, die nur das Pedal hält, dann gespielte.
- **Stimmen-Modus:** *Poly* gibt jeder Taste eine eigene Stimme. *Mono* hat nur eine Stimme, die letzte Taste gewinnt. *Legato* ist wie Mono, aber ein neuer Anschlag bei gehaltener Taste startet die Note nicht neu: Die Stimme läuft weiter und gleitet in der Gleiten-Zeit zur neuen Tonhöhe.
- Eine Stimme endet von selbst, wenn sie nach dem Loslassen leise genug geworden ist (Amp unter 0,00001), spätestens 30 Sekunden nach dem Loslassen. Ohne Amp-Slot endet sie sofort mit einer 2-ms-Blende.

## 2. Was jede Stimme rechnet: die 8 Slots

Jeder **Slot** hat eine **Formel** und eine **Rolle**. Die Rolle legt fest, was die Zahl bedeutet, die die Formel liefert. Du hast bis zu 8 Slots.

| Rolle | Was die Formel liefert | Rechenrate | Beispiel |
|---|---|---|---|
| **Osc** | das Klangsignal, −1 bis 1. Eingang `ph` (Phase, siehe unten) | schnell | `sin(tau * ph)` |
| **Pitch** | Halbtöne, die zur Note addiert werden (Vibrato, Tonhöhen-Fall). Wirkt auf die Osc-Slots, die ihn als Tonhöhen-Quelle wählen | langsam | `0.3 * sin(tau * 5 * t)` |
| **Amp** | Lautstärke 0 bis 1. Sie bestimmt auch den **Ausklang** nach dem Loslassen | langsam | `exp(-t * 3)` |
| **Filter** | Eckfrequenz in Halbtönen über oder unter der gespielten Note | langsam | `12 + 36 * exp(-t * 6)` |
| **Shaper** | verformt das Signal. Eingang `x` (−1 bis 1) ist das Signal, das hereinkommt | schnell | `tanh(3 * x)` |
| **Gate** | 0 (still) oder 1 (offen), zum Beispiel für Rhythmen | langsam | `select(frac(beat * 2) < 0.5, 1, 0)` |
| **Note-Index** | eine ganze Zahl: die Stufe in einer Skala (Arpeggio) | langsam | `mod(floor(beat * 4), 4)` |

**Rechenrate schnell/langsam:** Schnelle Slots (Osc, Shaper) rechnen für jedes einzelne Audio-Sample, bei 48 kHz also 48 000-mal pro Sekunde. Langsame Slots rechnen etwa 1500-mal pro Sekunde. Das genügt für Lautstärke und Filter und spart Rechenzeit. Liest ein schneller Slot einen langsamen, werden die Werte dazwischen geradlinig verbunden, sonst hörte man Stufen. Der Note-Index ist die Ausnahme: Er springt von Stufe zu Stufe.

### Was Formeln lesen können (Eingänge)

| Name | Bedeutung |
|---|---|
| `ph` | Phase, nur im Osc: wo die Schwingung gerade steht, in Umdrehungen von 0 bis 1 |
| `t`, `t_off`, `gate` | Sekunden seit dem Anschlag, Sekunden seit dem Loslassen, Taste gehalten (1) oder nicht (0) |
| `note`, `freq`, `vel` | Notennummer, Frequenz in Hz (mit Pitch-Rad), Anschlagstärke |
| `x` | nur im Shaper: das Signal, das hereinkommt |
| `beat`, `beat_frac`, `bar` | Position in Beats (Viertelnoten), deren Nachkommateil, Position im Takt. In der Standalone-App läuft der Beat-Zähler mit dem eingestellten Tempo (Stopp hält ihn an, Start setzt ihn auf 0) |
| `k1` bis `k64` | Regler |
| `m1` bis `m8` | Macros |
| `s1` bis `s8` | Ausgang eines anderen Slots |
| `modwheel`, `xy_x`, `xy_y` | Mod-Rad, Lage des XY-Pads |
| `morph1` bis `morph4`, `xy` | Ausgang eines Morph-Knotens oder des XY-Pads |
| `pi`, `tau`, `phi`, `e` | Konstanten (`tau` ist 2 · π) |

Nicht jede Rolle darf alles lesen (`ph` nur im Osc, `x` nur im Shaper). Die Referenz sagt es bei jedem Eintrag.

### Phase in Umdrehungen

Ein Ton ist eine Schwingung, und `ph` sagt, wo sie gerade steht: 0 ist der Anfang, 0,5 die Hälfte, 1 wieder der Anfang. Die Engine zählt `ph` pro Sample um `freq / Samplerate` weiter und beginnt bei 1 wieder bei 0. Deshalb macht `sin(tau * ph)` genau eine Sinus-Schwingung pro Umdrehung und klingt mit der Tonhöhe der Taste. Das `tau` rechnet Umdrehungen in den Winkel um, den `sin` erwartet. Die Pitch-Slots und das Pitch-Rad ändern, wie schnell `ph` läuft. Hat ein Osc keinen Pitch-Slot als Quelle, gilt die Note plus Pitch-Rad.

### Beginn der Schwingung: gleich oder wechselnd

Normalerweise beginnt jeder Anschlag an derselben Stelle der Schwingung: Ein Kick klingt bei jedem Treffer gleich. Im Reiter „Klang“ kannst Du **Beginn der Schwingung** auf **wechselnd** stellen. Dann beginnt `ph` bei jedem Anschlag woanders, für alle Osc-Slots und jede Unison-Stimme. Flächen, Bässe und breite Leads wirken so lebendiger.

Der Preis: Die Stelle hängt von der Taste und von der Position im Song ab. Abspielen und Bounce an derselben Stelle klingen gleich, ein **verschobener Clip klingt etwas anders**. Bei gestoppter DAW klingt jeder Anschlag anders, ohne dass Du ihn gezielt wiederholen kannst. Breite Klänge (Unison) setzen unterschiedlich laut ein. Formeln, die statt `ph` mit `t` oder `phasor(f)` arbeiten, ändern sich nicht.

### Reihenfolge und „nur nach vorn lesen“

Zuerst rechnet der Note-Index (er legt die Tonhöhe fest, die alle anderen sehen), dann die Slots von 1 bis 8. **Ein Slot liest nur Slots mit kleinerer Nummer** (`s1` bis `s(n−1)`). Das ist die Regel „Verkettung nur vorwärts“. Sie gilt, weil jeder Slot damit zu jedem Zeitpunkt alle seine Eingaben schon fertig hat. Ein Slot, der sich selbst oder einen späteren Slot läse, bräuchte einen Wert aus der Zukunft oder eine Rückkopplung, die es in Version 1 nicht gibt. In der Oberfläche läuft der Canvas deshalb von links nach rechts.

### Wie aus den Slots ein Ton wird

1. **Das Signal** kommt vom **letzten Osc- oder Shaper-Slot** (die höchste Nummer). Weitere Osc-Slots darunter sind nur Zutaten, die ein anderer Slot als `sN` liest. Ein Shaper liest als `x` den nächsten Osc- oder Shaper-Slot mit kleinerer Nummer.
2. Das Signal geht durch den **Filter**. Typ (Tiefpass, Hochpass, Bandpass) und Resonanz sind Einstellungen des Patches. Die Resonanz kann auch ein [Macro](macros.md) steuern. Der Filter-Slot liefert nur die Eckfrequenz, relativ zur Note: Das Filter folgt der gespielten Tonhöhe.
3. Dann das **Gate**: Das Signal wird mit der Zahl des Gate-Slots (0 bis 1) multipliziert.
4. Dann der **Amp**: Das Signal wird mit der Lautstärke (0 bis 1) multipliziert.
5. Wurde die Stimme verdrängt, blendet sie hier in 2 ms aus.
6. **Unison** (1 bis 8 Stimmen pro Note, leicht gegeneinander verstimmt, Verstimmung in Cent: 100 Cent sind ein Halbton): Jede Unison-Stimme bekommt einen Platz im Stereobild (Breite 0 bis 1) und den Pegel 1/√N, damit viele Stimmen nicht viel lauter werden. Tiefe Anteile unter 120 Hz bleiben in der Mitte, damit der Bass in Mono nicht ausgelöscht wird. Unison-Stimmen zählen zur Polyphonie.

**Überabtastung und ADAA:** Ein Shaper erzeugt neue hohe Töne, die über die halbe Samplerate hinaus „zurückfalten“ und falsch klingen würden (Aliasing). Dagegen rechnet er je nach Formel automatisch mit 2-, 4- oder (nie automatisch) 8-fach höherer Rate und glättet scharfe Knicke mit ADAA, und das ohne Verzögerung (Latenz 0).

**Morph-Knoten und XY-Pad:** Bis zu 4 Morph-Knoten blenden zwei Slots gleicher Art stufenlos ineinander (Position 0 = nur A, 1 = nur B). Das XY-Pad mischt vier Eingänge A bis D nach der Lage des Punktes. Beim *Crossfade* rechnen beide Slots, beim *Parameter-Morph* nur eine Formel mit überblendeten Reglerwerten. Ein Knoten ist kein Ausgang: Ein späterer Osc- oder Shaper-Slot muss ihn lesen, zum Beispiel mit der Formel `morph1`.

## 3. Alle Stimmen zusammen

```
Stimmen (links/rechts) --> Summe
   --> Chorus --> Delay --> Hall
   --> Master-Pegel --> Gleichanteil-Filter --> Limiter --> Ausgang
```

1. **Summe:** Die Stimmen werden je Seite (links, rechts) addiert.
2. **Effekte** in fester Reihenfolge: **Chorus** (macht den Klang breiter und lebendiger), **Delay** (Echo, mit Notenwert im Tempo oder in Millisekunden), **Hall** (Raum). Jeder hat Ein/Aus und Dry/Wet („trocken/nass“, 0 = nur Originalton, 1 = nur Effekt, mit gleichbleibender Lautstärke dazwischen). Ein Effekt, der aus ist, kostet keine Rechenzeit.
3. **Master-Pegel:** Lautstärke des Ganzen in dB (Standard −6 dB), weich verändert. Der Patch bringt außerdem eine feste Pegelangleichung mit, damit Klänge ähnlich laut sind.
4. **Gleichanteil-Filter:** schneidet ein stehendes „Dauer-Plus“ unter etwa 5 Hz ab, das man nicht hört, das aber Platz im Pegel frisst.
5. **Limiter:** begrenzt auf −1 dBFS und biegt Spitzen weich ab, ohne Verzögerung. Du kannst ihn in den Patch-Einstellungen ausschalten, dann kann der Ausgang über 0 dBFS gehen.
6. Zuletzt wird sichergestellt, dass nur endliche Zahlen hinausgehen (nie `NaN` oder unendlich). Dann geht es an den **Ausgang** und, wenn Du aufnimmst, in die WAV-Datei (nach dem Limiter, also so, wie Du es hörst).

**Schwänze:** Die Effekte stehen hinter den Stimmen. Ein Echo oder Hall klingt deshalb weiter, nachdem alle Noten zu Ende sind. Auch die MIDI-Meldung „Alle Töne aus“ schneidet ihn nicht ab, nur der Knopf „Panik“. Ein Preset-Wechsel schneidet nichts ab. Der Ein/Aus-Schalter eines Effekts blendet ihn in 50 ms aus.

## 4. Wo Regler, Macros und Automation eingreifen

| Was | Wo es wirkt |
|---|---|
| **Regler** `k1` bis `k64` | Eine Formel liest einen Regler, wenn Du `k1` bis `k64` hineinschreibst. Bausteine, Vorlagen und der Würfel bringen ihre Regler selbst mit. Eine Zahl, die Du tippst, bekommt keinen Regler; mit Rechtsklick auf die Zahl kannst Du sie zum Regler machen. Der Regler wirkt **mitten in der Formel**, in jedem Slot, der diesen Regler liest. Änderungen gelten ab dem nächsten Rechenblock. |
| **Macros** `m1` bis `m8` | Zwei Wege: Eine Formel liest `m1` direkt. Oder Du bindest ein Macro per Rechtsklick an einen Regler: Der Regler liest dann „von + Macro · (bis − von)“, und das Macro hat Vorrang vor der Automation des Reglers. |
| **Automation und MIDI-Learn** | In einer DAW automatisiert der Host Regler, Macros und Einstellungen. In der Standalone-App ordnest Du per Rechtsklick auf Macro, Regler, Morph-Position, Master, Gleiten oder einen Effekt-Regler einen MIDI-Controller zu („MIDI-Learn“, Wert 0 bis 127 wird 0 bis 1). Die Zuordnung wirkt dort, wo der Regler wirkt, nicht an einer eigenen Stelle im Fluss. |
| **Patch-Einstellungen** | Filtertyp und Resonanz (Schritt Filter), Unison (Schritt Unison), Stimmen-Modus, Stimmenzahl, Gleiten und Pitch-Bend-Bereich (Schritt „Eine Taste wird gedrückt“), Skala (Note-Index), Master und Limiter (am Ende), Effekte (hinter den Stimmen). |
| **Formel ändern** | Eine neue Formel wird nach 400 ms ohne Tippen übernommen. Ein Fehler lässt den letzten funktionierenden Klang stehen. |

## 5. Ein Beispiel zum Mittippen

Starte in der Standalone-App mit der Vorlage „Leer“ und wechsle oben mit dem Knopf „Experte“ in die Experten-Ansicht. Sie hat schon zwei Slots: einen Amp (Slot 1) und einen Osc (Slot 2) mit `sin(tau * ph)`. Spiele dabei immer wieder eine Taste, zum Beispiel A auf der Computer-Tastatur. Neue Slots („+ Slot hinzufügen“) kommen ans Ende der Liste.

1. **Nur der Osc:** Entferne zuerst den Amp-Slot („Slot entfernen“). Übrig bleibt `sin(tau * ph)`: ein reiner, runder Ton, ein Sinus. Er klingt, solange Du die Taste hältst, und endet beim Loslassen sofort (ohne Amp-Slot gibt es nur die 2-ms-Blende).
2. **Einen Amp-Slot hinzufügen:** `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12))`. Der Ton setzt in 5 ms ein (`t * 200` erreicht nach 5 ms die 1). Solange die Taste gehalten wird, ist `gate` 1 und der Rest der Klammer 1. Nach dem Loslassen wird `gate` 0, und `exp(-t_off * 12)` lässt die Lautstärke weich fallen (nach 0,1 Sekunden auf etwa ein Drittel). Das ist die Lautstärke über die Zeit.
3. Die Amp-Formel mit `* exp(-t * 3)` verlängern: `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12)) * exp(-t * 3)`. Der Ton verklingt jetzt von selbst, auch bei gehaltener Taste, wie eine gezupfte Saite. `exp(-t * 3)` fällt jede Sekunde auf etwa 5 %.
4. **Den Osc obertonreicher machen:** `0.5 * (sin(tau * ph) + 0.5 * sin(2 * tau * ph) + 0.33 * sin(3 * tau * ph) + 0.25 * sin(4 * tau * ph))`. Jede zusätzliche Sinus-Schwingung (doppelte, dreifache, vierfache Frequenz) fügt einen Oberton hinzu. Der Klang wird heller. Der Faktor 0,5 hält ihn leise genug.
5. **Einen Filter-Slot hinzufügen:** `12 + 36 * exp(-t * 6)`. Die Eckfrequenz startet 48 Halbtöne (vier Oktaven) über der Note und fällt in etwa einer halben Sekunde auf 12 Halbtöne (eine Oktave) darüber: Der Ton beginnt hell und wird dumpfer, ein „Wow“-Effekt. Der Filter lässt Tiefes durch und dämpft Hohes (Tiefpass ist der Standard).
6. **Einen Shaper-Slot hinzufügen** (er steht dann hinter dem Osc): `tanh(3 * x)`. `x` ist das Signal vom Osc. `tanh` biegt große Werte flach (wie eine Übersteuerung). Das macht den Klang rauer und lauter. Weil jetzt der Shaper der letzte Osc- oder Shaper-Slot ist, kommt das Signal von ihm. Willst Du die Stärke beim Spielen drehen, schreibe `tanh((1 + 4 * k1) * x)` und zieh den Regler `k1` auf.
7. **Beat-Puls:** Ändere den Amp auf `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12)) * exp(-t * 3) * (0.6 + 0.4 * sin(tau * beat))`. `beat` zählt Viertelnoten, `sin(tau * beat)` schwingt einmal pro Beat. Die Lautstärke pumpt im Tempo. Ändere das Tempo oben in der Leiste und höre, wie es folgt.

Danach kannst Du noch Chorus, Delay oder Hall einschalten (Tab „Effekte“) und hören, wie ein Schwanz nach dem Loslassen weiterklingt.

## 6. Kleines Glossar

| Begriff | Einfach gesagt |
|---|---|
| **Formel** | Ein Text, der für jeden Moment eine Zahl berechnet. |
| **Slot** | Einer von 8 Plätzen für eine Formel. |
| **Rolle** | Die Aufgabe eines Slots (Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index). |
| **Eingang** | Ein Name, den jede Formel lesen darf, etwa `t` oder `note`. |
| **Regler / Macro** | Ein Dreh-Wert (`k1`…`k64`) für Zahlen in Formeln / ein Hauptregler (`m1`…`m8`), den man an Regler binden kann. |
| **Stimme** | Eine klingende Note mit eigener Zeit. |
| **Polyphonie** | Wie viele Stimmen gleichzeitig klingen dürfen. |
| **Phase / Umdrehung** | Wo eine Schwingung steht. 1 Umdrehung = eine volle Schwingung (0 bis 1). |
| **Hz (Hertz)** | Schwingungen pro Sekunde. 440 Hz ist das A4. |
| **Halbton** | Der kleinste Schritt auf einer Klaviertastatur. 12 Halbtöne sind eine Oktave (Frequenz mal 2). Ein Cent ist ein Hundertstel Halbton. |
| **dB / dBFS** | Pegel auf einer logarithmischen Skala. 0 dBFS ist die größte Zahl, die ein digitaler Ausgang darstellt. −6 dB ist etwa die halbe Amplitude. |
| **Gate** | Ja/Nein: Taste gehalten (1) oder nicht (0). |
| **Ausklang (Release)** | Was nach dem Loslassen der Taste noch klingt. Der Amp-Slot bestimmt ihn. |
| **Beat** | Position in Schlägen (Viertelnoten). Nicht der Takt. |
| **Rechenrate schnell/langsam** | Wie oft ein Slot rechnet: je Sample oder etwa 1500-mal pro Sekunde. |
| **Überabtastung, ADAA, Aliasing** | Mittel gegen falsche hohe Töne, die bei Verzerrung entstehen. |
| **Unison** | Mehrere leicht verstimmte Stimmen pro Note für einen breiten, dicken Klang. |
| **Dry/Wet** | Anteil Originalton / Effekt. |
| **Limiter** | Bremst zu laute Spitzen, damit der Ausgang nicht übersteuert. |

Weiter: [Referenz der Formelsprache](../reference/index.md)
