<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# xy_y: Eingang

Senkrechte Position des XY-Pads, 0 unten bis 1 oben.

- **Schreibweise:** `xy_y`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Der Host-Parameter `xy_y`, geglättet über 10 ms. Jede Formel darf ihn lesen, auch ohne dass das Pad Ecken hat, und auch ein Note-Index-Slot.

## Beispiel (in einem Amp-Slot)

```
xy_y * 0.5
```

## Siehe auch

- [xy_x](xy_x.md)
- [xy](xy.md)
- [m1–m8](m.md)

[Alle Einträge](index.md)
