<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# log2: Function

Base-2 logarithm: counts octaves.

- **Syntax:** `log2(x)`
- **Group:** Power and logarithm
- **Roles:** all roles
- **Unit:** octaves
- **Value range:** finite number

## What for

`log2(f / 440.0)` is the distance from A4 in octaves, times 12 it is semitones. The inverse of `exp2`.

## Example (in an Pitch slot)

```
12.0 * log2(freq / 440.0)
```

## See also

- [exp2](exp2.md)
- [log](log.md)
- [ftom](ftom.md)

[All entries](index.md)
