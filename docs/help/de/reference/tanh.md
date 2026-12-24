<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# tanh: Funktion

Weiche Sättigung: drückt große Werte sanft auf ±1.

- **Schreibweise:** `tanh(x)`
- **Gruppe:** Trigonometrie in Radiant
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** −1 bis 1

## Wozu

Der Standard für Verzerrung. Je stärker Du x vorher verstärkst, desto mehr wird die Welle zum Rechteck. In Shaper-Slots rechnet SQN zusätzlich gegen Aliasing (ADAA), wenn Du den Schalter eingeschaltet hast.

## Beispiel (in einem Shaper-Slot)

```
tanh(x * 3.0)
```

## Siehe auch

- [clamp](clamp.md)
- [arctan](arctan.md)

[Alle Einträge](index.md)
