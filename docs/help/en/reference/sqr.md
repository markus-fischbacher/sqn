<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# sqr: Function

Square: +1 while frac(x) is below the width, otherwise -1.

- **Syntax:** `sqr(x, breite)`
- **Group:** Waves in turns
- **Roles:** all roles
- **Unit:** x in turns, width 0 to 1
- **Value range:** -1 or 1

## What for

A width of 0.5 gives an even square, smaller values sound thinner and more nasal (pulse wave). The width is limited to 0 to 1. Not band-limited, high notes can cause aliasing.

## Example (in an Osc slot)

```
sqr(ph, 0.25)
```

## See also

- [saw](saw.md)
- [tri](tri.md)
- [frac](frac.md)

[All entries](index.md)
