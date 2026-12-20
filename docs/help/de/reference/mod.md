<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# mod: Funktion

Rest der Division: x − y·floor(x/y), auch für negative x von 0 bis y.

- **Schreibweise:** `mod(x, y)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie y
- **Wertebereich:** 0 bis kleiner als y

## Wozu

Wickelt eine Zahl in einen Bereich ein, zum Beispiel `mod(beat, 4.0)` zählt die Beats 0 bis 4 und beginnt dann von vorn. Der Operator `%` macht dasselbe.

## Beispiel (in einem Amp-Slot)

```
mod(beat, 4.0) / 4.0
```

## Siehe auch

- [frac](frac.md)
- [floor](floor.md)

[Alle Einträge](index.md)
