<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# gauss: Funktion

Glockenkurve: 1 bei d = 0, fällt mit der Breite nach beiden Seiten ab.

- **Schreibweise:** `gauss(d, breite)`
- **Gruppe:** Kurven
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Die Breite ist die Standardabweichung: Bei d gleich Breite ist der Wert etwa 0.61. Gut für weiche Pulse und Formanten.

## Beispiel (in einem Amp-Slot)

```
gauss(t - 0.1, 0.05)
```

## Siehe auch

- [wrapdist](wrapdist.md)
- [smoothstep](smoothstep.md)
- [exp](exp.md)

[Alle Einträge](index.md)
