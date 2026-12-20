<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# arcsin: Function

Inverse of the sine. The argument is clamped to -1 to 1.

- **Syntax:** `arcsin(x)`
- **Group:** Trigonometry in radians
- **Roles:** all roles
- **Unit:** radians
- **Value range:** -pi/2 to pi/2

## What for

This turns a sine into a triangle wave: `arcsin(sin1(ph)) / (pi / 2.0)`. Clamping prevents invalid values caused by rounding.

## Example (in an Osc slot)

```
arcsin(sin1(ph)) / (pi / 2.0)
```

## See also

- [arccos](arccos.md)
- [sin](sin.md)
- [tri](tri.md)

[All entries](index.md)
