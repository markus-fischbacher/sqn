<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# pink: Operator mit Zustand

Rosa Rauschen: zu hohen Tönen leiser, weicher als weißes.

- **Schreibweise:** `pink()`
- **Gruppe:** Zufall und Chaos
- **Rollen:** Osc, Shaper
- **Einheit:** Pegel
- **Wertebereich:** −1 bis 1, deutlich leiser als noise()

## Wozu

Klingt in jeder Oktave gleich laut, wie Wind oder ein Wasserfall. Es ist rund 10 dB leiser als `noise()`; lauter machst Du es mit einem Faktor in der Formel. Seeds wie bei `noise()`.

## Beispiel (in einem Osc-Slot)

```
2.0 * pink()
```

## Siehe auch

- [noise](noise.md)
- [randstep](randstep.md)

[Alle Einträge](index.md)
