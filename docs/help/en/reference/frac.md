<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# frac: Function

Fractional part: x minus floor(x), always from 0 to 1.

- **Syntax:** `frac(x)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as x
- **Value range:** 0 up to less than 1

## What for

`frac(2.25)` is 0.25 and `frac(-0.25)` is 0.75. With `frac(t * 2.0)` you build a counter that runs from 0 to 1 twice per second.

## Example (in an Amp slot)

```
1.0 - frac(t * 2.0)
```

## See also

- [floor](floor.md)
- [mod](mod.md)

[All entries](index.md)
