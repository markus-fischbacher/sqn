<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# clamp: Funktion

Klemmt x auf den Bereich von lo bis hi.

- **Schreibweise:** `clamp(x, lo, hi)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie x
- **Wertebereich:** von lo bis hi

## Wozu

Hält einen Wert in einem Bereich: Was kleiner als `lo` ist, wird `lo`, was größer als `hi` ist, wird `hi`. In Shaper-Slots rechnet SQN zusätzlich gegen Aliasing (ADAA), wenn Du den Schalter eingeschaltet hast. So bekommst Du hartes Abschneiden (Clipping) mit weniger Störtönen.

## Beispiel (in einem Shaper-Slot)

```
clamp(x * 3.0, -0.5, 0.5)
```

## Siehe auch

- [min](min.md)
- [max](max.md)
- [tanh](tanh.md)

[Alle Einträge](index.md)
