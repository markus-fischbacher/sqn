<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# m1–m8: Eingang

Eines der 8 Macros m1 bis m8, von 0 bis 1.

- **Schreibweise:** `m1 … m8`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Ein Macro ist ein Regler, den du in beliebig vielen Formeln als Quelle nutzen kannst, so steuert ein einziger Griff mehrere Stellen im Klang.

## Beispiel (in einem Amp-Slot)

```
exp(-t * (1.0 + m1 * 10.0))
```

## Siehe auch

- [k1–k64](k.md)
- [s1–s8](s.md)

[Alle Einträge](index.md)
