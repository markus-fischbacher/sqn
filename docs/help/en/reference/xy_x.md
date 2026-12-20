<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# xy_x: Input

Horizontal position of the XY pad, 0 left to 1 right.

- **Syntax:** `xy_x`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

The host parameter `xy_x`, smoothed over 10 ms. Any formula may read it, even if the pad has no corners, and so may a Note-Index slot.

## Example (in an Amp slot)

```
xy_x * 0.5
```

## See also

- [xy_y](xy_y.md)
- [xy](xy.md)
- [m1–m8](m.md)

[All entries](index.md)
