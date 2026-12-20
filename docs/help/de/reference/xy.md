<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# xy: Eingang

Ausgang des XY-Pads: Mischung seiner vier Ecken.

- **Schreibweise:** `xy`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Einheit:** Einheit der Rolle der vier Ecken
- **Wertebereich:** je nach Rolle

## Wozu

Das XY-Pad mischt vier Slots (A oben links, B oben rechts, C unten links, D unten rechts) nach der Position `xy_x`, `xy_y`. Es gibt nur ein Pad. Die Vorwärtsregel gilt wie bei `morph1`. Das Pad ohne Ecken liefert nur die Position.

## Beispiel (in einem Osc-Slot)

```
xy
```

## Siehe auch

- [xy_x](xy_x.md)
- [xy_y](xy_y.md)
- [morph1–morph4](morph.md)

[Alle Einträge](index.md)
