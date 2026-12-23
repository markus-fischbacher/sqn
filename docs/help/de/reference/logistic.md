<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# logistic: Operator mit Zustand

Chaotische Stufenfolge (logistische Abbildung): r bestimmt, wie wild sie ist.

- **Schreibweise:** `logistic(r, rate)`
- **Gruppe:** Zufall und Chaos
- **Rollen:** alle Rollen
- **Einheit:** r ohne Einheit, rate in Schritten pro Sekunde
- **Wertebereich:** −1 bis 1

## Wozu

Jeder Wert entsteht aus dem letzten: `x = r * x * (1 - x)`. `r` wird auf 3.57 bis 4 begrenzt. Bei manchen Werten, zum Beispiel 3.83, wird aus dem Chaos ein wiederholtes Muster. Die harten Stufen klingen rau, weicher wird es mit `smooth`. `rate` geht bis 48 000, in langsamen Rollen bis 1000.

## Beispiel (in einem Pitch-Slot)

```
12.0 * logistic(3.8, 8.0)
```

## Siehe auch

- [randstep](randstep.md)
- [lorenz](lorenz.md)
- [smooth](smooth.md)

[Alle Einträge](index.md)
