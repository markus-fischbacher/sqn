<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# log2: Funktion

Logarithmus zur Basis 2: zählt Oktaven.

- **Schreibweise:** `log2(x)`
- **Gruppe:** Potenz und Logarithmus
- **Rollen:** alle Rollen
- **Einheit:** Oktaven
- **Wertebereich:** endliche Zahl

## Wozu

`log2(f / 440.0)` ist der Abstand von A4 in Oktaven, mal 12 sind es Halbtöne. Die Umkehrung von `exp2`.

## Beispiel (in einem Pitch-Slot)

```
12.0 * log2(freq / 440.0)
```

## Siehe auch

- [exp2](exp2.md)
- [log](log.md)
- [ftom](ftom.md)

[Alle Einträge](index.md)
