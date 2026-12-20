<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# arctan: Function

Inverse of the tangent: squeezes any number softly into a narrow range.

- **Syntax:** `arctan(x)`
- **Group:** Trigonometry in radians
- **Roles:** all roles
- **Unit:** radians
- **Value range:** -pi/2 to pi/2

## What for

A softer alternative to `tanh` for distortion: large values approach +/- pi/2 without cutting off hard.

## Example (in an Shaper slot)

```
arctan(x * 4.0) / (pi / 2.0)
```

## See also

- [tanh](tanh.md)
- [tan](tan.md)

[All entries](index.md)
