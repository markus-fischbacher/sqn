<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# floor: Funktion

Rundet auf die nächste ganze Zahl nach unten.

- **Schreibweise:** `floor(x)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie x
- **Wertebereich:** ganze Zahl

## Wozu

`floor(2.7)` ist 2, `floor(-0.2)` ist −1. Nützlich, um eine Zahl in Stufen zu zerlegen, zum Beispiel einen Notenwert in Halbtonschritte.

## Beispiel (in einem Pitch-Slot)

```
floor(note + 0.5) - note
```

## Siehe auch

- [ceil](ceil.md)
- [round](round.md)
- [frac](frac.md)

[Alle Einträge](index.md)
