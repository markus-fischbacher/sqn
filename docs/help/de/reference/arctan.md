<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# arctan: Funktion

Umkehrung des Tangens: drückt jede Zahl weich in einen engen Bereich.

- **Schreibweise:** `arctan(x)`
- **Gruppe:** Trigonometrie in Radiant
- **Rollen:** alle Rollen
- **Einheit:** Radiant
- **Wertebereich:** −π/2 bis π/2

## Wozu

Eine weichere Alternative zu `tanh` zum Verzerren: Große Werte nähern sich ±π/2, ohne hart abzuschneiden.

## Beispiel (in einem Shaper-Slot)

```
arctan(x * 4.0) / (pi / 2.0)
```

## Siehe auch

- [tanh](tanh.md)
- [tan](tan.md)

[Alle Einträge](index.md)
