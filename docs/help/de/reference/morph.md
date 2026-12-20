<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# morph1–morph4: Eingang

Ausgang eines Morph-Blocks: Überblendung zweier Slots, zum Beispiel `morph1`.

- **Schreibweise:** `morph1 … morph4`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Einheit:** Einheit der Rolle der beiden Eingänge
- **Wertebereich:** je nach Rolle

## Wozu

Ein Morph gehört zum Patch und blendet zwei Slots ineinander (oder stimmt ihre Regler ab). Seine Position (0 bis 1) ist der Host-Parameter `morph1` bis `morph4` oder eine Steuerformel. Wie bei `s1` bis `s8` darf Slot n ein Morph nur lesen, wenn alle seine Eingänge links von Slot n liegen (SQN-P037). Ein Note-Index-Slot liest keinen Morph (SQN-P035).

## Beispiel (in einem Osc-Slot)

```
morph1
```

## Siehe auch

- [s1–s8](s.md)
- [xy](xy.md)
- [xy_x](xy_x.md)

[Alle Einträge](index.md)
