# SQN-Formelsprache – Sprachversion 2: neue eingebaute Operatoren

**Status: Freigegeben von Maxx am 23.12.2026.** Stand 29.12.2026 (am 29.12.2026 nur redaktionell an den Stand des Codes angeglichen, keine Regel geändert). Ergänzt `SPEC-formelsprache-v1.0.md`. Was dort steht, gilt weiter, wenn hier nichts anderes steht. Gebaut ab dem 23.12.2026 (`PLAN-phase3.md`).

Was mit **(entschieden Lx)** markiert ist, hat Maxx am 23.12.2026 entschieden (L18 und L19 am 24.12.2026). Frage, Möglichkeiten und Grund stehen am Ende unter „Entscheidungen“.

## 1. Umfang

Entschieden am 23.12.2026 (`PLAN-phase3.md`, Frage 1): **Rauschen, Lorenz, logistische Abbildung und bandbegrenzte Wellen**. Primzahl-Tabelle und Collatz gehören **nicht** dazu. Dazu kommt der Phasenzähler `phasor(f)` **(entschieden L14)**: Maxx hat den Umfang der Frage 1 damit selbst erweitert.

Die vier Gruppen lassen sich nicht als Baustein-Datei schreiben: Sie brauchen Zufall, ein eigenes Gedächtnis oder lange Summen, und die Sprache hat keine Schleifen. `phasor` braucht ein eigenes Gedächtnis, das beim Überlaufen wieder bei 0 beginnt.

| Name | Liefert | Bereich | Rollen | Gedächtnis je Stimme |
| --- | --- | --- | --- | --- |
| `noise()` | weißes Rauschen (entschieden L1) | −1 bis kurz unter 1 | Osc, Shaper | Zähler |
| `pink()` | rosa Rauschen (entschieden L1) | −1 bis 1 | Osc, Shaper | Zähler und Filter |
| `randstep(rate)` | Zufallsstufen, `rate` neue Werte pro Sekunde (entschieden L2) | −1 bis kurz unter 1 | alle | zwei Zahlen |
| `logistic(r, rate)` | chaotische Stufenfolge | −1 bis 1 | alle | zwei Zahlen |
| `lorenz(freq)` | chaotische, weiche Schwingung | −1 bis 1 | alle | fünf Zahlen |
| `blsaw(ph)` | Sägezahn ohne Aliasing | etwa −1,18 bis 1,18 | Osc, Shaper | letzte Phase |
| `blsqr(ph, breite)` | Rechteck und Puls ohne Aliasing | etwa −1,35 bis 1,35 | Osc, Shaper | letzte Phase |
| `bltri(ph)` | Dreieck ohne Aliasing | −1 bis 1 | Osc, Shaper | letzte Phase |
| `phasor(f)` | Phase, die `f`-mal pro Sekunde von 0 bis 1 läuft (entschieden L14) | 0 bis kurz unter 1 | alle | eine Zahl |

„Alle“ heißt auch Note-Index, Steuerformeln von Morph-Knoten und Parameter-Morph. „Osc, Shaper“ sind die Rollen mit Rechenrate „schnell“. In einer langsamen Rolle (rund 1500 Werte pro Sekunde) sind Rauschen und bandbegrenzte Wellen ein Prüferfehler (`SQN-P041`). Der Fehlertext nennt den Ersatz: `randstep` oder `saw`.

**Warum:** Rauschen mit „einem Wert je Rechenschritt“ hinge in langsamen Rollen an der Samplerate. Und eine bandbegrenzte Welle als LFO bringt nichts.

## 2. Gemeinsame Regeln

### 2.1 Gedächtnis

Alle neun Funktionen sind **Operatoren mit Zustand** wie `integ`: nie vorab ausgerechnet, in `select` laufen beide Zweige, sie zählen zur Grenze von 16 je Slot (`SQN-P026`), und ein Slot mit ihnen schläft nie an einem Morph-Ende.

| Ereignis | Verhalten |
| --- | --- |
| Neue Note | Alles beginnt beim Startwert |
| Legato-Übergang | Läuft weiter, es ist keine neue Note |
| Mono-Neuanschlag | Beginnt neu |
| Stimmenklau | Die alte Stimme behält ihren Zustand während der 2 ms, die neue beginnt frisch |
| Slot aus (Bypass) | Zustand steht und läuft beim Einschalten dort weiter (bestehende Regel 2) |
| Loslassen, Sustain-Pedal | Keine Wirkung |

Der Speicherblock je Operator ist für Lorenz (fünf `double`) und Rosa (Filter, sieben `double`) gewachsen und heute 120 Byte groß. Er wird vorab angelegt. Der Audio-Thread fordert keinen Speicher an.

### 2.2 Seeds: gleicher Patch, gleiche Noten, gleicher Klang

Ein **Seed** ist die Startzahl eines Zufallsgenerators. Gleicher Seed, gleiche Folge. SQN nutzt keinen Zufall aus dem Betriebssystem, keine Uhrzeit und keinen Zähler „wie viele Noten kamen schon“. Sonst klänge ein Bounce anders als das Abspielen.

Die Mischfunktion ist der Schlussteil von SplitMix64 (gemeinfrei veröffentlicht), nur Ganzzahlen ohne Vorzeichen mit 64 Bit, Überlauf zählt modulo 2^64:

```text
mix(z):  z = z + 0x9E3779B97F4A7C15
         z = (z XOR (z >> 30)) * 0xBF58476D1CE4E5B9
         z = (z XOR (z >> 27)) * 0x94D049BB133111EB
         return z XOR (z >> 31)

seed = mix( mix( mix( mix(slot_id) XOR aufruf_nr ) XOR note ) XOR unison_nr )
```

| Bestandteil | Bedeutung | Warum |
| --- | --- | --- |
| `slot_id` | Feste Slot-Nummer aus dem Patch, nicht die Position. Steuerformel eines Morph-Knotens: 0x100 plus Knotennummer | Verschieben eines Slots ändert den Klang nicht. Zwei Slots rauschen unabhängig |
| `aufruf_nr` | 0, 1, 2 … für jeden Aufruf mit Zufall in der Formel, von links nach rechts (ohne `bl…` und `phasor`) | `noise() - noise()` ist damit nicht einfach 0 |
| `note` | Gespielte Taste beim Start der Stimme (Legato: die erste) | Sonst addieren sich die Noten eines Akkords gleichphasig: drei Noten wären 9,5 dB lauter statt 4,8 dB |
| `unison_nr` | 0 bis 7 | Sonst wäre Unison nur dasselbe Rauschen, lauter |

Anschlagstärke geht **nicht** ein. **Folge (entschieden L3):** Dieselbe Taste klingt bei jedem Anschlag exakt gleich. Gut für Kick-Klick und Tests, bei schnellen Hi-Hats hörst Du die Wiederholung („Maschinengewehr“).

Ein neu eingefügter Aufruf weiter links verschiebt die Nummern dahinter. Willst Du **dasselbe** Rauschen zweimal verwenden, lege es in einen Slot und lies `s1`. Beim Parameter-Morph rechnet der Knoten mit der `slot_id` von Slot A.

### 2.3 Gleichheit auf arm64 und x86

- Nur `+ − × ÷` in `float`/`double` und Ganzzahlen, keine System-Mathefunktionen, `-ffp-contract=off`, kein fast-math (Regeln aus v1).
- Die Reihenfolge der Rechenschritte in diesem Dokument ist verbindlich. Gleitkommazahlen sind nicht vertauschbar: `(a*b)*c` kann im letzten Bit anders sein als `a*(b*c)`.
- Block- und Einzelsample-Auswertung rufen dieselbe Funktion auf. Die Blockgröße ändert nichts.
- Jedes Argument wird zuerst geprüft: NaN oder unendlich wird 0, danach wird auf den erlaubten Bereich begrenzt. Es entsteht nie NaN.

**Samplerate:** Bitgleich ist der Klang bei **gleicher** Samplerate. Zwischen 44,1 und 96 kHz soll er **vergleichbar** klingen (gleiche Lautstärke, gleiche Klangfarbe). Die Zeitschritte sind deshalb immer in Sekunden festgelegt, nie „pro Sample“.

## 3. Rauschen

### 3.1 `noise()`

**Weißes Rauschen** enthält alle Tonhöhen gleich stark. Die Werte liegen gleichverteilt zwischen −1 und 1.

```text
n     = Zähler der Aufrufe seit Notenstart (ganze Zahl, beginnt bei 0)
i     = (n * 48000) / sr_slot          (Ganzzahl-Division, sr_slot als ganze Zahl)
k     = mix(seed + i * 0x9E3779B97F4A7C15) >> 40      (24 Bit)
wert  = (k - 8388608) / 8388608                        (in float exakt)
```

Die Werte kommen also von einem festen **Raster mit 48 000 Werten pro Sekunde**, egal wie schnell der Slot rechnet. `sr_slot` ist die Rate nach Oversampling.

**Warum ein Raster:** Ein neuer Wert je Sample verteilt dieselbe Leistung bei 96 kHz auf den doppelten Frequenzbereich. Im Hörbereich wäre es dann rund 3 dB leiser. Mit Raster ist die Abweichung (berechnet, Formel für das Halten eines Werts):

| Rate des Slots | 1 kHz | 10 kHz | 20 kHz |
| --- | --- | --- | --- |
| 44,1 kHz | +0,4 dB | +0,4 dB | +0,4 dB |
| 48 kHz | 0 | 0 | 0 |
| 96 kHz | 0 dB | −0,5 dB | −2,0 dB |
| 192 kHz | 0 dB | −0,6 dB | −2,5 dB |

Bei 44,1 kHz wird jeder Rasterwert höchstens einmal benutzt (nachgerechnet für 100 000 Samples), das Rauschen bleibt weiß. **Pegel:** RMS (mittlere Stärke) 0,577, also −4,8 dBFS.

**Testwerte:** `seed = 0`, `i = 0 … 4`, als `k − 8388608`: 6430888, −1148770, −7945123, 7900088, −6604407.

### 3.2 `pink()`

**Rosa Rauschen** wird zu hohen Tönen leiser, um 3 dB je Oktave. Es klingt dadurch gleich laut in jeder Oktave und weicher als weißes.

**Verfahren:** Das Rasterrauschen aus 3.1 läuft durch ein festes Filter: sechs einfache Tiefpässe nebeneinander, dazu ein direkter und ein um einen Rasterschritt verzögerter Anteil. Alles wird addiert. Der Aufbau ist als Verfahren von Paul Kellet bekannt. **Seine Zahlen verwenden wir nicht:** Alle Filterwerte sind selbst berechnet **(entschieden L5)**. **Warum:** So hängt an keiner Zahl eine fremde Nutzungsbedingung.

Das Filter rechnet **auf dem Raster**, nicht auf der Samplerate: je Sample so viele Schritte, wie der Rasterindex weitergerückt ist (bei 96 kHz oft keiner, bei 44,1 kHz manchmal zwei). Dazwischen wird der Wert gehalten.

**Ziel:**

| Größe | Vorgabe |
| --- | --- |
| Verlauf | −3,01 dB je Oktave (Leistung proportional zu 1/Frequenz) |
| Bereich | 20 Hz bis 20 kHz |
| Abweichung des Filters bei 48 kHz | höchstens 0,1 dB nach oben und unten |
| Sampleraten | 44,1, 48, 88,2, 96, 176,4 und 192 kHz: bis 8 kHz höchstens 0,5 dB, darüber nur die bekannte Dämpfung durch das Halten auf dem Raster (Tabelle in 3.1) |
| Lautstärke | RMS (mittlere Stärke) 0,18, also −15 dBFS **(entschieden L4)** |
| Grenze | nie über 1 |

**Filterwerte (berechnet 23.12.2026, beim Bauen zu bestätigen).** `w` ist der Rauschwert aus 3.1, alle Zustände sind `double` und starten bei 0. Die Reihenfolge ist verbindlich:

```text
b0 = 0.99812100*b0 + w*0.07260166
b1 = 0.99051735*b1 + w*0.08375607
b2 = 0.96389146*b2 + w*0.15303775
b3 = 0.86967900*b3 + w*0.29020443
b4 = 0.58338401*b4 + w*0.55258918
b5 = -0.92218048*b5 + w*(-0.08682029)
y  = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w*0.61615585      danach: b6 = w*0.14028770
wert = clamp(y * 0.1, -1, 1)
```

**So wurden die Werte bestimmt:** Ein Wegwerf-Skript in Python hat die 14 Zahlen (sechs Rückkopplungen, sechs Stärken, direkt, verzögert) so lange verschoben, bis die größte Abweichung von −3 dB je Oktave an 241 Frequenzen zwischen 20 Hz und 20 kHz möglichst klein war (Methode der kleinsten Quadrate, danach die schlechtesten Stellen stärker gewichtet). Start waren eigene, gleichmäßig über die Tonhöhen verteilte Werte, nicht Kellets. Fünf verschiedene Starts endeten beim selben Ergebnis. Zum Schluss wurde die Stärke so gesetzt, dass `y` den RMS 1,8 hat.

**Gemessen (berechnet 23.12.2026, beim Bauen zu bestätigen):**

| Was | Ergebnis |
| --- | --- |
| Abweichung des Filters bei 48 kHz, 20 Hz bis 20 kHz | höchstens 0,011 dB |
| Außerhalb | 10 Hz: −0,7 dB, 5 Hz: −2,7 dB, 22 kHz: −0,1 dB |
| Probelauf mit dem echten Rauschgenerator, Terzbänder, 44,1 kHz | höchstens 0,1 dB bis 16 kHz, im Band um 20 kHz −0,2 dB |
| Probelauf 48 kHz | höchstens 0,05 dB |
| Probelauf 88,2 und 96 kHz | höchstens 0,5 dB bis 10 kHz, um 20 kHz −2,1 dB (Halten auf dem Raster) |
| Probelauf 176,4 und 192 kHz | höchstens 0,6 dB bis 10 kHz, um 20 kHz −2,6 dB (Halten auf dem Raster) |
| RMS des Ausgangs | 0,180 (−14,9 dBFS), bei allen Sampleraten gleich |
| Größte Spitze in 960 Millionen Werten (16 Seeds) | 0,976 |

**Zur Grenze, ehrlich:** Die 0,976 sind gemessen, nicht bewiesen. Rechnerisch könnte eine ganz bestimmte, praktisch nie vorkommende Zufallsfolge bis 5,6 treiben. Dafür steht das `clamp`: Es garantiert „nie über 1“ und würde in so einem Fall einen Wert kappen. `noise()` liegt mit RMS 0,577 rund 10 dB darüber.

Die ersten Millisekunden fehlen die Tiefen, weil alle Filterwerte bei 0 starten. Das ist bei jeder Note gleich.

**Tests beim Bauen:** Die Kurve aus den Filterwerten rechnen (Grenze 0,1 dB bei 48 kHz), Terzband-Pegel je Samplerate aus einer langen Wiedergabe, Spitze und RMS, dazu Bit-Testwerte. Der Anpass-Code kommt dann als Werkzeug ins Repository, damit sich die Werte nachrechnen lassen.

**Testwerte** für `y` (vor dem Faktor 0,1), `seed = 0`, Rasterschritte 0, 1, 2, 3, 4, 999 und 9999: 0x1.4a02016303e8cp+0, 0x1.39180efdf37f1p-1, −0x1.427c25f06be19p+0, 0x1.eceae93c6d4adp-1, −0x1.42e21192bf10ep-1, −0x1.45b9dab9033e1p+1, −0x1.4081a1f47a1a5p-2 (berechnet 23.12.2026, beim Bauen zu bestätigen).

### 3.3 `randstep(rate)`

Ein neuer Zufallswert `rate`-mal pro Sekunde, dazwischen gehalten. Das ist die Zufallsquelle für Pitch, Amp, Filter und Gate.

```text
Start:  u = 0, j = 0
je Sample bzw. Tick:  wert = Zufallswert(seed, j)  wie in 3.1 mit j statt i
                      u = u + rate * dt
                      solange u >= 1:  u = u - 1,  j = j + 1
```

`rate` wird auf 0 bis 48 000 begrenzt, in langsamen Rollen auf 0 bis 1000 **(entschieden L6)**, damit höchstens ein Schritt je Tick anfällt. `rate = 0` hält den ersten Wert. **Warum ein Zähler statt `floor(t * rate)`:** Drehst Du an `rate`, spränge die Folge sonst wild, weil sich die ganze Vergangenheit mitverschiebt.

## 4. Chaos

**Chaos** heißt: Die Folge ist vollständig berechnet, also immer gleich, aber winzige Unterschiede wachsen schnell. Deshalb reicht „fast gleich“ nicht, jedes Bit muss stimmen. Beide Operatoren rechnen in `double` (`PLAN.md`, Mathe-Review).

### 4.1 `logistic(r, rate)`

Die **logistische Abbildung** berechnet den nächsten Wert aus dem letzten: `x = r * x * (1 − x)`.

| Teil | Festlegung |
| --- | --- |
| `r` | auf 3,57 bis 4 begrenzt. Bestimmt, wie wild es ist |
| `rate` | Schritte pro Sekunde, Grenzen wie bei `randstep` |
| Startwert | `x = 0.1 + 0.8 * z` mit `z = (mix(seed) >> 11) * 2^-53`, eine Zahl von 0 bis 1 |
| Schritt | `x = (r * x) * (1.0 - x)`, danach auf 1e-6 bis 1 − 1e-6 begrenzt |
| Ablauf | wie 3.3: Wert ausgeben, `u` um `rate * dt` erhöhen, je volle 1 ein Schritt |
| Ausgabe | `2 * x − 1`, also −1 bis 1 (entschieden L7) |

Begrenzen verhindert, dass die Folge an 0 oder 1 hängen bleibt. Ein fester Startwert 0,5 wäre bei `r = 4` schlecht: Die Folge fällt sofort fast auf 0 und kriecht langsam heraus.

**Nachgerechnet** (je 200 000 Schritte nach 1000 Schritten Vorlauf):

| r | Bereich von x | Mittelwert der Ausgabe | RMS | Muster |
| --- | --- | --- | --- | --- |
| 3,57 | 0,34 bis 0,89 | 0,30 | 0,52 | kein exaktes |
| 3,7 | 0,26 bis 0,93 | 0,34 | 0,53 | kein exaktes |
| 3,83 | 0,16 bis 0,96 | 0,08 | 0,66 | wiederholt sich alle 3 Schritte |
| 4,0 | 0 bis 1 | 0,00 | 0,71 | kein exaktes |

Es gibt also „Fenster“ wie bei 3,83, in denen aus Chaos ein Ton wird. Das ist gewollt. Der Mittelwert ungleich 0 (**Gleichanteil**) wird im Klangweg vom DC-Filter entfernt, in Amp- oder Filter-Formeln bleibt er. Die harten Stufen erzeugen Aliasing. Das gehört zu diesem Klang. Weicher wird es mit `smooth(…)`.

**Testwerte** (`r = 3.9`, Start `x = 0.3`), x nach 1, 2, 3 und 10 000 Schritten: 0x1.a353f7ced9168p-1, 0x1.2800ee3c891d6p-1, 0x1.e702a2049f51fp-1, 0x1.c61e10d02edc6p-1.

### 4.2 `lorenz(freq)`

Das **Lorenz-System** sind drei Zahlen `x, y, z`, die sich gegenseitig antreiben. `x` pendelt um zwei Zentren und wechselt unvorhersehbar zwischen ihnen. SQN gibt `x` aus **(entschieden L8)**.

| Teil | Festlegung |
| --- | --- |
| Gleichungen | `dx = 10*(y − x)`, `dy = x*(28 − z) − y`, `dz = x*y − (8.0/3.0)*z` |
| Verfahren | Runge-Kutta 4: vier Probe-Schritte je Schritt, dann gemittelt. Fester Schritt `h = 0.02` (entschieden L9, später unveränderlich) |
| `freq` | ungefähr Schwingungen pro Sekunde, 0 bis 2000, in langsamen Rollen 0 bis 100 (entschieden L10) |
| Tempo | `u = u + 37.5 * freq * dt`, je volle 1 ein Schritt. 37,5 = 0,75 Zeiteinheiten je Schwingung, geteilt durch h |
| Ausgabe | `clamp((x_alt + (x_neu − x_alt) * u) / 20, −1, 1)`: geradlinig zwischen zwei Schritten |
| Start | Punkt `P_j` mit `j = mix(seed) mod 64`. `P_j` ist der Zustand nach 1000 + 500·j Schritten ab (1, 1, 1). Die 64 Punkte werden beim Laden berechnet |
| Sicherung | Wird ein Wert unendlich, NaN oder der Betrag von `x` größer als 1000, beginnt die Folge wieder bei `P_j` |

Ein Runge-Kutta-Schritt, in genau dieser Reihenfolge: `a = d(s)`, `b = d(s + 0.5*h*a)`, `c = d(s + 0.5*h*b)`, `e = d(s + h*c)`, `s_neu = s + h/6*(a + 2*b + 2*c + e)`.

Das Tempo ändert nur, **wie oft** gerechnet wird. Die Folge der Werte ist bei jeder Samplerate dieselbe.

**Nachgerechnet:**

- Stabil: Bis `h = 0.1` blieb die Rechnung begrenzt. Mit `h = 0.02` über 2000 Zeiteinheiten: Betrag von `x` höchstens 19,0, `z` von 2,8 bis 46,7. Mit `h = 0.01` über 200 Millionen Schritte nie über 19,7. Der Teiler 20 passt.
- Pegel: RMS der Ausgabe 0,40 (−8 dBFS), Mittelwert praktisch 0.
- Tempo: `z` erreicht 1,33 Höchstwerte je Zeiteinheit, daher der Faktor 0,75.
- Spektrum von `x` (bei h = 0,01): Oberhalb von etwa dem Sechsfachen von `freq` liegen nur noch −68 dB der Leistung. Bis 2000 Hz ist Aliasing damit kein Thema. Die Geraden zwischen den Schritten (rund 37 Punkte je Schwingung) liegen grob bei −60 dB, das ist geschätzt und beim Code zu messen.

**Testwerte** (`h = 0.02`, Start (1, 1, 1)), x nach 1, 1000 und 10 000 Schritten: 0x1.0c828005149c9p+0, 0x1.7d16f90fdcb22p+2, −0x1.f5db46327d40fp+2.

### 4.3 Chaos und Samplerate

`lorenz` mit festem `freq` durchläuft überall dieselbe Kurve. Ändert sich `r` bei `logistic` während des Spielens (Hüllkurve, Regler), liest jede Samplerate `r` zu minimal anderen Zeitpunkten, und die Folgen laufen nach einigen Dutzend Schritten auseinander. Gleiche Samplerate bleibt bitgleich. Zwischen Sampleraten sind nur Lautstärke und Klangfarbe vergleichbar.

## 5. Bandbegrenzte Wellen

**Aliasing:** Ein Sägezahn hat Obertöne ohne Ende. Was über der halben Samplerate liegt, faltet sich als falscher Ton zurück. **Bandbegrenzt** heißt: Die Welle enthält von vornherein nur Obertöne, die Platz haben. Osc-Slots haben kein Oversampling, deshalb hilft nur das.

Phasenlage wie die naiven Funktionen: `blsaw(ph)` ersetzt `saw(ph)` direkt.

### 5.1 Verfahren (entschieden L11)

1. **Frequenz messen.** `d` ist der Kreisabstand zwischen `ph` und dem `ph` vom letzten Sample, `f = Betrag(d) * sr_slot`. Beim ersten Sample gilt der Eingang `freq`. So stimmt es auch bei Pitch-Bend, FM oder `frac(2*ph)`.
   **Harte Phasensprünge werden überbrückt** (entschieden L18, Maxx, 24.12.2026, nach Gehör): Ist `f` mehr als doppelt so hoch wie die zuletzt verwendete Frequenz **und** um mehr als `0.1 * sr_slot` höher, gilt für dieses eine Sample die zuletzt verwendete Frequenz. Nie zweimal hintereinander, und nicht beim zweiten Sample einer Note (der erste Wert ist keine Messung). **Warum:** Ein Sprung der Phase (Hard-Sync, gestufte Phasenmodulation) ist kein hoher Ton. Ohne Überbrückung würde die Welle für diesen Moment dumpf. Normales Spielen, Gleiten und Pitch-Bend erreichen die Schwelle nicht und klingen Bit für Bit wie vorher. Die Kehrseite: Bei sehr starker, schneller Phasenmodulation hoher Töne ändert sich der Klang. Rechenzeit: etwa 4 bis 7 % mehr je Welle (gemessen auf Apple Silicon).
2. **Grenze.** `grenze = min(20000, 0.45 * sr_slot)`, `q = grenze / max(f, 1e-6)`, höchstens 1280. Ist `q` kleiner als 1, ist die Ausgabe 0.
3. **Tabellen.** Je eine fertige Welle mit N Obertönen, N aus 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64, 80, 96, 128, 160, 192, 256, 320, 384, 512, 640, 768, 1024.
4. **Überblenden.** `i` ist die größte Stufe mit `N_i ≤ q`, `w = clamp((q − N_i) / (N_(i+1) − N_i), 0, 1)`. Ausgabe = `T_(i−1) + w * (T_i − T_(i−1))`, wobei `T_(−1)` still ist. Bei `q` ab 1024 wird von der Tabelle mit 768 in die mit 1024 Obertönen überblendet, `w = (q − 1024) / 256`; ab `q = 1280` (unter etwa 15,6 Hz) klingt nur die letzte Tabelle (entschieden L19, Maxx, 24.12.2026; vorher sprang die Welle bei `q = 1024`, etwa 19,5 Hz, hörbar messbar auf die letzte Tabelle). Beide Tabellen liegen unter der Grenze, und beim Gleiten springt nichts. Bezahlt wird damit, dass oben eine Stufe Obertöne fehlt.
5. **Lesen.** 4096 Werte je Tabelle in `float`, geradlinig dazwischen, Stelle `frac(ph)`.

Die Reihen (`n` = Nummer des Obertons, `s(n)` = Dämpfung dieses Obertons, siehe darunter):

```text
blsaw:  (2/π)  * Summe über n = 1..N      von (-1)^(n+1)     * s(n) * sin(2π n ph) / n
bltri:  (8/π²) * Summe über ungerade n    von (-1)^((n-1)/2) * s(n) * sin(2π n ph) / n²
blsqr(ph, breite) = blsaw(ph + 0.5 - breite) - blsaw(ph + 0.5) + 2*breite - 1
```

**Dämpfung (entschieden L12, nach Gehör bestätigt am 24.12.2026):** Nur das oberste Viertel wird gedämpft.

```text
n0 = floor(3 * N / 4)
n <= n0:  s(n) = 1
n >  n0:  s(n) = sin(a) / a   mit   a = π * (n - n0) / (N + 1 - n0)
```

`sin(a)/a` ist der Lanczos-Faktor aus `PLAN.md`, hier nur auf das oberste Viertel angewendet. **Warum nur dort:** Über alle Obertöne klingt die Welle hörbar dumpfer. Die Dämpfung oben mildert den Überschwinger an der Sprungstelle, beseitigt ihn aber nicht. **Endgültig entschieden nach Hörvergleich (Maxx, 24.12.2026):** Es bleibt beim obersten Viertel.

`breite` wird auf 0 bis 1 begrenzt. `blsqr` hat eine Phasen-Historie, nicht zwei.

Die Tabellen entstehen einmal beim Laden, außerhalb des Audio-Threads, für alle Stimmen gemeinsam (rund 1 MiB für Sägezahn und Dreieck). Dafür braucht es 4096 Sinuswerte in `double` aus eigener Rechnung, die Summen sind dann nur Nachschlagen, Multiplizieren und Addieren. Den `double`-Sinus dafür liefert die eigene Mathe-Bibliothek (`sinTurnD`).

### 5.2 Nachgerechnet

Aliasing als Summe aller falschen Töne unter 20 kHz im Verhältnis zum Grundton, 48 kHz, DFT über 4096 Werte:

| Grundton | naives `saw` | PolyBLEP (billige Glättung nur an der Sprungstelle) | Tabellen (hier 2048 Werte) |
| --- | --- | --- | --- |
| 434 Hz | −19 dB | −39 dB | −88 dB |
| 2496 Hz | −11 dB | −32 dB | −109 dB |
| 9996 Hz | −4 dB | −21 dB | unter −110 dB |

Geprüft wurde nur eine einzelne Tabelle bei fester Tonhöhe, ohne Gleiten und Überblenden, und noch mit dem Lanczos-Faktor über alle Obertöne. Die Dämpfung nach L12 ändert die Lautstärke der Obertöne, nicht ihre Anzahl. Die Messung ist beim Bauen zu wiederholen.

Mit der Dämpfung nach L12 (berechnet 23.12.2026, beim Bauen zu bestätigen):

| Obertöne N | 1 | 2 | 10 | 48 | 192 | 1024 |
| --- | --- | --- | --- | --- | --- | --- |
| Spitze `blsaw` | 0,41 | 0,73 | 1,07 | 1,15 | 1,17 | 1,16 |
| Spitze Puls, Breite 0,1 | 1,05 | 1,12 | 1,33 | 1,17 | 1,17 | 1,16 |
| Spitze Puls, ungünstigste Breite | 1,08 | 1,28 | 1,34 | 1,22 | 1,18 | 1,16 |

Drei Folgen, die Du kennen solltest:

- **Sehr hohe Töne werden leiser** (bei N = 1 rund 4 dB unter dem reinen Grundton).
- **Die Wellen schwingen an der Sprungstelle über 1 hinaus** (Sägezahn bis etwa 1,17, Puls bis etwa 1,34). Das ist der Preis für den helleren Klang.
- **Hell bleibt es:** Bei 45 Obertönen (etwa A4) ist der 34. nur um 0,1 dB leiser als beim idealen Sägezahn, der 40. um 4,6 dB, der letzte um 22 dB. Mit Lanczos über alle wären es beim 22. schon 3,6 dB und beim 34. 10 dB.

**Testwerte** `blsaw` je Tabelle (berechnet 23.12.2026, beim Bauen zu bestätigen): N = 1, ph = 0,25: 0,405285 (das ist 4/π²). N = 2, ph = 0,25: 0,636620. N = 8, ph = 0,125: 0,244790. N = 46, ph = 0,25: 0,500431.

## 6. Phasenzähler `phasor(f)`

**(entschieden L14)** Eine **Phase** ist die Stelle in einer Schwingung, von 0 (Anfang) bis 1 (Ende, dann von vorn). `phasor(f)` liefert eine eigene Phase, die `f`-mal pro Sekunde durchläuft, unabhängig von der gespielten Note.

| Teil | Festlegung |
| --- | --- |
| Signatur | `phasor(f)`, ein Argument: Frequenz in Hz |
| Bereich | Ausgabe 0 bis kurz unter 1. `f` wird auf −20 000 bis 20 000 begrenzt (so gebaut). Negative Werte laufen rückwärts |
| Rollen | alle, auch Note-Index und Steuerformeln |
| Gedächtnis | eine `double`-Zahl `p` je Stimme und Aufruf, kein Seed |
| Start | `p = 0` |
| Zurücksetzen | wie in 2.1: neue Note und Mono-Neuanschlag beginnen bei 0, Legato läuft weiter, ein ausgeschalteter Slot hält an |

Je Sample beziehungsweise Tick, in genau dieser Reihenfolge:

```text
wert = float(p);  ist wert >= 1, dann wert = 0x1.fffffep-1   (größte float-Zahl unter 1)
p    = p + f * dt
p    = p - floor(p)
ist p >= 1, dann p = 0
```

- **Erst ausgeben, dann weiterrücken**, wie bei `integ`: Der erste Wert ist genau 0.
- Die beiden Sicherungen fangen Rundung ab: Sonst könnte ausnahmsweise genau 1 herauskommen.
- **NaN-Schutz:** `f` wird zuerst geprüft (NaN oder unendlich wird 0, dann begrenzt, Regel aus 2.3). `p` bleibt dadurch immer endlich und zwischen 0 und 1.
- **Exakte Rechnung:** nur `+`, `−`, `×` in `double` und `floor`, also auf arm64 und x86 bitgleich.
- **Samplerate:** `dt` ist 1 durch die Rate des Slots, `f` sind Hertz. Bei festem `f` steht die Phase nach gleicher Zeit bei jeder Samplerate an derselben Stelle (bis auf Rundung). Ändert sich `f` während des Spielens, lesen verschiedene Sampleraten es zu leicht anderen Zeitpunkten. Gleiche Samplerate bleibt bitgleich.
- **Aliasing:** `phasor` selbst glättet nichts. `sin(tau * phasor(f))` ist sauber, `saw(phasor(f))` faltet wie `saw(ph)`. Für saubere Kanten: `blsaw(phasor(f))`, die Frequenz wird dort aus der Phase gemessen (5.1).
- **Oversampling-Automatik:** `phasor` zählt wie `integ` mit demselben Argument.
- **Kosten:** mit `sqn_bench --cost-ops` gemessen, Gewicht 4,6 ns je Stimme und Sample in schnellen Slots (Abschnitt 8).

**Verhältnis zu `ph` und `integ`:**

| | `ph` | `integ(f)` | `phasor(f)` |
| --- | --- | --- | --- |
| Frequenz | die der gespielten Note | frei | frei |
| Rollen | Osc, Shaper | alle | alle |
| Wert | 0 bis 1 | wächst bis 10 000 und bleibt dort | 0 bis 1, läuft endlos |
| Genauigkeit nach langer Zeit | bleibt | wird grob | bleibt |

Beispiel Glocke mit krummem Verhältnis, ohne Sprung bei Pitch-Bend und ohne Grenze: `sin(tau * ph + 2 * sin(tau * phasor(freq * 1.4142)))`.

**Tests:** Der erste Wert ist 0, die Ausgabe bleibt immer unter 1, auch bei winzigen negativen `f`. 10 Millionen Schritte gegen einen Python-Nachbau bitgleich. Extremwerte wie in der Zeile „Totalität“ in Abschnitt 10.

## 7. Zusammenspiel

| Thema | Regel | Warum |
| --- | --- | --- |
| Oversampling-Automatik | Rauschen, `randstep` und Chaos zählen nicht als Audiosignal. `bl…` zählt wie sein Argument, erhöht den Faktor aber nicht selbst | `tanh(noise())` braucht kein Oversampling: Falsche Töne gehen im Rauschen unter |
| ADAA | Unverändert: `tanh` und `clamp` im Shaper mit veränderlichem Argument bekommen ADAA | ADAA mittelt benachbarte Samples und macht Rauschen im 1-fachen Slot etwas dumpfer (geschätzt rund 2 dB bei 10 kHz und 48 kHz). Mit `adaa` aus entfällt das |
| NaN und Unendlich | Argumente wie 2.3, Ausgaben geklemmt oder durch Bauart begrenzt, dazu die bestehende Notbremse | Nie NaN am Ausgang |
| Pegel | Kein neuer Automatismus, Limiter wie heute | Bekannte Pegel stehen bei jedem Operator |
| Kurven-Vorschau | Gleicher Code, frischer Zustand, Seed der Beispielnote (Unison 0). `bl…` misst `d` wie im Klang | Die Kurve zeigt, was der erste Anschlag spielt. Lange Zeitachsen bleiben durch die Grenzen für `rate` und `freq` schnell |
| Konstanten | Zahlen in den Argumenten bleiben Zahlen, sie werden nicht von selbst zu Reglern (Entscheidung Maxx, 24.12.2026) | Kein Sonderfall |
| Bausteine | Dürfen die neuen Funktionen nutzen, mit `languageVersion` 2 und `maxFrequencyHz`. Die neun Namen sind reserviert | Ein Baustein `lorenz` wäre nicht mehr möglich, ein `lorenz_wobble` schon |

## 8. Rechenkosten

Die Regel aus v1 gilt: Die Schätzung liegt nie unter der Messung und **hängt nie von Reglerstellungen ab**. Jeder Operator zählt deshalb mit dem schlimmsten Fall.

Gemessen am 23.12.2026 auf dem M3 Pro mit einer Wegwerf-Schleife in C++ (`-O2 -ffp-contract=off`, **nicht** in der Engine):

| Rechenschritt | ns je Schritt | Höchstens je Sample bei 48 kHz | Vorläufiges Gewicht (ns je Stimme und Sample) |
| --- | --- | --- | --- |
| Rauschwert | 1,3 | 1 | 2 |
| Rosa: Wert und Filter | 9,4 | 1 | 14 |
| Logistik (mit Begrenzen) | 8,2 | 1 | 12 |
| Lorenz, ein Runge-Kutta-Schritt | 41 | 1,6 bei `freq` 2000 | 100 |
| `randstep`, `bl…`, `phasor` | nicht gemessen | | 3 bis 10, Schätzwert |

Die Gewichte in dieser Tabelle waren Platzhalter. Verbindlich sind die mit `sqn_bench --cost-ops` in der echten Engine gemessenen Werte mit 50 Prozent Zuschlag wie bei den anderen Operatoren mit Zustand (`core/src/cost.cpp`). Für langsame Rollen zählt der Wert je Tick.

| Operator | schnell (ns je Stimme und Sample) | langsam (ns je Stimme und Tick) |
| --- | --- | --- |
| `noise` | 1,2 | nicht erlaubt |
| `pink` | 7,7 | nicht erlaubt |
| `randstep` | 1,9 | 3,2 |
| `logistic` | 4,4 | 3,5 |
| `lorenz` | 48 | 66 |
| `phasor` | 4,6 | 2,0 |
| `blsaw`, `bltri` | 9,1 | nicht erlaubt |
| `blsqr` | 13,7 | nicht erlaubt |

**Folge:** `lorenz` in einem schnellen Slot ist der teuerste Befehl der Sprache (zum Vergleich: `pow` 9,5). Ein Patch, dessen einziger teurer Teil `lorenz` ist, behält bei einem oder zwei Aufrufen die vollen 32 Stimmen, bei vier noch 22, bei acht 11. Unter der eingestellten Stimmenzahl greift die bestehende Meldung `SQN-P034`.

## 9. Sprachversion 2 im Patch

| Regel | Festlegung | Warum |
| --- | --- | --- |
| Wann wird 2 geschrieben? | Nur wenn eine Formel, eine Steuerformel oder eine Baustein-Kopie einen der neun Namen benutzt. Sonst bleibt `"languageVersion": 1` | Alte Patches bleiben Byte für Byte gleich und öffnen weiter in älteren SQN-Versionen |
| Ältere SQN-Versionen | Melden `SQN-F011`, laden nichts und behalten beim Speichern die ursprünglichen Bytes | Bestehende Regel, `SPEC-patchformat` |
| `formatVersion` | Steigt dadurch nicht | `languageVersion` sagt schon alles Nötige |
| Patch mit Version 1 laden | Die neuen Namen sind unbekannt (`SQN-P015`) wie bisher. Erst wenn Du eine Formel mit einem neuen Namen eingibst, wird der Patch Version 2 (entschieden L13) | Sonst könnte ein alter Patch mit einem Tippfehler plötzlich anders klingen |
| Migration | Keine. Kein Text, keine Zahl und kein Rechenschritt bestehender Funktionen ändert sich | **Jeder bestehende Patch klingt bitgleich** |

Die Funktionsdaten (`core/reference/functions.json`) enthalten die neun Einträge. Daraus entstehen wie heute Referenz, Tooltips in Deutsch und Englisch, Editor-Hilfe und MCP-Texte.

## 10. Tests

| Test | Prüft |
| --- | --- |
| Referenzwerte | Die Testwerte oben exakt (Bit für Bit), auf arm64 und x86 |
| Rosa Filter | Kurve, Terzband-Pegel je Samplerate, Spitze und RMS wie in 3.2 |
| Phasenzähler | wie in Abschnitt 6 |
| Python-Nachbau | Jeder Operator in Python mit hoher Genauigkeit, Vergleich mit C++ |
| Chaos | Die ersten 10 000 Werte beider Folgen exakt gleich, je auch für die 64 Startpunkte beziehungsweise mehrere `r` |
| Totalität | Alle Argumente mit 0, ±1e30, ±1e-30, NaN, unendlich: immer endlich, Zustand bleibt endlich |
| Wiederholbarkeit | Gleicher Patch und gleiche Noten: gleiche Ausgabe bei Blockgröße 1, 128, 2048 und zufällig, Echtzeit gleich Bounce |
| Seeds | Zwei Aufrufe, zwei Slots, zwei Noten, zwei Unison-Stimmen sind verschieden. Slot verschieben ändert nichts |
| Stimmen | Legato läuft weiter, Stimmenklau und Bypass wie in 2.1 |
| Samplerate | 44,1, 48, 96 kHz: Terzband-Pegel innerhalb einer Grenze, die beim Code aus Messungen festgelegt wird |
| Aliasing | Sinus-Sweep-Maß aus Phase 1 für `bl…`, Ziel −60 dB, auch beim Gleiten |
| Kosten | Gewichte gemessen, Schätzung nie unter der Messung |
| Alte Patches | Archiv `v1` bis `v5`, Vorlagen und Werks-Presets: gleiche Render-Hashes, gleiche Bytes beim Speichern. Neuer Archivordner für Patches mit Sprachversion 2 |
| Echtzeit und Fuzzing | RealtimeSanitizer, Parser- und Patch-Fuzzer mit den neuen Namen |

## 11. Grenzen der Sprache aus dem Science-Pack-Prototyp

PR #127 hat beim Schreiben von Bausteinen Lücken gefunden. So ist darüber entschieden:

- **Krumme Frequenzverhältnisse** (Glocken): `freq * ratio * t` springt bei Pitch-Bend. `integ(freq * ratio)` springt nicht, wächst aber bis zur Grenze 10 000 (bei 1200 Hz nach gut 8 s erreicht) und wird vorher grob. **Gelöst** durch `phasor(f)` (Abschnitt 6, entschieden L14).
- **Kein Tempo-Eingang:** `bpm` kommt später **(entschieden L15)**. Für Riser hilft bis dahin `hold(beat, gate)`.
- **Keine Stereo-Position:** Eine Formel liefert eine Zahl, die Stimme ist mono bis zum Unison-Pan. Pan aus der Formel kommt später **(entschieden L16)**, das wäre eine neue Rolle in der Engine.
- **Keine Schleifen:** Bleibt so (v1, Grundregel).

## 12. Widersprüche zwischen den Dokumenten

1. **Erledigt (23.12.2026):** `SPEC-formelsprache-v1.0.md` sagte „Bandbegrenzte Wellen kommen später als Baustein“. `PLAN-phase3.md` und `SPEC-bausteine` sagen, sie müssen eingebaute Operatoren sein. Diese Spec folgt dem Zweiten, der Satz in v1.0 ist angepasst.
2. **Geklärt:** `PLAN.md` (Mathe-Review) nennt „Rössler statt Lorenz“. Für Phase 3 ist Lorenz entschieden. Rössler fehlt hier. In `PLAN.md` vermerkt.
3. **Geklärt (L11, L12):** `PLAN.md` beschreibt die bandbegrenzte Reihe mit `N = floor(0,45·sr/f)`, Tabellen erst über 64 und Lanczos über alle Obertöne. Hier: Tabellen immer, Obergrenze 20 kHz, Dämpfung nur oben. In `PLAN.md` vermerkt.
4. **Erledigt (23.12.2026):** `SPEC-formelsprache-v1.0.md` sagte „Jede Formel speichert die Sprachversion“. Patch-Format und Code speichern eine Version je Patch. Abschnitt 9 folgt dem Code, der Satz in v1.0 ist angepasst.
5. **Folge aus der Entscheidung zu Frage 1:** `PLAN.md` führt Lorenz und logistische Abbildung als **Bausteine** auf. Als eingebaute Funktionen belegen sie die Namen; Bausteine darum herum brauchen andere.
6. **Teils geklärt (L17):** `PLAN.md` nennt Aftertouch als Formel-Eingang („Muss in Version 1“). Er bekommt einen eigenen Nachtrag und ist nicht Teil von Paket 2. **Entschieden (Maxx, 24.12.2026):** Aftertouch als Formel-Eingang kommt nach der Beta.

## Entscheidungen (Maxx, 23.12.2026)

Maxx hat alle offenen Fragen am 23.12.2026 entschieden. Wo nichts anderes steht, gilt die Empfehlung des Entwurfs. Die Spalte „Möglichkeiten“ zeigt, was zur Wahl stand.

| Nr. | Frage | Möglichkeiten | Entschieden und Grund |
| --- | --- | --- | --- |
| L1 | Wie heißen weißes und rosa Rauschen? | (a) `noise()` und `pink()`; (b) `noise(farbe)` mit 0 = weiß, 1 = rosa; (c) nur `noise()`, rosa später | (a). Kurz und ohne Zahlencode. `PLAN.md` will beide |
| L2 | Zufall für langsame Rollen? | (a) eigene Funktion `randstep(rate)`; (b) `noise(rate)` mit wahlweisem Argument; (c) gar nicht, nur `hold(noise(), …)` | (a). Jede Funktion hat heute eine feste Argumentzahl. (c) geht in langsamen Rollen nicht |
| L3 | Soll dieselbe Taste jedes Mal gleich rauschen? | (a) ja; (b) zusätzlich die Songposition beim Anschlag in den Seed; (c) Schalter je Patch | (a). Bounce gleich Abspielen ist sicher. (b) hängt an gerundeten Beat-Werten und am internen Zähler bei Stopp. (c) lässt sich später ergänzen |
| L4 | Wie laut ist `pink()`? | (a) Faktor 0,1, nie über 1; (b) gleich laut wie `noise()`, Spitzen werden gekappt | (a). Kein Kappen. Lauter machen kannst Du in der Formel |
| L5 | Woher kommen die Filterwerte für Rosa? | (a) Kellet nach Prüfung der Bedingungen; (b) eigene Werte gleicher Bauart anpassen; (c) Verfahren Voss-McCartney ohne Filter (rund ±1 dB ungenau, etwa zwölf Rauschwerte je Sample) | **Eigene Werte gleicher Bauart, von uns berechnet (b).** Abweichend von der Empfehlung im Entwurf. Kellets Zahlen werden nicht verwendet, Werte und Messung stehen in 3.2 |
| L6 | Höchste `rate` in langsamen Rollen? | (a) 1000; (b) 48 000 wie überall | (a). Schneller sieht man dort nicht, kostet aber |
| L7 | Ausgabe von `logistic`? | (a) −1 bis 1; (b) 0 bis 1 | (a). Wie alle Wellen und wie `lorenz` |
| L8 | Welche Koordinate liefert `lorenz`? | (a) nur x; (b) zweites Argument für x, y, z; (c) zusätzlich `lorenzz(freq)` | (a). Am brauchbarsten, der Rest ist später reine Ergänzung |
| L9 | Lorenz-Schrittweite `h`? Später unveränderlich | (a) 0,02; (b) 0,01 (doppelte Kosten, noch glatter) | (a). Stabil, gleicher Pegel, halbe Kosten |
| L10 | Höchstes `freq` bei `lorenz`? | (a) 2000 Hz; (b) 1000 Hz (rund halbe Kosten im schlimmsten Fall); (c) 8000 Hz | (a). Reicht für raue Texturen; höher klingt es wie Rauschen, dafür gibt es `noise()` |
| L11 | Verfahren für bandbegrenzte Wellen? | (a) Tabellen mit Frequenzmessung; (b) PolyBLEP; (c) Tabellen mit Frequenz als zweitem Argument | (a). (b) verfehlt das Ziel von −60 dB deutlich. (c) macht Fehler leicht möglich |
| L12 | Dämpfung der oberen Obertöne (wie hell klingen die sauberen Wellen)? | (a) Lanczos über alle, wie `PLAN.md`; (b) nur das oberste Viertel dämpfen; (c) keine | (b) nur das oberste Viertel, als **Startwert**. Die endgültige Wahl fällt nach einem Hörvergleich, sobald gebaut. **Nach Gehör bestätigt (24.12.2026)** |
| L13 | Alter Patch mit einem der neuen Namen? | (a) bleibt Fehler, bis Du die Formel änderst; (b) klingt nach dem Update | (a). Bestehende Patches ändern sich nie von selbst |
| L14 | Zusätzlich `phasor(f)`, ein Phasenzähler von 0 bis 1? | (a) in Version 2; (b) später; (c) nicht | (a). `phasor(f)` ist in Version 2 (Abschnitt 6). Erweitert den Umfang aus Frage 1 in `PLAN-phase3.md`, von Maxx so entschieden |
| L15 | Tempo-Eingang `bpm`? | (a) in Version 2; (b) später | (b). Reine Ergänzung ohne Bruch, `hold` und `beat` genügen vorerst |
| L16 | Pan aus der Formel? | (a) in Version 2; (b) später; (c) nicht | (b). Das ist eine neue Rolle in der Engine, kein Operator |
| L17 | Aftertouch jetzt mitnehmen? | (a) ja, als Eingang in Version 2; (b) eigener Nachtrag | (b). Hat mit diesen Operatoren nichts zu tun, sollte aber vor M3 entschieden sein |
| L18 | Harte Phasensprünge in den bandbegrenzten Wellen (Hörmappe 24.12.2026)? | (a) wie bisher: der Sprung zählt als sehr hoher Ton; (b) überbrückt: die letzte Frequenz gilt ein Sample länger | (b), nach Gehör (Maxx, 24.12.2026), Regel in 5.1 |
| L19 | Sehr langsames Gleiten: Sprung auf die letzte Tabelle bei etwa 19,5 Hz? | (a) wie bisher; (b) über `q` = 1024 bis 1280 überblendet | (b), nach Gehör (Maxx, 24.12.2026), Regel in 5.1 |
