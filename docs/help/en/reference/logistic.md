<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# logistic: Stateful operator

Chaotic step sequence (logistic map): r sets how wild it is.

- **Syntax:** `logistic(r, rate)`
- **Group:** Noise and chaos
- **Roles:** all roles
- **Unit:** r without unit, rate in steps per second
- **Value range:** -1 to 1

## What for

Every value comes from the one before: `x = r * x * (1 - x)`. `r` is limited to 3.57 to 4. At some values, for example 3.83, the chaos turns into a repeating pattern. The hard steps sound rough, `smooth` makes them softer. `rate` goes up to 48000, in slow roles up to 1000.

## Example (in an Pitch slot)

```
12.0 * logistic(3.8, 8.0)
```

## See also

- [randstep](randstep.md)
- [lorenz](lorenz.md)
- [smooth](smooth.md)

[All entries](index.md)
