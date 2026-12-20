<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# xy_x: Eingang

Waagrechte Position des XY-Pads, 0 links bis 1 rechts.

- **Schreibweise:** `xy_x`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Der Host-Parameter `xy_x`, geglättet über 10 ms. Jede Formel darf ihn lesen, auch ohne dass das Pad Ecken hat, und auch ein Note-Index-Slot.

## Beispiel (in einem Amp-Slot)

```
xy_x * 0.5
```

## Siehe auch

- [xy_y](xy_y.md)
- [xy](xy.md)
- [m1–m8](m.md)

[Alle Einträge](index.md)
