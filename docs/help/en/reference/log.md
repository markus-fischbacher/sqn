<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# log: Function

Natural logarithm. The argument is at least 1e-30.

- **Syntax:** `log(x)`
- **Group:** Power and logarithm
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** finite number

## What for

The inverse of `exp`. Because the argument has a lower limit, `log(0)` gives a very large negative number instead of minus infinity.

## Example (in an Amp slot)

```
log(1.0 + t * 10.0) / 3.0
```

## See also

- [exp](exp.md)
- [log2](log2.md)

[All entries](index.md)
