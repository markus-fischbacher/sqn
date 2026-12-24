<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# frac: Funktion

Nachkommaanteil: x minus floor(x), immer von 0 bis 1.

- **Schreibweise:** `frac(x)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie x
- **Wertebereich:** 0 bis kleiner als 1

## Wozu

`frac(2.25)` ist 0.25 und `frac(-0.25)` ist 0.75. Mit `frac(t * 2.0)` baust Du einen Zähler, der zweimal pro Sekunde von 0 bis 1 läuft.

## Beispiel (in einem Amp-Slot)

```
1.0 - frac(t * 2.0)
```

## Siehe auch

- [floor](floor.md)
- [mod](mod.md)

[Alle Einträge](index.md)
