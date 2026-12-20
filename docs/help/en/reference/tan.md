<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# tan: Function

Tangent, x in radians: sine divided by cosine.

- **Syntax:** `tan(x)`
- **Group:** Trigonometry in radians
- **Roles:** all roles
- **Unit:** x in radians
- **Value range:** finite number, very large near pi/2

## What for

Becomes very large near pi/2 but stays finite (division rule). You rarely need it for sounds, more to bend a curve.

## Example (in an Osc slot)

```
arctan(tan(tau * ph * 0.5))
```

## See also

- [sin](sin.md)
- [cos](cos.md)
- [arctan](arctan.md)

[All entries](index.md)
