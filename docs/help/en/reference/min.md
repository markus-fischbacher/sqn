<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# min: Function

The smaller of two values.

- **Syntax:** `min(a, b)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as the arguments
- **Value range:** the smaller value

## What for

Limits a value from above: `min(x, 0.5)` never gets larger than 0.5. For a limit on both sides use `clamp`.

## Example (in an Amp slot)

```
min(1.0, t * 4.0)
```

## See also

- [max](max.md)
- [clamp](clamp.md)

[All entries](index.md)
