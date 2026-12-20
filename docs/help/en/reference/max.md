<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# max: Function

The larger of two values.

- **Syntax:** `max(a, b)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as the arguments
- **Value range:** the larger value

## What for

Limits a value from below: `max(x, 0.0)` cuts off everything negative. For a limit on both sides use `clamp`.

## Example (in an Osc slot)

```
max(0.0, sin1(ph))
```

## See also

- [min](min.md)
- [clamp](clamp.md)

[All entries](index.md)
