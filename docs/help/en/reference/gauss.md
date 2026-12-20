<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# gauss: Function

Bell curve: 1 at d = 0, falls off to both sides with the width.

- **Syntax:** `gauss(d, breite)`
- **Group:** Curves
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

The width is the standard deviation: at d equal to the width the value is about 0.61. Good for soft pulses and formants.

## Example (in an Amp slot)

```
gauss(t - 0.1, 0.05)
```

## See also

- [wrapdist](wrapdist.md)
- [smoothstep](smoothstep.md)
- [exp](exp.md)

[All entries](index.md)
