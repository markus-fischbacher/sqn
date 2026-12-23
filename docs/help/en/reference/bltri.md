<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# bltri: Stateful operator

Triangle without aliasing, soft and hollow.

- **Syntax:** `bltri(ph)`
- **Group:** Waves in turns
- **Roles:** Osc, Shaper
- **Unit:** ph in turns (0 to 1 is one cycle)
- **Value range:** -1 to 1

## What for

A direct replacement for `tri(ph)`. The triangle has only odd harmonics that fade quickly, so `tri` aliases little already. On high notes `bltri` is cleaner. Only in Osc and Shaper slots.

## Example (in an Osc slot)

```
bltri(ph)
```

## See also

- [tri](tri.md)
- [blsaw](blsaw.md)
- [blsqr](blsqr.md)

[All entries](index.md)
