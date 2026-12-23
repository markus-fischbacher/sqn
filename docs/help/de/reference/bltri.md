<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# bltri: Operator mit Zustand

Dreieck ohne Aliasing, weich und hohl.

- **Schreibweise:** `bltri(ph)`
- **Gruppe:** Wellen in Umdrehungen
- **Rollen:** Osc, Shaper
- **Einheit:** ph in Umdrehungen (0 bis 1 ist eine Schwingung)
- **Wertebereich:** −1 bis 1

## Wozu

Ersetzt `tri(ph)` direkt. Das Dreieck hat nur ungerade Obertöne, die schnell leiser werden, deshalb aliast schon `tri` wenig. Bei hohen Tönen ist `bltri` sauberer. Nur in Osc- und Shaper-Slots.

## Beispiel (in einem Osc-Slot)

```
bltri(ph)
```

## Siehe auch

- [tri](tri.md)
- [blsaw](blsaw.md)
- [blsqr](blsqr.md)

[Alle Einträge](index.md)
