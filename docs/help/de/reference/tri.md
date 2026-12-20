<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# tri: Funktion

Dreieckwelle: 0 bei 0, +1 bei 0.25, −1 bei 0.75.

- **Schreibweise:** `tri(x)`
- **Gruppe:** Wellen in Umdrehungen
- **Rollen:** alle Rollen
- **Einheit:** x in Umdrehungen
- **Wertebereich:** −1 bis 1

## Wozu

Hat dieselbe Phasenlage wie `sin1`, klingt aber heller. Die Welle ist nicht bandbegrenzt und kann bei hohen Tönen Störtöne (Aliasing) erzeugen.

## Beispiel (in einem Osc-Slot)

```
tri(ph)
```

## Siehe auch

- [saw](saw.md)
- [sqr](sqr.md)
- [sin1](sin1.md)

[Alle Einträge](index.md)
