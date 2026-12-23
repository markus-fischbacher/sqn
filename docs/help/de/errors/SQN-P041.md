<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P041: Nur bei schneller Rechenrate

**Meldung:** 'noise' geht nur in Osc- und Shaper-Slots. Nimm hier 'randstep'

## Was ist passiert

`noise()`, `pink()` und die bandbegrenzten Wellen `blsaw`, `blsqr` und `bltri` sind Klangsignale: Sie brauchen die schnelle Rechenrate der Osc- und Shaper-Slots. Pitch, Amp, Filter, Gate, Note-Index und die Steuerformel eines Morph-Knotens rechnen langsam (rund 1500 Werte pro Sekunde). Dort würde das Rauschen von der Samplerate abhängen, und eine bandbegrenzte Welle als LFO bringt nichts.

## Wo

Der Name ist in der Formel markiert.

## Was tun

Statt `noise()` und `pink()` nimm `randstep(rate)`: Zufallsstufen, `rate` neue Werte pro Sekunde, zum Beispiel `randstep(8)`. Statt `blsaw`, `blsqr` und `bltri` nimm `saw`, `sqr` und `tri`. Oder lege die Formel in einen Osc-Slot und lies ihn mit `s1`.

## Beispiel

```
noise()
```

[Alle Fehler](index.md)
