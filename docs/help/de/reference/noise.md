<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# noise: Operator mit Zustand

Weißes Rauschen: alle Tonhöhen gleich stark.

- **Schreibweise:** `noise()`
- **Gruppe:** Zufall und Chaos
- **Rollen:** Osc, Shaper
- **Einheit:** Pegel
- **Wertebereich:** −1 bis knapp unter 1

## Wozu

Für Hi-Hats, Snares, Atem und den Klick einer Kick. Dieselbe Taste rauscht bei jedem Anschlag genau gleich, andere Tasten, Slots und Unison-Stimmen rauschen anders. Willst Du dasselbe Rauschen zweimal verwenden, lege es in einen Slot und lies `s1`. In langsamen Rollen nimmst Du `randstep`.

## Beispiel (in einem Osc-Slot)

```
0.5 * noise()
```

## Siehe auch

- [pink](pink.md)
- [randstep](randstep.md)
- [phasor](phasor.md)

[Alle Einträge](index.md)
