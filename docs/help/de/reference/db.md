<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# db: Funktion

Dezibel zu linearem Faktor: db(−6) ist etwa 0.5.

- **Schreibweise:** `db(x)`
- **Gruppe:** Musik
- **Rollen:** alle Rollen
- **Einheit:** x in dB, Ergebnis linear
- **Wertebereich:** größer als 0

## Wozu

Eine Amp-Formel liefert einen linearen Faktor von 0 bis 1. Mit `db(-12.0)` gibst Du den Pegel in Dezibel an, wie Du es vom Mischpult kennst.

## Beispiel (in einem Amp-Slot)

```
db(-12.0) * exp(-t * 4.0)
```

## Siehe auch

- [exp2](exp2.md)
- [pow](pow.md)

[Alle Einträge](index.md)
