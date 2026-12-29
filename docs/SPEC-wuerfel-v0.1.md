# Spezifikation Würfel v0.1 („Neu würfeln“ und „Mutieren“)

**Status: Freigegeben von Maxx am 23.12.2026.** Dokument-Version 0.1, 23.12.2026. Konkretisiert die Pakete 6 bis 8 aus `PLAN-phase3.md`. Gebaut; Phase 3 ist seit dem 25.12.2026 abgeschlossen (`PLAN-phase3.md`; beim Abschluss waren die Handtests dazu in Live und Logic nicht getestet).

**Stand 25.12.2026, nach dem Hören:** Stab und Effekt-Klang (Abschnitt 19) sind freigegeben. Der Melodie-Typ ist gestrichen. Das Arp-Rezept (Abschnitt 5.3) ist neu geschrieben und seit dem 25.12.2026 ebenfalls freigegeben.

Was mit **(entschieden Wn)** markiert ist, hat Maxx am 23.12.2026 entschieden. Frage und Grund stehen in Abschnitt 18. Zahlenwerte der Rezepte und Grenzen sind Startwerte: Sie werden mit dem 10 000er-Lauf und mit Deinen Ohren nachgestellt. Jede Änderung daran erhöht die Würfel-Version.

## 1. Wofür der Würfel da ist, und was feststeht

Der Würfel erzeugt neue Klänge nach Regeln. Es ist klassischer Zufall, keine KI.

| Wort | Bedeutung |
| --- | --- |
| **Wurf** | Ein Klick und sein Ergebnis: ein vollständiger Patch |
| **Neu würfeln** | Baut den Klang nach dem Rezept eines Instrumenttyps neu |
| **Mutieren** | Verändert den vorhandenen Klang ein Stück weit |
| **Stärke** | 0 bis 100, von „ähnlich“ bis „wild“. Je Knopf ein eigener Regler |
| **Seed** | Die Startnummer des Zufalls. Gleiche Nummer und gleiche Umstände ergeben den gleichen Wurf |
| **Versuch** | Ein Kandidat innerhalb eines Wurfs. Fällt er im Sicherheitsnetz durch, kommt der nächste |
| **Sicherheitsnetz** | Probe-Wiedergabe im Hintergrund, die schlechte Kandidaten aussortiert |

Schon entschieden (`PLAN.md`, `PLAN-phase3.md`, 23.12.2026):

- Änderungen nur über die Befehlsschicht, ein Wurf ist **ein** Rückgängig-Schritt.
- Typen zuerst: Kick, Bass, Arp, Pad. Später kamen Stab und Effekt-Klang dazu (Abschnitt 19).
- Grenzen des Sicherheitsnetzes fest im Code. Startwerte: still unter −50 LUFS, zu laut bei dauerndem Limiter-Einsatz vor der Angleichung, danach −18 LUFS.
- Der Würfel darf Slots, Regler, Filter und Unison ändern, „Neu würfeln“ außerdem den Stimmen-Modus je Typ **(entschieden W6, erweitert die Entscheidung 4 aus `PLAN-phase3.md`)**. Tonart, Skala, Master und Effekte bleiben.
- Sperren und Seed stehen im Patch, der Verlauf gilt je Instanz, das Herz speichert ein Benutzer-Preset.
- Die Probe-Wiedergabe läuft im Hintergrund auf einer Kopie, nie im Audio-Thread. Der Würfel steht auch in der Einfach-Ansicht.

**LUFS** ist ein Lautheitsmaß, das dem Ohr folgt. **dBFS** misst den Ausschlag: 0 dBFS ist der höchste Wert, den eine Datei fassen kann.

## 2. Der Zufallsgenerator

### 2.1 Verfahren

Eigener Code, nur ganze Zahlen mit 64 Bit. Die Mischfunktion ist die von **SplitMix64** (ein veröffentlichtes, gemeinfreies Verfahren). Überlauf beim Rechnen ist gewollt und in C++ für vorzeichenlose Zahlen genau festgelegt, deshalb liefern arm64 und x86 dieselben Bits.

```cpp
constexpr uint64_t kGamma = 0x9E3779B97F4A7C15u;
uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}
// tag: Würfel-Version, Typ (Kick 1, Bass 2, Arp 3, Pad 4, Stab 5, Effekt-Klang 7), Art (0 neu, 1 mutieren), Versuch 0..7
uint64_t tag = (uint64_t(diceVersion) << 32) | (uint64_t(type) << 24) | (uint64_t(mode) << 16) | attempt;
uint64_t key = mix64(mix64(seed) ^ mix64(tag + kGamma));
uint32_t draw(uint32_t id)            { return mix64(key + (uint64_t(id) + 1) * kGamma) >> 32; }
uint32_t pick(uint32_t id, uint32_t n) { return uint32_t((uint64_t(draw(id)) * n) >> 32); }  // 0 .. n-1
```

**Die Würfel-Version gilt je Typ.** Ändert sich nur das Rezept eines Typs, steigt nur dessen Version, damit die Seeds der anderen Typen gleich bleiben. Stand heute: **Arp 2**, alle anderen 1. Beim **Mutieren** geht immer die 1 in den Zufall ein, weil sich dessen Regeln nicht geändert haben.

**Alte Arp-Seeds:** Ein Patch speichert alle Formeln und Regler, ein alter Arp-Patch klingt deshalb unverändert. Gibst Du seinen Code (`ARP1-…`) neu ein, meldet SQN `SQN-D005` und würfelt mit dem neuen Rezept, das ergibt einen anderen Arp. „Mutieren“ erkennt die alten Arp-Formeln nicht mehr als Rezept und behandelt sie wie von Hand gebaut: Es verstellt Regler, tauscht aber keine Varianten.

**Warum jede Entscheidung eine feste Nummer `id` hat:** Der Zufall ist keine Kette, in der jede Ziehung die nächste verschiebt. Jede Entscheidung holt ihren Wert direkt aus Schlüssel und Nummer. Eine Sperre ändert deshalb nichts an den übrigen Werten, und der Code darf die Reihenfolge ändern.

| `id` | Wofür |
| --- | --- |
| 1 bis 64 | Wert des Reglers k1 bis k64 beim Neu würfeln |
| 100 bis 199 | Variante je Rolle: 100 Note-Index, 101 Gate, 102 Pitch, 103 Amp, 104 Osc, 105 Shaper, 106 Filter, 107 Rhythmus (Arp), 108 Figur (Arp) |
| 200 bis 299 | Unison, Verstimmung, Breite, Resonanz (in dieser Reihenfolge) |
| 1000 + k, 2000 + k | Mutieren: Auswahl und Betrag für Regler k |
| 3000 bis 3099 | Mutieren: Variantentausch |

Prüfwerte für den Test (Seed 1, Version 1, Kick, neu, Versuch 0): `key` = `0x0CAD5EFEC44BEC1D`. `draw(0)` = 3883202188, `draw(1)` = 1578393388, `draw(2)` = 2489949393. `pick(0, 3)` = 2.

### 2.2 Von der Zahl zum Wert

- **Auswahl mit Gewichten:** Gewichte addieren, `r = pick(id, Summe)`, die erste Variante nehmen, deren laufende Summe über `r` liegt. Eine **seltene** Variante hat das Gewicht `Gewicht × Stärke / 50` (ganzzahlig): bei Stärke 0 kommt sie nie, bei 100 doppelt.
- **Werte:** Jeder Bereich steht als zwei ganze Zahlen `lo`, `hi` und ein Teiler `div`. Die Stärke zieht ihn um die Mitte zusammen: `mid = (lo + hi) / 2`, `half = (hi − lo) / 2`, `w = half × (40 + 60 × Stärke / 100) / 100`, Ergebnis `mid − w + pick(id, 2w + 1)`, alles ganzzahlig. Erst ganz am Ende: `float(double(n) / double(div))`.
- **Warum so:** Ganze Zahlen und eine einzige Division sind auf jedem Prozessor gleich.
- **Verbot:** Im Würfel-Code keine `std::`-Verteilungen, keine `std::`-Mathe außer `floor`, keine Iteration über ungeordnete Behälter. `-ffp-contract=off` gilt wie überall.

### 2.3 Was zusammen den gleichen Patch ergibt

Gleich sein müssen: Würfel-Version, Seed, Typ, Art, Stärke, Ausgangspatch (mit Sperren, Skala, Effekten, Polyphonie, Macro-Werten) und die Sprache der Regler-Namen: Sie stehen in der Sprache der Oberfläche **(entschieden W1)**. Gleicher Seed in der anderen Sprache ergibt also den gleichen Klang mit anderen Namen.

| Ebene | Garantie |
| --- | --- |
| Kandidat eines Versuchs (vor dem Messen) | Byte-gleich auf arm64 und x86 |
| Fertiger Patch (nach dem Sicherheitsnetz) | Byte-gleich bei gleichem Programmstand auf gleicher Prozessorfamilie |
| Zwischen Mac und Windows | Fast immer byte-gleich, siehe Abschnitt 9 |

**Neu würfeln ohne Sperren** hängt klanglich nicht vom Ausgangsklang ab. **Mutieren** hängt ganz davon ab: Der Seed allein reicht dort nicht. Zum Weitergeben dient die Patch-Datei.

### 2.4 Seed anzeigen und eingeben

- 40 Bit, also 8 Zeichen aus `0123456789ABCDEFGHJKMNPQRSTVWXYZ` (Crockford Base32: ohne I, L, O, U, damit nichts verwechselt wird), angezeigt als `7K3M-9QXD` **(entschieden W2)**.
- Eingabe: Groß oder klein, Bindestriche und Leerzeichen egal, `I` und `L` zählen als 1, `O` als 0. Anderes ist `SQN-D004`.
- Der Kopierknopf liefert den vollen Code `BASS1-050-7K3M-9QXD` (Typ, Würfel-Version, Stärke, Seed). Eingefügt stellt er Typ und Stärke mit ein. Eine unbekannte Version meldet `SQN-D005`.
- Neue Seeds entstehen beim Klick aus `std::random_device`. Nur diese eine Stelle ist echter Zufall.
- Tippst Du einen Seed ein, gilt er für den nächsten Klick auf einen der zwei Knöpfe.

## 3. Ablauf eines Wurfs

1. Message-Thread: Seed festlegen, Ausgangspatch **kopieren**, Auftrag mit fortlaufender Nummer an den Würfel-Thread.
2. Würfel-Thread: Kandidat für Versuch 0 bauen (Abschnitt 4 oder 6), prüfen (Abschnitt 8), bei Ablehnung Versuch 1, höchstens **8 Versuche** **(entschieden W3)**.
3. Message-Thread: Ergebnis als ein `SetPatch` ausführen, innerhalb einer Host-Geste.

**Abbrechen:** Jeder neue Klick erhöht die Auftragsnummer. Der Würfel-Thread prüft sie zwischen den Versuchen und alle 4096 Samples und gibt alte Aufträge auf. Nur das Ergebnis des neuesten Klicks zählt. Hast Du inzwischen selbst etwas geändert, ein Preset geladen oder lädt der Host einen Zustand, wird das Ergebnis verworfen. **Bewegungen durch Host-Automation zählen dafür nicht:** `Session::revision()` steigt heute auch dabei, der Würfel braucht einen eigenen Zähler, sonst käme bei laufender Automation nie ein Wurf an.

**Alle 8 Versuche abgelehnt:** Nichts ändert sich, kein Verlaufseintrag, Meldung `SQN-D001` mit dem häufigsten Grund. Gleicher Seed scheitert dann wieder gleich.

## 4. Neu würfeln: gemeinsame Regeln

- **Slot-Reihenfolge** (nur die Rollen, die das Rezept nutzt): Note-Index, Gate, Pitch, Amp, Osc, Shaper, Filter. Slot-`id` 1, 2, 3 … in dieser Reihenfolge. Der Shaper liest `x`, der Osc liest den Pitch-Slot als Tonhöhen-Quelle.
- **Feste Reglerplätze je Typ:** k1 bedeutet bei jedem Kick-Wurf dasselbe, auch wenn eine Variante ihn nicht braucht (dann bleibt er leer). **Warum:** Deine Automation in der DAW behält ihren Sinn.
- Alle nicht gesperrten Pool-Regler werden zuerst zurückgesetzt (Wert 0, ohne Namen, 0 bis 1, keine Bindung). Regler-Bereich = Rezeptbereich, Wert = Standard = gezogener Wert.
- **Macros** heißen in allen Typen gleich: M1 Helligkeit (Brightness), M2 Länge (Length), M3 Härte (Hardness), M4 Bewegung (Movement). Sie stehen nach „Neu würfeln“ auf 0,5 **(entschieden W4)**. Ein Macro, das einen Effekt-Regler steuert oder einen gesperrten Regler treibt, behält Wert und Namen. Macros M5 bis M8 bleiben unberührt.
- **Macro-Bindung:** Zu jedem gebundenen Regler gehört eine Spanne. Sie wird so gekürzt, dass `Wert ± Spanne` im Rezeptbereich bleibt: `lo = Wert − Spanne`, `hi = Wert + Spanne`. Bei 0,5 klingt genau der gezogene Wert, und auch am Anschlag verlässt kein Macro den geprüften Bereich. „umgekehrt“ heißt: `lo` und `hi` getauscht.
- **Einstellungen:** `filter_type` = Tiefpass. Unison, Resonanz und `voice_mode` nach Rezept: Kick, Arp und Pad Poly, Bass Mono **(entschieden W6)**. **Warum:** Ein Bass mit überlappenden Noten matscht. `patch_gain_db` setzt das Sicherheitsnetz. Alles andere bleibt, auch `polyphony`, Glide und Limiter. Mutieren ändert den Stimmen-Modus nicht.
- **Morph und XY:** Nicht gesperrte Morph-Knoten und die Ecken des XY-Pads werden entfernt, weil sie auf alte Slots zeigen **(entschieden W5)**. Rückgängig holt sie zurück.
- **Name:** `Bass 7K3M-9QXD`. `meta` wird geleert.
- **Unison und Polyphonie:** Unison-Stimmen zählen zur Stimmengrenze. Unison wird gekürzt, bis `Unison × 4 ≤ polyphony` gilt (mindestens 1), damit ein Vierklang spielbar bleibt.

`REL(k)` steht in den Tabellen für das Ausklingen nach dem Loslassen: `(gate + (1 - gate) * exp(-t_off * k))`. Ohne diesen Teil klänge eine Note nie aus.

## 5. Die vier Rezepte

Spalte „Bereich“ ist `lo … hi`, die Schrittweite ist `1 / div`. „sel.“ heißt selten (Abschnitt 2.2). `{kN}` wird durch den Reglernamen `kN` ersetzt.

### 5.1 Kick

| Rolle | Variante (Gewicht) | Formel |
| --- | --- | --- |
| Pitch | Glocke (3) | `{k1} * exp(-(t * {k2})^2)` |
| Pitch | Kurve (2) | `{k1} * exp(-t * {k2})` |
| Amp | (1) | `exp(-max(t - {k3}, 0) * {k4}) * REL(60)` |
| Osc | Sinus (3) | `sin(tau * ph)` |
| Osc | Klick (2) | `sin(tau * ph + {k5} * exp(-t * 40) * sin(2 * tau * ph))` |
| Osc | Körper (1) | `0.85 * sin(tau * ph) + 0.15 * tri(ph)` |
| Shaper | weich (3) | `tanh({k6} * x) / tanh({k6})` |
| Shaper | hart (1, sel.) | `clamp({k6} * x, -1, 1)` |
| Shaper | keiner (1, sel.) | ohne Slot |

| Regler | Name de / en | Bereich, Schritt | Macro, Spanne |
| --- | --- | --- | --- |
| k1 | Drop-Tiefe / Drop depth | 18 … 48, 1 (Halbtöne) | M4, 10 |
| k2 | Drop-Tempo / Drop speed | Glocke 15 … 45, Kurve 20 … 60, 1 | ohne |
| k3 | Haltezeit / Hold | 0 … 0,08, 0,001 s | ohne |
| k4 | Abfall / Decay | 5,0 … 14,0, 0,1 | M2, 4 umgekehrt |
| k5 | Klick / Click | 0,2 … 2,0, 0,1 | M1, 1 |
| k6 | Drive | weich 1,0 … 8,0, hart 1,0 … 3,0, 0,1 | M3, 3 |

Shaper mit `oversample` 2. Unison 1, Verstimmung 0, Breite 0, Resonanz 0,2. Stimmen: Poly. Nur die Variante „Klick“ nutzt M1 und nur ein Shaper nutzt M3, sonst ist das Macro abgeblendet.

### 5.2 Bass

| Rolle | Variante (Gewicht) | Formel |
| --- | --- | --- |
| Pitch | keiner (2) | ohne Slot |
| Pitch | Vibrato (1) | `{k1} * sin(tau * {k2} * t) * min(t, 1)` |
| Pitch | Anschub (1) | `{k3} * exp(-t * {k4})` |
| Amp | gehalten (1) | `min(t * {k5}, 1) * REL({k6})` |
| Amp | gezupft (1) | `min(t * 500, 1) * ({k7} + (1 - {k7}) * exp(-t * {k8})) * REL({k6})` |
| Osc | Säge (3) | `{k9} * saw(ph) + (1 - {k9}) * sin(tau * ph)` |
| Osc | Puls (2) | `0.6 * sqr(ph, {k10}) + 0.4 * sin(tau * ph)` |
| Osc | FM 1 (1) und FM 2 (1) | `sin(tau * ph + {k11} * exp(-t * {k12}) * sin(tau * ph * 1.0))`, bei FM 2 mit `2.0` |
| Osc | Orgel (1) | `0.55 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.15 * sin(3 * tau * ph)` |
| Shaper | (1) | `tanh({k13} * x)` |
| Filter | (1) | `{k14} + {k15} * vel + {k16} * exp(-t * {k17})` |

| Regler | Name de / en | Bereich, Schritt | Macro, Spanne |
| --- | --- | --- | --- |
| k1, k2 | Vibrato, Vib-Tempo / Vib rate | 0,03 … 0,15, 0,001; 4,0 … 6,0, 0,1 | ohne |
| k3, k4 | Anschub, Anschub-Zeit / Push time | 3 … 12, 1; 30 … 60, 1 | ohne |
| k5 | Anstieg / Attack | 100 … 500, 1 | ohne |
| k6 | Loslassen / Release | 15 … 40, 1 | M2, 10 umgekehrt |
| k7, k8 | Sockel / Floor, Abfall / Decay | 0,20 … 0,70, 0,01; 3,0 … 12,0, 0,1 | k8: M2, 4 umgekehrt |
| k9, k10 | Sägeanteil / Saw mix, Pulsbreite / Width | 0,30 … 0,80, 0,01; 0,25 … 0,50, 0,01 | ohne |
| k11, k12 | FM-Stärke / FM amount, FM-Abfall / FM decay | 0,3 … 2,5, 0,1; 1,0 … 8,0, 0,1 | k11: M4, 0,8 |
| k13 | Drive | 1,0 … 4,0, 0,1 | M3, 1 |
| k14 | Grundfilter / Base cutoff | 6 … 24, 1 (Halbtöne über der Note) | M1, 9 |
| k15, k16, k17 | Anschlag / Velocity, Filterhub / Env depth, Filterzeit / Env time | 0 … 18, 1; 6 … 42, 1; 3,0 … 12,0, 0,1 | ohne |

Shaper mit `oversample` 2. Unison 1, Verstimmung 0, Breite 0, Resonanz 0,10 … 0,55. **Stimmen: Mono (entschieden W6).** „Bleibt tief“: Kein Rezeptteil verschiebt die Grundfrequenz nach oben, zusätzlich prüft Abschnitt 8.

### 5.3 Arp

**Status: freigegeben** (Maxx, nach dem Hören, 25.12.2026). Das erste Arp-Rezept war nach dem Hören „nicht brauchbar“: kein klarer Anschlag, kein Antrieb, unmusikalische Töne. Dieses ersetzt es. Arp hat deshalb Würfel-Version 2 (Abschnitt 2.1).

Sechzehntel, zwei Takte im 4/4, an die Songposition gebunden. `S` steht für `mod(floor(beat * 4), 16)`, die Sechzehntel im Takt (0 bis 15).

**Rhythmus** (je Gewicht 1, Nummer 107). Die Formelsprache kennt keine Schleifen und kein Gedächtnis. Deshalb sind die Rhythmen so gewählt, dass eine einzige Rechnung sagt, wie viele Schritte im Takt schon geklungen haben: `floor((A * S + B) / D)`. Ein Schritt klingt, wenn diese Zahl danach um eins steigt.

| Rhythmus | Ein Takt | Klingende Schritte | A, B, D |
| --- | --- | --- | --- |
| Sechzehntel | `xxxx xxxx xxxx xxxx` | 16 | 1, 0, 1 |
| Galopp | `x.xx x.xx x.xx x.xx` | 12 | 3, 1, 4 |
| Offbeat | `.xxx .xxx .xxx .xxx` | 12 | 3, 0, 4 |
| 3-3-2 | `x..x ..x. x..x ..x.` | 6 | 3, 5, 8 |
| Punktiert | `x..x ..x. .x.. x..x` | 6 | 1, 2, 3 |

| Rolle | Formel |
| --- | --- |
| Note-Index | `Ton(Figur) + N * (mod(floor(beat * 4), 32) > 31.5 - 4 * min(round({k8}), 3))` |
| Gate | `floor((A * (S + 1) + B) / D) - floor((A * S + B) / D)` |
| Amp | `0.5 * min(frac(beat * 4) * 200, 1) * clamp(({k2} - frac(beat * 4)) * 30, 0, 1) * exp(-frac(beat * 4) * {k3}) * (1 - {k9} * (1 - Akzent)) * REL(30)` |
| Osc | Säge (3): `0.6 * blsaw(ph) + 0.25 * sin(tau * ph)`; Doppel-Säge (3): `0.4 * (blsaw(ph) + blsaw(phasor(freq * 1.007) + 0.5))`; Rechteck (2): `0.5 * blsqr(ph, {k4})`; Säge mit Oktave (2): `0.45 * blsaw(ph) + 0.3 * blsqr(phasor(freq * 2.0), 0.5)`; Orgel (1, sel.): `0.5 * (sin(tau * ph) + 0.5 * sin(2 * tau * ph) + 0.33 * sin(3 * tau * ph))` |
| Shaper | weich (3): `tanh({k11} * x) / tanh({k11})`; keiner (1) |
| Filter | `{k5} + {k6} * exp(-frac(beat * 4) * {k7}) + {k10} * Akzent` |

**Figur und Takt.** `c` ist die Zahl der in diesem Takt schon geklungenen Schritte (die Formel oben). Jeder klingende Schritt bekommt den **nächsten** Ton der Figur, und jeder Takt fängt mit dem Grundton an, also mit der gehaltenen Taste. So bleibt die Figur in jedem Rhythmus ganz. Beim Offbeat bleibt die Eins frei für den Kick, der Grundton liegt auf der zweiten Sechzehntel.

Die Figuren spielen vier Akkordtöne 0 bis 3 (je Gewicht 1):

| Figur | Töne | Formel für den Akkordton |
| --- | --- | --- |
| Auf | 0 1 2 3 | `mod(c, 4)` |
| Auf und ab | 0 1 2 3 2 1 | `3 - abs(mod(c, 6) - 3)` |
| Oktavsprung | 0 3 2 3 | `select(mod(c, 2) < 0.5, mod(c, 4), 3)` |
| 1-5-8-5 | 0 2 3 2 | `select(mod(c, 4) < 0.5, 0, 3 - abs(mod(c, 4) - 2))` |
| Oberton bleibt | 0 3 1 3 2 3 | `select(mod(c, 2) < 0.5, floor(mod(c, 6) / 2), 3)` |

**Akkordtöne je Skala.** Der Würfel darf die Skala nicht ändern, er rechnet den Akkordton `i` in Stufen der eingestellten Skala um. `N` ist die Zahl der Töne der Skala und damit eine Oktave.

| Skala | Stufen für 0, 1, 2, 3 | Formel |
| --- | --- | --- |
| Chromatisch (12 Töne) | 0, 7, 12, 19 | `7 * i - 2 * floor(i / 2)` |
| 7 Töne | 0, 2, 4, 7 | `floor(i * 7 / 3)` |
| Pentatonik (5) | 0, 2, 3, 5 | `round(i * 5 / 3)` |
| Dreiklang (3) | 0, 1, 2, 3 | `i` |

**Warum chromatisch ohne Terz:** Dort kennt SQN keine Tonart. Hältst Du einen Akkord, spielt jede Taste ihr eigenes Muster; eine fest eingebaute Terz ergäbe Dur und Moll gleichzeitig. Grundton, Quinte und Oktave passen zu beidem.

**Bogen über zwei Takte:** Im zweiten Takt liegen die letzten `{k8}` Schläge (1 bis 3) eine Oktave höher.

**Akzente** wiederholen sich mit dem Takt und gelten für Lautstärke und Filter (`{k1}`): auf den Schlägen (`mod(S, 4) < 0.5`), 3-3-2 (`mod(mod(S, 8), 3) < 0.5`) oder auf dem Offbeat (`abs(mod(S, 4) - 2) < 0.5`).

| Regler | Name de / en | Bereich, Schritt | Macro, Spanne |
| --- | --- | --- | --- |
| k1 | Akzent-Muster / Accent pattern | 0,0 … 4,0, 0,1 (Schwellen 1,5 und 2,5) | ohne |
| k2 | Notenlänge / Note length | 0,50 … 0,90, 0,01 | M2, 0,2 |
| k3 | Abfall / Decay | 1,5 … 4,0, 0,1 | ohne |
| k4 | Pulsbreite / Width | 0,20 … 0,50, 0,01 | ohne |
| k5 | Grundfilter / Base cutoff | 8 … 24, 1 | M1, 8 |
| k6, k7 | Filterhub / Env depth, Filterzeit / Env time | 24 … 48, 1; 5,0 … 14,0, 0,1 | ohne |
| k8 | Bogen / Arc | 0,5 … 3,5, 0,1 (Schläge, gerundet, höchstens 3) | ohne |
| k9 | Akzent / Accent | 0,25 … 0,60, 0,01 | M3, 0,15 |
| k10 | Akzent-Filter / Accent cutoff | 6 … 18, 1 | M4, 6 |
| k11 | Drive | 1,0 … 3,0, 0,1 | M3, 1 |

**Warum k1 und k8 in Zehnteln:** Unter Stärke 100 zieht Abschnitt 2.2 einen Bereich zur Mitte. Bei den ganzen Zahlen 1 … 3 bliebe dann nur die 2 übrig.

Shaper mit `oversample` 2. Unison 1, Resonanz 0,20 … 0,60. Stimmen: Poly (jede gehaltene Taste spielt das Muster von ihrem Ton aus).

**Sperren beim Arp:** Figur und Gate müssen denselben Rhythmus zählen. Ein gesperrter Note-Index- oder Gate-Slot gibt dem neuen Wurf seinen Rhythmus vor, ein gesperrter Amp- oder Filter-Slot seinen Regler `Akzent-Muster`. **Mutieren** behält den Rhythmus.

**Kein Delay:** Effekte bleiben beim Würfeln, wie sie sind (Abschnitt 1). Ein Echo im Tempo stellst Du selbst ein.

### 5.4 Pad

| Rolle | Variante (Gewicht) | Formel |
| --- | --- | --- |
| Pitch | (1) | `{k1} * sin(tau * {k2} * t)` |
| Amp | (1) | `0.35 * clamp(t * {k3}, 0, 1) * REL({k4})` |
| Osc | Voll (3) | `0.5 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.2 * saw(ph)` |
| Osc | Weich (2) | `0.7 * tri(ph) + 0.3 * sin(2 * tau * ph)` |
| Osc | Schwebung (2) | `0.5 * sqr(ph, 0.5 + {k5} * sin(tau * {k6} * t)) + 0.3 * sin(tau * ph)` |
| Osc | Glas (1, sel.) | `sin(tau * ph + {k7} * (0.5 + 0.5 * sin(tau * {k8} * t)) * sin(2 * tau * ph))` |
| Filter | (1) | `{k9} + {k10} * sin(tau * {k11} * t)` |

| Regler | Name de / en | Bereich, Schritt | Macro, Spanne |
| --- | --- | --- | --- |
| k1, k2 | Vibrato, Vib-Tempo / Vib rate | 0 … 0,08, 0,001; 0,2 … 5,0, 0,1 | ohne |
| k3 | Anstieg / Attack | 0,5 … 3,0, 0,1 (höher ist schneller) | ohne |
| k4 | Loslassen / Release | 1,5 … 4,0, 0,1 | M2, 1 umgekehrt |
| k5, k6 | Schweb-Tiefe / PWM depth, Schweb-Tempo / PWM rate | 0,05 … 0,35, 0,01; 0,1 … 1,0, 0,1 | ohne |
| k7, k8 | Glanz / Shine, Glanz-Tempo / Shine rate | 0,2 … 1,5, 0,1; 0,05 … 0,50, 0,01 | ohne |
| k9 | Grundfilter / Base cutoff | 30 … 54, 1 | M1, 10 |
| k10, k11 | Filterwelle / Sweep, Wellentempo / Sweep rate | 0 … 18, 1; 0,05 … 0,60, 0,01 | k10: M4, 9 |

Der Faktor 0,35 ist nötig: Vier Töne mal vier Unison-Stimmen summieren sich sonst weit über die Limiter-Grenze (Abschnitt 17). Unison 2, 3 oder 4 (je Gewicht 1), Verstimmung 6 … 20 Cent, Breite 0,50 … 1,00, Resonanz 0,05 … 0,35. Stimmen: Poly.

### 5.5 Bausteine und Rauschen

- Der Würfel nutzt **nur reine Formeln**, keine Bausteine. Kick, Bass, Pad, Stab und Effekt-Klang brauchen die Sprachversion 2 nicht, ihre Patches bleiben in Format 2 (oder 3, wenn der Ausgangspatch Effekte nutzt, `SPEC-effekte`). Der Arp (Version 2) nutzt die bandbegrenzten Wellen `blsaw` und `blsqr` und `phasor`, seine Patches brauchen die Sprachversion 2.
- Sobald es Bausteine gibt, können sie als Varianten dazukommen (zum Beispiel `softclip` beim Kick-Shaper). Das kommt erst mit Würfel-Version 2 **(entschieden W7)**, und solche Patches brauchen Format 4. *(Stand 29.12.2026: Bausteine gibt es, aber kein Rezept nutzt sie.)*
- **Rauschen würde verbessern:** Anschlaggeräusch beim Kick, Atem bei Pad und Bass, Zupfgeräusch beim Arp. Snare und Hi-Hat als eigene Typen sind ohne Rauschen nicht sinnvoll.

## 6. Mutieren

Mutieren nimmt den **aktuellen** Patch. Slot-Zahl, Rollen und Reihenfolge, Macro-Werte und Morph bleiben.

**Regler.** Kandidaten sind alle nicht gesperrten Regler, die eine nicht gesperrte Formel liest, aufsteigend sortiert, `C` Stück. Geändert werden `1 + Stärke × (C − 1) / 100` Stück: die mit den kleinsten `draw(1000 + k)`. Der Betrag ist `(pick(2000 + k, 2001) − 1000) / 1000 × d`, mit `d = Spanne × (5 + 45 × Stärke / 100) / 100`. Danach auf den Bereich begrenzen.

- **Spanne** ist der Rezeptbereich, wenn die Formel noch wörtlich zu einer Variante des im Patch vermerkten Typs passt.
- Sonst (handgebauter Patch) der Reglerbereich, und `d` höchstens `Betrag des Werts × (10 + 90 × Stärke / 100) / 100 + 0,02 × Reglerbereich`. **Warum:** Werksregler haben weite Bereiche, ein Wert 3 in 0 bis 100 darf nicht auf 50 springen.
- **Regler an einem Macro:** Sein eigener Wert zählt nicht. Mutiert werden `lo` und `hi` der Bindung um denselben Betrag.

**Variantentausch** (nur bei erkannten Rezept-Formeln): Stärke unter 40 kein Tausch, 40 bis 74 eine Rolle, ab 75 zwei Rollen. Gewählt unter den nicht gesperrten Rollen mit mindestens zwei Varianten. Die neue Variante ist eine andere als die alte, ihre fehlenden Regler werden nach Abschnitt 4 gezogen.

**Unison und Resonanz** ändern sich erst ab Stärke 75, um höchstens ein Viertel des Rezeptbereichs, Unison um höchstens eine Stimme. Eine Resonanz, die ein Macro steuert, rührt „Mutieren“ nicht an (Maxx, 24.12.2026).

Zahlen, die ohne Regler in einer Formel stehen, bleiben **(entschieden W8)**. Rechnen nur mit Plus, Minus, Mal, Geteilt auf `double` (auf beiden Prozessorfamilien bitgleich). Gibt es nichts zu ändern: `SQN-D003`.

## 7. Sperren

| Sperre | Bleibt unverändert |
| --- | --- |
| **Slot** | Formel, Rolle, Name, Optionen (Tonhöhen-Quelle, Oversampling, ADAA, Aus), gebundene Zahlen und alle Regler, die er liest (Wert, Bereich, Name, Macro-Bindung) |
| **Regler** | Wert, Standard, Bereich, Name, Macro-Bindung. Die Formel, die ihn liest, darf sich ändern |

- **Mitgesperrt:** Liest ein gesperrter Slot `sN`, einen Morph-Knoten, das XY-Pad oder hat er eine Tonhöhen-Quelle, sind diese Slots und Knoten mitgesperrt (auch über mehrere Stufen). Die Oberfläche zeigt das blasse Schloss mit „mitgesperrt durch Slot 3“. **Warum:** Sonst läse der gesperrte Slot etwas anderes.
- **Macro eines gesperrten Reglers:** Das Macro behält Wert und Namen. Liest ein neuer Rezeptregler dasselbe Macro, wird er dazugebunden.
- **Neu würfeln mit Sperren:** Ein gesperrter Slot ersetzt den Rezept-Slot derselben Rolle. Gesperrte Slots anderer Rollen (oder ein zweiter Osc) kommen in ihrer alten Reihenfolge ans Ende ihrer Rollengruppe. Verschieben sich Positionen, werden die `sN`-Verweise mit `remapSlotReads` mitgezogen.
- **Rezept braucht einen gesperrten Regler:** Es nimmt den nächsten freien ab k18.
- Gesperrter Filter-Slot hält auch Filtertyp und Resonanz, gesperrter Osc-Slot auch Unison, Verstimmung und Breite **(entschieden W9)**.
- Beginn der Schwingung (Maxx, 24.12.2026): „Neu würfeln“ liefert immer „gleich“ (ein gesperrter Osc-Slot behält die Einstellung wie Unison), „Mutieren“ lässt sie, wie sie ist.
- Steuert ein Macro die Resonanz (Maxx, 24.12.2026): Ohne gesperrten Filter-Slot löst „Neu würfeln“ die Bindung, sonst wäre die gewürfelte Resonanz wirkungslos. Mit gesperrtem Filter-Slot bleiben Bindung, Name und Wert des Macros.
- Passt nicht alles (mehr als 8 Slots, kein freier Regler): `SQN-D002`, nichts ändert sich.
- Sperren ändern den Klang nicht. Setzen und Lösen ist ein Befehl und damit rückgängig machbar.

## 8. Sicherheitsnetz

### 8.1 Probe-Wiedergabe

48 kHz, Blöcke zu 128, eigene Mathe-Bibliothek, 120 BPM ab Beat 0, Master auf Standard (−6 dB), **Effekte aus**, **Limiter aus**, `patch_gain_db` 0, Macros des Kandidaten. **Warum ohne Effekte und eigenen Master:** Das Ergebnis soll nicht davon abhängen, wie laut Du gerade hörst. Die Noten sind die Phrasen der Werks-Presets (im Kern, `core/include/sqn/phrases.h`): Kick acht Schläge C2, Bass eine Linie um C2, Arp ein Dreiklang 4 s, Pad ein Vierklang 4,5 s. Beim Mutieren ohne Typ-Vermerk gilt der gewählte Typ.

### 8.2 Prüfungen in dieser Reihenfolge

Die billigen zuerst. Die erste, die durchfällt, beendet den Versuch. Alle Schwellen außer −50 und −18 LUFS sind Startwerte **(entschieden W17)**: Sie werden nach dem 10 000er-Lauf mit den Zahlen und Deiner Hörmappe nachgestellt.

**Was „Limiter dauernd im Einsatz“ hier heißt:** Der weiche Limiter biegt schon ab der halben Grenze (−7 dBFS). Gezählt wird trotzdem erst oberhalb von −1 dBFS, also wenn er wirklich viel wegdrücken müsste. Ab −7 dBFS gezählt fielen viele gesunde Klänge durch.

| Nr. | Prüfung | Abgelehnt, wenn (Startwert) |
| --- | --- | --- |
| 1 | Dokument und Übersetzen | ein Fehler, ein Ersatzklang, die Warnung „Amp klingt nie aus“ |
| 2 | Rechenkosten | weniger Stimmen möglich als `min(polyphony, Töne × Unison)` mit Töne = 4 (Effekte des Ausgangspatches mitgerechnet) |
| 3 | Ausreißer | ein Wert ist NaN oder unendlich, oder die Spitze liegt über +24 dBFS |
| 4 | Still | unter −50 LUFS |
| 5 | Lücken | in den ersten 0,5 s nach Phrasenbeginn (Pad: 1,5 s) keine Spitze über −40 dBFS |
| 6 | Zu laut | in mehr als der Hälfte der hörbaren 10-ms-Stücke liegt die Spitze über der Limiter-Grenze −1 dBFS |
| 7 | Nur Rauschen | Flachheit über 0,35 |
| 8 | Bass bleibt tief (nur Bass) | weniger als die Hälfte der Energie unter 300 Hz |
| 9 | Ausklang | 1 s (Pad: 4 s) nach dem letzten Loslassen noch Spitzen über −60 dBFS |
| 10 | Pegelangleich | −18 LUFS nur mit mehr als 3 dB Fehlbetrag erreichbar |

**NaN:** Die Engine ersetzt NaN am Ausgang schon durch 0, und alle Formel-Funktionen liefern endliche Zahlen. Prüfung 3 ist deshalb ein zweiter Zaun, kein erwarteter Grund.

**„Nur Rauschen“ in Worten:** Man zerlegt ein kurzes Stück Klang in seine Tonhöhen (Fourier-Analyse: wie viel Energie sitzt bei welcher Frequenz). Ein Ton hat wenige hohe Spitzen, Rauschen ist überall etwa gleich stark. Die **Flachheit** ist der geometrische Mittelwert dieser Energien geteilt durch den gewöhnlichen Mittelwert: nahe 0 bei Tönen, gemessen 0,56 bei reinem Rauschen. Rechnung: Fenster 4096 Samples (Hann), Schritt 2048, 40 Hz bis 16 kHz, nur Fenster lauter als −50 dBFS, davon der Median.

**Pegelangleich:** `g = −18 − L` (L = gemessene Lautheit), aber nie so viel, dass die Spitze über −1,5 dBFS steigt (Regel der Werks-Presets). Dann zweite Wiedergabe **mit** Limiter und höchstens zwei Korrekturen wie in `sqn_levels`. `g` wird auf Schritte von 0,25 dB gerundet, auf −24 bis +24 begrenzt und als `patch_gain_db` gespeichert.

Geprüft wird bei Macros in der Stellung des Kandidaten. Dass die Anschläge 0 und 1 im Rezeptbereich bleiben, sichert Abschnitt 4 **(entschieden W10)**. Der Rezept-Test prüft die Enden.

## 9. Annehmen oder ablehnen nahe der Grenze

Auf derselben Prozessorfamilie rechnet die Engine bitgleich, also fällt jede Entscheidung gleich aus. Zwischen Mac und Windows darf der Klang minimal abweichen (unter −100 dB). Ein Messwert, der fast genau auf einer Grenze liegt, kann dann verschieden ausfallen.

- Jeder Messwert wird vor dem Vergleich gerundet (LUFS und dB auf 0,1, Anteile auf 1 %, Flachheit auf 0,01).
- Die Messung nutzt nur Grundrechenarten, Wurzel und die eigene Mathe-Bibliothek, kein `std::log10`, `std::pow`, `std::tan`. Die Filterwerte der Lautheitsmessung bei 48 kHz stehen als feste Zahlen aus der Norm im Code.
- **Ehrlich:** Runden verschiebt die Kante, es entfernt sie nicht. Zwischen den Systemen ist „gleicher Seed, gleiche Bytes“ deshalb sehr wahrscheinlich, aber nicht beweisbar. Verlangt wird „byte-gleich je Prozessorfamilie“ **(entschieden W11)**. Das Gate wird auf Apple Silicon geprüft (Windows ist zurückgestellt).

## 10. Neuer Klang, während Du spielst, und Automation

**(entschieden K1)** Ein Wurf wechselt den ganzen Patch. Dafür gilt dieselbe Regel wie beim Preset-Wechsel. Sie steht einmal, in `SPEC-presetverwaltung-v0.1.md`, Abschnitt 9.1. Sie gilt für „Neu würfeln“, „Mutieren“ (auch wenn sich nur ein Regler ändert), „Voriger Wurf“, „Nächster Wurf“ und für Rückgängig und Wiederholen dieser Schritte.

Für Dich heißt das: Ein gehaltenes Pad oder ein laufendes Arpeggio setzt beim Wurf neu ein und spielt sofort den neuen Klang. Setzen und Lösen von Sperren ändert keinen Klang und startet nichts neu.

Die Engine-Arbeit dafür kommt **vor** der Würfel-Oberfläche (`PLAN-phase3.md`, Paket 7a).

**Host-Automation:**

- Der Wurf läuft als Geste (`beginEdit`/`endEdit`). Die DAW zeichnet nur auf, wenn sie gerade aufzeichnet.
- Spielt die DAW Automation auf einem Regler ab, überschreibt sie den Würfelwert sofort wieder. Das bleibt so: Deine Automation gewinnt. Die Würfel-Hilfe sagt es.
- Regler-Namen und Bereiche ändern sich mit dem Wurf, das Plugin meldet das dem Host. Die Host-IDs bleiben.
- Stoppt oder läuft der Transport, ändert das am Wurf nichts (die Probe-Wiedergabe hat ihren eigenen Zähler).

## 11. Verlauf und Herz

- **Verlauf:** je Plugin-Instanz, nicht im Projekt, höchstens 50 Einträge (ganzer Patch mit Würfel-Angaben) **(entschieden W13)**. Vor dem ersten Wurf kommt der Ausgangsklang als Eintrag 0 hinein, er geht so nie verloren.
- „Voriger Wurf“ und „Nächster Wurf“ setzen den Eintrag als `SetPatch` (ein Rückgängig-Schritt). Deine **aktuellen** Sperren bleiben dabei.
- Ein neuer Wurf hängt sich hinten an, auch wenn Du gerade zurückgeblättert hast. Nichts wird abgeschnitten. Der älteste Eintrag ab Nummer 1 fällt heraus.
- Der Verlauf ist etwas anderes als Rückgängig: Er springt nur zwischen Würfen, Rückgängig nimmt jeden Schritt zurück, auch Deine Handänderungen.
- **Herz:** speichert den aktuellen Patch ohne Dialog als neues Benutzer-Preset und setzt es als Favorit **(entschieden V13)**. Name, Kategorie, Ordner und das Verhalten bei vorhandenen Namen legt `SPEC-presetverwaltung-v0.1.md`, Abschnitt 7 fest. Die Kategorie-Kennungen sind dieselben Wörter wie die Würfel-Typen (`kick`, `bass`, `arp`, `pad`, `stab`, `fx`). Das Herz ist danach gefüllt. Ein zweiter Klick tut nichts, gelöscht wird in der Preset-Verwaltung **(entschieden W14)**.

**Panel folgt dem geladenen Preset (Maxx, 24.12.2026).** Wird ein Preset geladen (Browser, Pfeile, Preset-Liste der DAW, Drag-and-Drop) und hat es das Feld `dice`, stellt das Würfel-Panel Typ und beide Stärken darauf ein, wie beim Laden eines Projekts. Ohne das Feld bleibt das Panel, wie es ist. Die Sperren sind wie beim Projekt die des geladenen Patches. **Warum:** Sonst mutiert der nächste Klick einen Pad-Klang mit den Einstellungen für Kick.

## 12. Zusätze am Patch-Format

Die Felder stehen auch in `SPEC-patchformat`, Abschnitt 6a. Zwei neue optionale Felder auf oberster Ebene:

```json
"dice":  {"version": 1, "type": "bass", "seed": "7K3M9QXD", "mode": "new", "strengthNew": 50, "strengthMutate": 30},
"locks": {"slots": [2, 5], "knobs": ["k3", "k14"]}
```

| Feld | Bedeutung | Wirkung auf ältere Versionen |
| --- | --- | --- |
| `dice` | Woraus der Wurf entstand, und die Stellung von Typ und Stärke. `mode`: `new` oder `mutate`. Fehlt vor dem ersten Wurf | Warnung `SQN-F015`, Klang gleich, beim Speichern fehlt das Feld |
| `locks` | Slot-`id`s und Reglernamen. Leere Listen werden nicht geschrieben | ebenso: die Sperren gehen dort verloren |

- **Keine neue Format-Version**, weil sich der Klang nicht ändert (Regel aus Abschnitt 5 der Patch-Spec, wie bei `layout`).
- Unbekannter Typ, fremde Slot-`id` oder `k65`: `SQN-F014`, falscher Typ `SQN-F013`. Eine **höhere** `dice.version` ist kein Fehler.
- `patch_gain_db` ist schon vorhanden.
- Neue Befehle: `SetDiceLocks`, `SetDiceInfo` (beide übersetzen nicht neu). Der Wurf selbst ist `SetPatch`.

## 13. Oberfläche

Alle Texte kommen aus `texts.json`, Anrede „Du“.

| Element | Deutsch | English | Einfach | Experte |
| --- | --- | --- | --- | --- |
| Bereich | Würfel | Dice | eigene Zeile | Tab „Würfel“ |
| Typ | Instrument: Kick, Bass, Arp, Pad, Stab, Effekt-Klang | Instrument | ja | ja |
| Knopf | Neu würfeln | Roll new | ja | ja |
| Knopf | Mutieren | Mutate | ja | ja |
| Zwei Regler | Stärke (ähnlich … wild) | Strength (similar … wild) | ja | ja |
| Schloss am Teil | Tonhöhe, Lautstärke, Klang, Filter, Rhythmus behalten | Keep pitch, volume, tone, filter, rhythm | ja | nein |
| Schloss | am Slot und am Regler | on slot and knob | nein | ja |
| Zähler | 2 gesperrt, Alle lösen | 2 locked, Unlock all | ja | ja |
| Feld | Seed, Kopieren | Seed, Copy | ja | ja |
| Knöpfe | Voriger Wurf, Nächster Wurf | Previous roll, Next roll | ja | ja |
| Herz | Merken | Keep | ja | ja |
| Anzeige | Würfle … (Versuch 2 von 8) | Rolling … (try 2 of 8) | ab 0,3 s | ab 0,3 s |

- Standard: Stärke Neu 50, Mutieren 30. Beim Typwechsel passiert nichts, bis Du klickst.
- **Einfach-Ansicht ohne Slots:** Die fünf Schlösser sperren die Slots der Rolle: Tonhöhe = Pitch, Lautstärke = Amp, Klang = Osc und Shaper, Filter = Filter, Rhythmus = Gate und Note-Index **(entschieden W15)**.
- Würfel nur auf Klick, nie beim Laden. Muss bei 800×500 und in allen Themes passen. Eine Hilfeseite „Würfel“ in beiden Sprachen.

## 14. Fehler-IDs

Neuer Bereich `SQN-D`, Datei `errors_dice.json`, Zahlen ab 5000 (`SQN-B` belegt 4000, `SQN-R` der Preset-Verwaltung 6000). Aufbau wie die anderen Kataloge.

| Kennung | Fall | Folge |
| --- | --- | --- |
| `SQN-D001` | Kein Versuch hat bestanden (mit Grund, bei Sperren: „Vielleicht ist ein gesperrter Slot stumm“; bei „klingt nicht aus“ mit gesperrtem Amp nennt der Grund dessen Slot) | nichts ändert sich |
| `SQN-D002` | Kein Platz neben den Sperren (Slots, Regler) | nichts ändert sich |
| `SQN-D003` | Nichts zu mutieren (alles gesperrt oder keine Regler) | nichts ändert sich |
| `SQN-D004` | Seed-Eingabe ungültig | Feld rot |
| `SQN-D005` | Seed stammt von einer anderen Würfel-Version | Hinweis, gewürfelt wird mit der eigenen |

## 15. Schnittstelle

Modul `Dice` im Kern, ohne JUCE: `DiceResult roll(const Document& start, const DiceRequest&, const std::atomic<uint64_t>& newestJob, const DiceJudge& judge = {})`. Der `judge` ist das Sicherheitsnetz (Abschnitt 8, `diceSafetyNet()`); ohne ihn laufen nur die Prüfungen 1 und 2. Ergebnis: Patch oder Fehler, Zahl der Versuche, Grund je Ablehnung. Kein Zugriff auf `Session`, keine globalen Zustände. Ein Thread je Instanz mit niedriger Priorität. Der MCP-Server (`roll_dice`) ruft dieselbe Funktion.

Für die Probe-Wiedergabe brauchte `core/tools/render_lib.h` zwei Korrekturen (beide gebaut, Stand 29.12.2026):

- Die Patch-Einstellung `limiter` beachten. Damals übergingen `sqn_render` und `sqn_levels` sie und renderten immer mit Limiter; heute lesen sie die Einstellung aus der Patch-Datei.
- Pegel ohne Anlauf setzen (Option `settled`, sonst aus). Damals glitt der Master am Anfang vom Standard zum Wert der Datei (gemessen: bei −30 dB in den ersten 10 ms Spitze −12,5 dBFS, danach −32,7).

Das Sicherheitsnetz selbst rendert im Kern (`diceRender` in `core/src/dice_net.cpp`): Dort steht alles fest, bevor die Engine startet.

## 16. Tests

| Test | Inhalt |
| --- | --- |
| Generator | Prüfwerte aus 2.1, Seed-Text hin und zurück, ungültige Eingaben |
| Gleichheit | Gleiche Eingaben zweimal: byte-gleich, auch nach Speichern und Laden. Goldene Prüfsummen je Typ und Art. Ändert sich eine, ohne dass die Würfel-Version steigt, schlägt der Test fehl |
| Sperren | Zufällige Sperren: Gesperrtes bleibt byte-gleich, jeder Wurf besteht die Dokumentprüfung |
| Rezepte | Jede Variante jeder Rolle einmal erzwungen, übersetzt ohne Fehler. Alle Regler an beiden Bereichsenden: nicht still, kein Ausreißer |
| Netz | Je Prüfung ein Patch, der genau daran scheitert. Abbrechen, alle Versuche abgelehnt |
| **10 000 Würfe (Gate)** | Feste Seeds, 2000 „Neu“ je Typ und 2000 „Mutieren“ (je 500, als Kette) **(entschieden W16)**. Bericht als CSV: Ablehnungen je Grund und Typ, Versuche je Wurf, Zahl der `SQN-D001`, belegte Regler, Zeit. Alle ausgegebenen Patches werden **unabhängig** neu gemessen: keiner still, keiner über den Grenzen. Zweiter Lauf: dieselben Bytes |
| CI | 25 Würfe je Typ plus 24 Mutationen, Ziel unter 1 Minute |
| Oberfläche und Host | Wechsel bei gehaltener Note nach K1 (ohne Knacksen, neuer Klang hörbar), Automation, Rückgängig, Projekt speichern und laden, beide Sprachen. Live, am Ende Logic |
| Gehört | Hörmappe (HTML) mit 10 Würfen je Typ und Stärke 20, 50, 90: Du wählst je Klang gut oder nicht |

Ziel für die Ablehnungsquote je Typ: unter 20 % der Versuche, `SQN-D001` ohne Sperren nie.

## 17. Gemessen am 23.12.2026, und Widersprüche

### 17.1 Messung der Rezepte

Aufbau: `sqn_render` aus `build/coreonly` (Apple Silicon), je Typ **40 von Hand erzeugte Zufallskandidaten** aus den Bereichen in Abschnitt 5 (Skript außerhalb des Repositorys, nicht der Generator aus Abschnitt 2). Master auf Standard, Effekte aus, Limiter praktisch außer Spiel (Amp um 24 dB abgesenkt und wieder hochgerechnet). Phrasen aus `level_target.h`. Alle vier Rollen-Formeln der Tabellen kamen vor, aber nicht jede Kombination.

| Typ | Lautheit vorher (LUFS) | Spitze vorher (dBFS) | Pegelangleich (dB) | Lautheit danach (LUFS) | Größte Flachheit | Kleinster Tiefenanteil |
| --- | --- | --- | --- | --- | --- | --- |
| Kick | −20,3 … −14,2 | −9,0 … −7,0 | −3,8 … +2,3 | −18,0 … −17,9 | 0,000002 | 0,53 |
| Bass | −21,2 … −9,4 | −10,6 … −5,2 | −8,6 … +3,2 | −18,0 | 0,0000002 | 0,95 |
| Arp | −24,3 … −13,6 | −5,2 … −1,7 | −4,4 … +3,7 | −20,9 … −18,0 | 0,0004 | 0,56 |
| Pad | −17,9 … −12,1 | −8,4 … −1,6 | −5,9 … −0,1 | −18,2 … −18,0 | 0,0012 | 0,64 |

- **Ergebnis:** Keiner der 160 Kandidaten wäre nach den Prüfungen 4 bis 7, 9 und 10 abgelehnt worden (leisester −24,3 LUFS, leiseste Anfangsspitze −12 dBFS, kein Nachklang über −60 dBFS).
- **Pad ohne den Faktor 0,35:** Spitzen bis +7,5 dBFS, 21 von 40 wären „zu laut“ gewesen.
- **Arp:** Kurze Töne erreichen −18 LUFS nicht immer, weil die Spitze vorher an −1,5 dBFS stößt (bis 2,9 dB Fehlbetrag, knapp innerhalb der erlaubten 3 dB).
- **Flachheit zum Vergleich:** Sinus 0,0000000000001, Säge 0,005, FM mit krummem Verhältnis 0,00001, Sinus mit gleich viel Rauschen 0,18, fast nur Rauschen 0,55, reines Rauschen 0,56. Die Grenze 0,35 liegt dazwischen.
- **Zeit:** 0,35 s (Kick) bis 1 s (Pad) je Kandidat mit zwei Programmaufrufen und Auswertung in Python. Grob gerechnet dauern 10 000 Würfe damit ein bis drei Stunden. Im Kern sollte es deutlich schneller gehen, das ist nicht gemessen.

### 17.2 Messung zum Verhalten bei gehaltener Note

Kleines Testprogramm gegen `libsqn_core` (Synth mit `PatchExchange`). Das war der Stand **vor** K1 und ist der Grund für die Engine-Arbeit:

1. Gehaltene Noten behalten ihre alte Formel, der neue Klang gilt erst für neue Anschläge.
2. Regler- und Macro-Werte sind für alle Stimmen gemeinsam, die alte Formel liest die neuen Werte. Note gehalten mit k1 = 0,1 (Spitze 0,07), k1 auf 0,8 gesetzt: Spitze 0,57.
3. Es gibt nur eine alte Generation. Wer bei gehaltener Note zweimal würfelt, hört bei neuen Noten den ersten Wurf, bis die alte Note endet.

### 17.3 Nicht geprüft

Mutieren, Sperren, die Kostenregel für die Rezepte, die Bereichsenden aller Regler, die Ablehnungsquote des fertigen Generators, x86 und Windows, Live und Logic. Ob die Würfe **gut klingen**, hat niemand gehört.

### Widersprüche und Lücken

1. **Einfach-Ansicht:** `PLAN.md` will dort den „Würfel mit Sperren“, zugleich „keine Formeln, keine Slots“. Sperren gibt es nur für Slots und Regler. **Geklärt (W15):** fünf Schlösser für Klangteile.
2. **Stimmen-Modus:** Ein Rezept je Typ legt nahe, dass Bass Mono ist. Entscheidung 4 nennt nur Slots, Regler, Filter, Unison. **Geklärt (W6):** Entscheidung 4 ist um den Stimmen-Modus erweitert.
3. **„Laufende Stimmen behalten ihren alten Patch“** (`engine.h`, Formelsprache) stimmt für Formeln, nicht für Reglerwerte. **Geklärt für den Wechsel ganzer Patches (K1).** Offen: `SPEC-formelsprache-v1.0.md` („laufende Stimmen behalten den alten Knoten, neue Noten den neuen“) beschrieb den Wechsel ohne diese Ausnahme. *(Stand 29.12.2026: Dort steht der Hinweis in Abschnitt 5, Nr. 14; der Satz beim Morph-Knoten („NaN, Unendlich und Fehler“) ist unverändert.)*
4. **„Gleiche Seeds ergeben gleiche Patches“:** Die Gegenmaßnahme in `PLAN-phase3.md` (Abstand und Runden) senkt das Risiko zwischen Systemen, garantiert es aber nicht. Abschnitt 9. **Geklärt (W11):** Verlangt ist Gleichheit je Prozessorfamilie.
5. **Mutieren laut `PLAN.md`** ändert „Konstanten“. Hier sind das nur Zahlen, die an einem Regler hängen. **Geklärt (W8).** In `PLAN.md` vermerkt.
6. **Morph und XY** stehen nicht in der Liste dessen, was der Würfel ändern darf, müssen beim Neu würfeln aber weichen, wenn ihre Slots wegfallen. **Geklärt (W5).**
7. **Seed allein** beschreibt eine Mutation nicht. `PLAN.md` sagt „jeder Wurf hat eine Nummer, mit der er sich exakt wiederfinden und teilen lässt“. Das gilt nur für Neu würfeln ohne Sperren. **Offen** als Wortlaut in `PLAN.md`; dort vermerkt.
8. **Offen:** „Neu würfeln“ leert `meta`, also auch das Lizenzfeld. Bleibt dabei ein gesperrter Slot aus einem Werks-Preset stehen, geht dessen Lizenzangabe verloren, obwohl „Speichern unter“ sie behält (V14). Vor M3 klären; die Bank steht unter der AGPLv3 (Entscheidung Maxx, 24.12.2026).

## 18. Entscheidungen (Maxx, 23.12.2026)

Maxx hat alle offenen Fragen am 23.12.2026 entschieden. Wo nichts anderes steht, gilt die Empfehlung des Entwurfs. Die Spalte „Möglichkeiten“ zeigt, was zur Wahl stand.

| Nr. | Frage | Möglichkeiten | Entschieden und Grund |
| --- | --- | --- | --- |
| W1 | In welcher Sprache stehen die Regler-Namen eines Wurfs? | (a) Sprache der Oberfläche; (b) immer Englisch; (c) immer Deutsch | (a). Gleiche Regel wie bei Bausteinen (F7). Folge: gleicher Seed, andere Sprache, andere Namen bei gleichem Klang |
| W2 | Wie lang ist der Seed? | (a) 8 Zeichen; (b) 6 Zeichen; (c) Dezimalzahl | (a). Kurz genug zum Abtippen, über eine Billion Würfe |
| W3 | Wie viele Versuche je Wurf? | (a) 8; (b) 3; (c) 32 | (a). Bei 20 % Ablehnung praktisch nie erfolglos, und der schlimmste Fall bleibt bei wenigen Sekunden |
| W4 | Was passiert mit den Macro-Werten bei „Neu würfeln“? | (a) M1 bis M4 auf 0,5; (b) bleiben stehen | (a). Jeder Wurf startet in der Mitte und klingt wie geprüft. Automatisierte Macros überschreibt die DAW ohnehin |
| W5 | Morph und XY bei „Neu würfeln“? | (a) entfernen, außer mitgesperrt; (b) Würfel verweigern, solange es sie gibt | (a). Rückgängig holt alles zurück |
| W6 | Darf „Neu würfeln“ den Stimmen-Modus setzen (Bass Mono)? | (a) nein, bleibt; (b) ja, je Typ; (c) nur beim Bass Legato | **(b) ja, je Typ:** Bass Mono, Kick, Arp und Pad Poly. Eine ausdrückliche Erweiterung der früheren Entscheidung 4 aus `PLAN-phase3.md` |
| W7 | Nutzt der Würfel Bausteine? | (a) erst in Würfel-Version 2; (b) sofort, sobald Paket 3 fertig ist | (a). Version 1 ist unabhängig prüfbar, Patches bleiben älteren Programmen lesbar |
| W8 | Ändert Mutieren auch Zahlen ohne Regler? | (a) nein; (b) ja, vorsichtig | (a). In Formeln stehen Werte wie 2.0 oder 200, deren Änderung den Klang zerstört |
| W9 | Halten Slot-Sperren auch Filter- und Unison-Einstellungen? | (a) ja, Filter und Osc; (b) eigene Schlösser; (c) nein | (a). Kein weiterer Knopf, und es entspricht dem, was man erwartet |
| W10 | Prüft das Netz auch Macros am Anschlag? | (a) nein, die Rezeptgrenzen sichern das; (b) ja, zwei Wiedergaben mehr | (a), und der Rezept-Test prüft die Enden. (b) verdreifacht die Wartezeit |
| W11 | Reicht „byte-gleich je Prozessorfamilie“? | (a) ja; (b) Pegel nicht speichern, sondern beim Laden messen; (c) ohne Pegelangleich | (a). (b) und (c) widersprechen der Angleichung im Patch. Windows ist zurückgestellt |
| W12 | Engine-Korrekturen für gehaltene Noten? | (a) beide vor der Würfel-Oberfläche; (b) nur die Wartekette; (c) so lassen | **Ersetzt durch K1**, gemeinsam mit V15 der Preset-Verwaltung: Beim Wechsel eines ganzen Patches blenden klingende Stimmen in etwa 10 ms aus, gehaltene Tasten starten neu. Die Wartekette wird behoben. Eingefrorene Reglerwerte braucht es dafür nicht (`SPEC-presetverwaltung`, 9.1) |
| W13 | Verlauf: wie viele Würfe, im Projekt gespeichert? | (a) 50, nicht gespeichert; (b) 20, im Projekt | (a). Entschieden ist „je Instanz“, Treffer sichert das Herz |
| W14 | Was tut ein zweiter Klick aufs Herz? | (a) nichts; (b) Datei löschen | (a). Ein Klick soll nie eine Datei löschen |
| W15 | Sperren in der Einfach-Ansicht? | (a) fünf Schlösser für Klangteile; (b) Schloss je Macro; (c) nur Anzeige und „Alle lösen“ | (a). Verständlich ohne Slots und ohne neues Format |
| W16 | Woraus bestehen die 10 000 Gate-Würfe? | (a) 8000 neu, 2000 mutiert; (b) alle neu | (a). Auch Mutationsketten müssen sicher sein |
| W17 | Stimmen die Startwerte der Grenzen aus 8.2 (außer den entschiedenen −50 und −18 LUFS)? | (a) so starten und nach dem 10 000er-Lauf nachstellen; (b) vorher mit Hörproben festlegen | (a). Zahlen aus dem Lauf und Deine Hörmappe entscheiden besser als Schätzen |

## 19. Zwei weitere Typen: Stab und Effekt-Klang

**Status: Freigegeben von Maxx am 24.12.2026** (nach dem Hören, samt „Mutieren“).

Die Nummern im Zufallsgenerator sind **Stab 5, Effekt-Klang 7** (englisch Stab, FX). Die alten Nummern 1 bis 4 bleiben. Neue Typen werden nur hinten angehängt. In der Patch-Datei heißen sie `stab` und `fx` (dieselben Wörter wie die Preset-Kategorien), im Code `STAB1-…`, `FX1-…`.

**Gestrichen: Melodie.** Der Entwurf hatte als Nummer 6 einen Melodie-Typ. Maxx hat ihn am 24.12.2026 nach dem Hören gestrichen. Er war nie veröffentlicht. Die Nummer 6 bleibt leer.

**Für die vier alten Typen ändert sich durch die neuen kein Seed.** Seit der Freigabe gilt die Regel aus Abschnitt 5 auch für Stab und Effekt-Klang.

**Ältere Programmstände** kennen die zwei Wörter nicht: Sie laden einen Patch mit `"type": "stab"` gar nicht (`SQN-F014`). Das ist in Ordnung (Maxx, 24.12.2026).

Alles aus den Abschnitten 4, 6, 7 und 8 gilt auch hier: Macros M1 Helligkeit, M2 Länge, M3 Härte, M4 Bewegung, feste Reglerplätze je Typ, Sperren, Mutieren, Sicherheitsnetz. Ergänzungen:

- **Slot-Reihenfolge** bleibt Note-Index, Gate, Pitch, Amp, Osc, Shaper, Filter.
- **Keine Bausteine, kein Rauschen:** auch hier nur reine Formeln.

### 19.1 Stab

Ein kurzer, heller Schlag. **Den Akkord spielst Du:** Der Würfel baut keinen festen Akkord ein, weil feste Abstände aus der Tonart führen würden. In den Formeln stehen nur Oktaven.

| Rolle | Variante (Gewicht) | Formel |
| --- | --- | --- |
| Pitch | keiner (2) | ohne Slot |
| Pitch | Anschub (1) | `{k1} * exp(-t * {k2})` |
| Amp | Abklingen (3) | `0.4 * min(t * 500, 1) * exp(-t * {k3}) * REL({k4})` |
| Amp | abgehackt (2) | `0.35 * min(t * 500, 1) * clamp(({k5} - t) * 40, 0, 1) * REL({k4})` |
| Osc | Säge mit Oktave (3) | `{k6} * saw(ph) + (1 - {k6}) * saw(ph * 2)` |
| Osc | Puls (2) | `0.6 * sqr(ph, {k7}) + 0.4 * saw(ph)` |
| Osc | Orgel (2) | `0.4 * (sin(tau * ph) + 0.7 * sin(2 * tau * ph) + 0.5 * sin(4 * tau * ph) + 0.3 * sin(8 * tau * ph))` |
| Osc | FM (2) | `sin(tau * ph + {k8} * exp(-t * {k9}) * sin(tau * ph * 2.0))` |
| Osc | Säge (1) | `0.7 * saw(ph)` |
| Shaper | weich (3) | `tanh({k10} * x) / tanh({k10})` |
| Shaper | keiner (1) | ohne Slot |
| Filter | (1) | `{k11} + {k12} * vel + {k13} * exp(-t * {k14})` |

| Regler | Name de / en | Bereich, Schritt | Macro, Spanne |
| --- | --- | --- | --- |
| k1, k2 | Anschub, Anschub-Zeit / Push time | 3 … 12, 1; 40 … 90, 1 | ohne |
| k3 | Abfall / Decay | 4,0 … 11,0, 0,1 | M2, 2 umgekehrt |
| k4 | Loslassen / Release | 20 … 50, 1 | ohne |
| k5 | Dauer / Duration | 0,10 … 0,35, 0,01 s | M2, 0,08 |
| k6, k7 | Oktav-Anteil / Octave blend, Pulsbreite / Width | 0,40 … 0,90, 0,01; 0,20 … 0,50, 0,01 | ohne |
| k8, k9 | FM-Stärke / FM amount, FM-Abfall / FM decay | 1,0 … 4,0, 0,1; 3,0 … 12,0, 0,1 | ohne |
| k10 | Drive | 1,0 … 4,0, 0,1 | M3, 1 |
| k11 | Grundfilter / Base cutoff | 18 … 40, 1 | M1, 10 |
| k12 | Anschlag / Velocity | 0 … 18, 1 | ohne |
| k13, k14 | Filterhub / Env depth, Filterzeit / Env time | 12 … 48, 1; 5,0 … 20,0, 0,1 | k13: M4, 12 |

Shaper mit `oversample` 2. Unison 2 … 4, Verstimmung 10 … 30 Cent, Breite 0,50 … 1,00, Resonanz 0,10 … 0,60. Stimmen: Poly.

### 19.2 Effekt-Klang (FX)

Aufstieg, Fall, Zap, Alarm oder Treppe. **Er endet von selbst,** auch wenn Du die Taste hältst: Jede Amp-Formel ist nach `{k3}` Sekunden (höchstens 4) bei null. Hier gibt es keine Tonart, die Tonhöhe gleitet frei.

| Rolle | Variante (Gewicht) | Formel |
| --- | --- | --- |
| Pitch | Aufstieg (1) | `{k1} * clamp(t / {k3}, 0, 1)^2` |
| Pitch | Fall (1) | `{k1} * (1 - clamp(t / {k3}, 0, 1))^2` |
| Pitch | Zap (1) | `{k1} * exp(-t * {k2})` |
| Pitch | Alarm (1) | `{k1} * sin(tau * {k4} * t)` |
| Pitch | Treppe (1) | `{k1} * floor(clamp(t / {k3}, 0, 1) * {k5}) / {k5}` |
| Amp | Anschwellen (2) | `0.6 * min(t * 200, 1) * (0.15 + 0.85 * clamp(t / {k3}, 0, 1)) * clamp(({k3} - t) * 8, 0, 1) * REL(12)` |
| Amp | Ausklingen (2) | `0.6 * min(t * 500, 1) * exp(-t * 3 / {k3}) * clamp(({k3} - t) * 4, 0, 1) * REL(12)` |
| Amp | Pulsen (1) | `0.6 * min(t * 200, 1) * (0.55 + 0.45 * sin(tau * {k6} * t)) * clamp(({k3} - t) * 4, 0, 1) * REL(12)` |
| Osc | Sinus (1) | `0.7 * sin(tau * ph) + 0.3 * sin(3 * tau * ph)` |
| Osc | Säge (2) | `0.6 * saw(ph) + 0.3 * saw(ph * 2)` |
| Osc | Puls (1) | `0.6 * sqr(ph, {k7})` |
| Osc | Metall (2) | `sin(tau * ph + {k8} * sin(tau * {k9} * t))` |
| Osc | Ring (1) | `sin(tau * ph) * sin(tau * {k10} * t)` |
| Shaper | weich (2) | `tanh({k11} * x) / tanh({k11})` |
| Shaper | Faltung (1) | `sin({k11} * x)` |
| Shaper | keiner (1) | ohne Slot |
| Filter | Öffnen (2) | `{k12} + {k13} * clamp(t / {k3}, 0, 1)` |
| Filter | Schließen (2) | `{k12} + {k13} * (1 - clamp(t / {k3}, 0, 1))` |
| Filter | Wabern (1) | `{k12} + {k13} * (0.5 + 0.5 * sin(tau * {k14} * t))` |

| Regler | Name de / en | Bereich, Schritt | Macro, Spanne |
| --- | --- | --- | --- |
| k1 | Hub / Range | 12 … 48, 1 (Halbtöne) | M4, 12 |
| k2 | Tempo / Speed | 4,0 … 20,0, 0,1 | ohne |
| k3 | Dauer / Duration | 1,0 … 4,0, 0,1 s | M2, 1 |
| k4, k5 | Wackeltempo / Wobble rate, Stufen / Steps | 1,0 … 12,0, 0,1; 4 … 16, 1 | ohne |
| k6, k7 | Puls-Tempo / Pulse rate, Pulsbreite / Width | 2,0 … 16,0, 0,1; 0,20 … 0,50, 0,01 | ohne |
| k8, k9, k10 | FM-Stärke / FM amount, FM-Tempo / FM rate, Ring-Tempo / Ring rate | 1,0 … 6,0, 0,1; 30 … 600, 1; 30 … 400, 1 | ohne |
| k11 | Drive | 1,0 … 4,0, 0,1 | M3, 1 |
| k12 | Grundfilter / Base cutoff | 18 … 42, 1 | M1, 10 |
| k13, k14 | Filterhub / Env depth, Wellentempo / Sweep rate | 24 … 60, 1; 0,5 … 8,0, 0,1 | ohne |

Shaper mit `oversample` 2. Unison 1 … 3, Verstimmung 5 … 30 Cent, Breite 0,30 … 1,00, Resonanz 0,10 … 0,70. Stimmen: Poly.

### 19.3 Sicherheitsnetz für die neuen Typen

Prüfungen und Grenzen wie in Abschnitt 8.2. Die Probe-Noten:

| Typ | Noten |
| --- | --- |
| Stab | fünf Dreiklang-Schläge in 3,5 s (C-Moll, einmal B-Dur), der letzte 0,75 s lang |
| Effekt-Klang | **eine** Taste C3, 6 s gehalten |

Eine Regel ist neu: Beim **Effekt-Klang** prüft Nummer 9 schon **ab Sekunde 4,5, während die Taste noch gehalten ist**: keine Spitze über −60 dBFS (Ablehnung „klingt nicht aus“). **Warum:** So kann auch ein gesperrter oder mutierter Teil keinen Effekt erzeugen, der nie aufhört.

### 19.4 Hörsätze

| Typ | Hör darauf |
| --- | --- |
| Stab | Ist das ein kurzer, klarer Schlag, den Du als Akkord-Stich in einen Track setzen würdest? |
| Effekt-Klang | Würdest Du das als Übergang oder Akzent benutzen, und endet es sauber? |

### 19.5 Entschieden (Maxx, 24.12.2026)

| Nr. | Frage | Entschieden |
| --- | --- | --- |
| T1 | Soll der Stab auch mit nur einer Taste als Akkord klingen? | Nein, den Akkord spielst Du. Sonst verlässt er die Tonart |
| T2 | Passt Mono für die Melodie? | Entfällt, die Melodie ist gestrichen |
| T3 | Reichen höchstens 4 s für Effekte? | Ja |
