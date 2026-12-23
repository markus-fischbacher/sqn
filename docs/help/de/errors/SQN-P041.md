<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P041: Nur bei schneller Rechenrate

**Meldung:** 'noise' geht nur in Osc- und Shaper-Slots. Nimm hier 'randstep'

## Was ist passiert

`noise()` und `pink()` sind Klangsignale: Sie brauchen die schnelle Rechenrate der Osc- und Shaper-Slots. Pitch, Amp, Filter, Gate, Note-Index und die Steuerformel eines Morph-Knotens rechnen langsam (rund 1500 Werte pro Sekunde). Dort würde das Rauschen von der Samplerate abhängen.

## Wo

Der Name ist in der Formel markiert.

## Was tun

Nimm `randstep(rate)`: Zufallsstufen, `rate` neue Werte pro Sekunde, zum Beispiel `randstep(8)`. Oder lege das Rauschen in einen Osc-Slot und lies ihn mit `s1`.

## Beispiel

```
noise()
```

[Alle Fehler](index.md)
