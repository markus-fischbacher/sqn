<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# wrapdist: Funktion

Kreisabstand von x zu c, immer von −0.5 bis 0.5.

- **Schreibweise:** `wrapdist(x, c)`
- **Gruppe:** Wellen in Umdrehungen
- **Rollen:** alle Rollen
- **Einheit:** Umdrehungen
- **Wertebereich:** −0.5 bis 0.5

## Wozu

Misst, wie weit zwei Phasen auseinander liegen, ohne dass der Sprung von 1 auf 0 stört. Zusammen mit `gauss` baust Du daraus einen Puls an einer bestimmten Stelle der Schwingung.

## Beispiel (in einem Osc-Slot)

```
gauss(wrapdist(ph, 0.25), 0.05)
```

## Siehe auch

- [gauss](gauss.md)
- [frac](frac.md)

[Alle Einträge](index.md)
