<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# wrapdist: Function

Wrapped distance from x to c, always from -0.5 to 0.5.

- **Syntax:** `wrapdist(x, c)`
- **Group:** Waves in turns
- **Roles:** all roles
- **Unit:** turns
- **Value range:** -0.5 to 0.5

## What for

Measures how far apart two phases are without the jump from 1 to 0 getting in the way. Together with `gauss` you get a pulse at a chosen point of the cycle.

## Example (in an Osc slot)

```
gauss(wrapdist(ph, 0.25), 0.05)
```

## See also

- [gauss](gauss.md)
- [frac](frac.md)

[All entries](index.md)
