<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# pow: Function

Power: x to the power y. The operator `^` does the same.

- **Syntax:** `pow(x, y)`
- **Group:** Power and logarithm
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** always a finite number

## What for

With a whole-number exponent the sign of the base stays: `(-2)^3` is -8. With any other exponent the absolute value of the base is used. A base of 0 never gives infinity: `0^0` is 1, `0^y` is 0 for y above 0. A knob can safely turn down to 0.

## Example (in an Amp slot)

```
pow(1.0 - t, 2.0)
```

## See also

- [exp](exp.md)
- [sqrt](sqrt.md)
- [db](db.md)

[All entries](index.md)
