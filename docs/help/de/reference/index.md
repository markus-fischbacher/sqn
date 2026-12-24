<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# Referenz der Formelsprache

Alle Funktionen, Operatoren mit Zustand, Eingänge und Konstanten, die Du in einer Formel schreiben kannst. Jede Seite sagt, wozu der Eintrag gut ist, in welchen Rollen er gilt und zeigt eine Beispielformel.

[Was der Wert einer Slot-Formel bedeutet](roles.md)

## Grundrechnung

| Name | Kurz |
|---|---|
| [abs](abs.md) | Betrag: macht negative Zahlen positiv. |
| [sign](sign.md) | Vorzeichen: −1, 0 oder 1. |
| [min](min.md) | Der kleinere von zwei Werten. |
| [max](max.md) | Der größere von zwei Werten. |
| [clamp](clamp.md) | Klemmt x auf den Bereich von lo bis hi. |
| [floor](floor.md) | Rundet auf die nächste ganze Zahl nach unten. |
| [ceil](ceil.md) | Rundet auf die nächste ganze Zahl nach oben. |
| [round](round.md) | Rundet auf die nächste ganze Zahl, halbe Werte von null weg. |
| [frac](frac.md) | Nachkommaanteil: x minus floor(x), immer von 0 bis 1. |
| [mod](mod.md) | Rest der Division: x − y·floor(x/y), auch für negative x von 0 bis y. |
| [select](select.md) | Wählt a, wenn c mindestens 0.5 ist, sonst b. |

## Potenz und Logarithmus

| Name | Kurz |
|---|---|
| [pow](pow.md) | Potenz: x hoch y. Der Operator `^` macht dasselbe. |
| [exp](exp.md) | e hoch x. Das Argument wird auf −87 bis 88 begrenzt. |
| [exp2](exp2.md) | 2 hoch x. |
| [log](log.md) | Natürlicher Logarithmus. Das Argument ist mindestens 1e-30. |
| [log2](log2.md) | Logarithmus zur Basis 2: zählt Oktaven. |
| [sqrt](sqrt.md) | Quadratwurzel. Negative Werte zählen als 0. |

## Trigonometrie in Umdrehungen

| Name | Kurz |
|---|---|
| [sin1](sin1.md) | Sinus, x in Umdrehungen: eine Umdrehung ist eine ganze Schwingung. |
| [cos1](cos1.md) | Kosinus, x in Umdrehungen: wie `sin1`, eine Viertelumdrehung früher. |

## Trigonometrie in Radiant

| Name | Kurz |
|---|---|
| [sin](sin.md) | Sinus, x in Radiant: eine Schwingung dauert 2π (tau). |
| [cos](cos.md) | Kosinus, x in Radiant. |
| [tan](tan.md) | Tangens, x in Radiant: Sinus geteilt durch Kosinus. |
| [arcsin](arcsin.md) | Umkehrung des Sinus. Das Argument wird auf −1 bis 1 geklemmt. |
| [arccos](arccos.md) | Umkehrung des Kosinus. Das Argument wird auf −1 bis 1 geklemmt. |
| [arctan](arctan.md) | Umkehrung des Tangens: drückt jede Zahl weich in einen engen Bereich. |
| [tanh](tanh.md) | Weiche Sättigung: drückt große Werte sanft auf ±1. |

## Wellen in Umdrehungen

| Name | Kurz |
|---|---|
| [tri](tri.md) | Dreieckwelle: 0 bei 0, +1 bei 0.25, −1 bei 0.75. |
| [saw](saw.md) | Sägezahn: 0 bei 0, steigt bis kurz vor 0.5 auf +1, springt auf −1. |
| [sqr](sqr.md) | Rechteck: +1 solange frac(x) kleiner als die Breite ist, sonst −1. |
| [wrapdist](wrapdist.md) | Kreisabstand von x zu c, immer von −0.5 bis 0.5. |
| [blsaw](blsaw.md) | Sägezahn ohne Aliasing: wie saw, aber nur mit den Obertönen, die Platz haben. |
| [blsqr](blsqr.md) | Rechteck und Puls ohne Aliasing, breite (0 bis 1) ist der Anteil oben. |
| [bltri](bltri.md) | Dreieck ohne Aliasing, weich und hohl. |

## Kurven

| Name | Kurz |
|---|---|
| [smoothstep](smoothstep.md) | Weicher Übergang von 0 bei x = a zu 1 bei x = b. |
| [gauss](gauss.md) | Glockenkurve: 1 bei d = 0, fällt mit der Breite nach beiden Seiten ab. |

## Musik

| Name | Kurz |
|---|---|
| [mtof](mtof.md) | Notennummer zu Frequenz in Hz (69 ist A4). |
| [ftom](ftom.md) | Frequenz in Hz zu Notennummer (69 ist A4). |
| [db](db.md) | Dezibel zu linearem Faktor: db(−6) ist etwa 0.5. |

## Operatoren mit Zustand

| Name | Kurz |
|---|---|
| [integ](integ.md) | Integrator: summiert x über die Zeit, beginnt bei jeder Note bei 0. |
| [delay](delay.md) | Verzögerung: der Wert von x vor sek Sekunden. |
| [smooth](smooth.md) | Glättet x mit der Zeitkonstante sek (Tiefpass erster Ordnung). |
| [hold](hold.md) | Sample-and-Hold: übernimmt x, wenn trig durch 0.5 steigt, und hält es. |
| [phasor](phasor.md) | Eigene Phase, die f-mal pro Sekunde von 0 bis 1 läuft, unabhängig von der Note. |

## Zufall und Chaos

| Name | Kurz |
|---|---|
| [noise](noise.md) | Weißes Rauschen: alle Tonhöhen gleich stark. |
| [pink](pink.md) | Rosa Rauschen: zu hohen Tönen leiser, weicher als weißes. |
| [randstep](randstep.md) | Zufallsstufen: rate neue Zufallswerte pro Sekunde, dazwischen gehalten. |
| [logistic](logistic.md) | Chaotische Stufenfolge (logistische Abbildung): r bestimmt, wie wild sie ist. |
| [lorenz](lorenz.md) | Chaotische, weiche Schwingung (Lorenz-System), etwa freq Schwingungen pro Sekunde. |

## Eingänge: Zeit und Takt

| Name | Kurz |
|---|---|
| [t](t.md) | Zeit seit dem Start der Note in Sekunden. |
| [t_off](t_off.md) | Zeit seit dem Loslassen der Taste, 0 solange sie gehalten wird. |
| [gate](gate.md) | 1 solange die Taste gehalten wird, sonst 0. |
| [beat](beat.md) | Position im Song in Beats. Bei gestopptem Transport zählt ein interner Zähler. |
| [beat_frac](beat_frac.md) | Nachkommaanteil von beat: wo Du innerhalb des aktuellen Beats bist. |
| [bar](bar.md) | Position im Takt in Beats, von 0 bis zur Taktlänge (Standard 4). |

## Eingänge: Note

| Name | Kurz |
|---|---|
| [note](note.md) | Die gespielte Note als Notennummer (69 ist A4). |
| [freq](freq.md) | Grundfrequenz der Note in Hz, einschließlich Pitch-Bend. |
| [vel](vel.md) | Anschlagstärke der Note, von 0 bis 1. |

## Eingänge: Signale

| Name | Kurz |
|---|---|
| [sr](sr.md) | Samplerate des Slots nach dem Oversampling, in Hz. |
| [ph](ph.md) | Phase des Oszillators in Umdrehungen von 0 bis 1, nur in Osc-Slots. |
| [x](x.md) | Eingangssignal eines Shapers: Ausgang des nächsten Osc- oder Shaper-Slots darunter. |

## Eingänge: Regler, Macros, Slots

| Name | Kurz |
|---|---|
| [k1–k64](k.md) | Einer der 64 Regler k1 bis k64, die Du automatisieren kannst. |
| [m1–m8](m.md) | Eines der 8 Macros m1 bis m8, von 0 bis 1. |
| [s1–s8](s.md) | Ausgang eines Slots mit kleinerer Nummer, zum Beispiel `s1`. |
| [morph1–morph4](morph.md) | Ausgang eines Morph-Blocks: Überblendung zweier Slots, zum Beispiel `morph1`. |
| [xy](xy.md) | Ausgang des XY-Pads: Mischung seiner vier Ecken. |
| [xy_x](xy_x.md) | Waagrechte Position des XY-Pads, 0 links bis 1 rechts. |
| [xy_y](xy_y.md) | Senkrechte Position des XY-Pads, 0 unten bis 1 oben. |
| [modwheel](modwheel.md) | Modulationsrad (MIDI CC 1), 0 unten bis 1 oben, für alle Stimmen gleich. |

## Konstanten

| Name | Kurz |
|---|---|
| [pi](pi.md) | Die Kreiszahl π, etwa 3.14159. |
| [tau](tau.md) | Eine volle Umdrehung im Bogenmaß: 2π, etwa 6.28319. |
| [phi](phi.md) | Der goldene Schnitt φ, etwa 1.61803. |
| [e](e.md) | Die eulersche Zahl e, etwa 2.71828. |

Neu hier? [Erste Schritte](../guide/erste-schritte.md). Den Weg des Klangs von der Taste bis zum Ausgang erklärt die Seite [Signalfluss](../guide/signalfluss.md). Wörter erklärt das [Glossar](../guide/glossar.md), die Bedienung die Seite [Tasten und Maus](../guide/bedienung.md).
