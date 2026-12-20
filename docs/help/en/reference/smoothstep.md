<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# smoothstep: Function

Smooth transition from 0 at x = a to 1 at x = b.

- **Syntax:** `smoothstep(a, b, x)`
- **Group:** Curves
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

An S-shaped curve with no corner at either end, ideal for fades. With a equal to b you get a hard step, with b below a the falling curve.

## Example (in an Amp slot)

```
smoothstep(0.0, 0.05, t)
```

## See also

- [clamp](clamp.md)
- [gauss](gauss.md)

[All entries](index.md)
