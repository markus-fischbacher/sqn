<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# xy_y: Input

Vertical position of the XY pad, 0 bottom to 1 top.

- **Syntax:** `xy_y`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

The host parameter `xy_y`, smoothed over 10 ms. Any formula may read it, even if the pad has no corners, and so may a Note-Index slot.

## Example (in an Amp slot)

```
xy_y * 0.5
```

## See also

- [xy_x](xy_x.md)
- [xy](xy.md)
- [m1–m8](m.md)

[All entries](index.md)
