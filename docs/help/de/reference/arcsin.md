<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# arcsin: Funktion

Umkehrung des Sinus. Das Argument wird auf −1 bis 1 geklemmt.

- **Schreibweise:** `arcsin(x)`
- **Gruppe:** Trigonometrie in Radiant
- **Rollen:** alle Rollen
- **Einheit:** Radiant
- **Wertebereich:** −π/2 bis π/2

## Wozu

Aus einem Sinus wird so eine Dreieckwelle: `arcsin(sin1(ph)) / (pi / 2.0)`. Das Klemmen verhindert ungültige Werte durch Rundung.

## Beispiel (in einem Osc-Slot)

```
arcsin(sin1(ph)) / (pi / 2.0)
```

## Siehe auch

- [arccos](arccos.md)
- [sin](sin.md)
- [tri](tri.md)

[Alle Einträge](index.md)
