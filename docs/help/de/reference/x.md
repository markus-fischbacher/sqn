<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# x: Eingang

Eingangssignal eines Shapers: Ausgang des nächsten Osc- oder Shaper-Slots darunter.

- **Schreibweise:** `x`
- **Gruppe:** Eingänge: Signale
- **Rollen:** Shaper
- **Einheit:** −1 bis 1
- **Wertebereich:** −1 bis 1

## Wozu

Ein Shaper formt, was davor erklingt: `tanh(x * 3.0)` verzerrt es. Ist kein Osc- oder Shaper-Slot darunter, ist `x` gleich 0. Nur in Shaper-Slots erlaubt.

## Beispiel (in einem Shaper-Slot)

```
tanh(x * 3.0)
```

## Siehe auch

- [tanh](tanh.md)
- [clamp](clamp.md)

[Alle Einträge](index.md)
