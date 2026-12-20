<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# sign: Function

Sign: -1, 0 or 1.

- **Syntax:** `sign(x)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** -1, 0 or 1

## What for

Tells whether a number is negative, zero or positive. `sign(0)` is 0. You can use it to turn a wave into a hard square.

## Example (in an Osc slot)

```
sign(sin1(ph))
```

## See also

- [abs](abs.md)
- [select](select.md)

[All entries](index.md)
