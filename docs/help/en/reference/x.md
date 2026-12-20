<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# x: Input

Input signal of a shaper: output of the nearest Osc or Shaper slot below.

- **Syntax:** `x`
- **Group:** Inputs: signals
- **Roles:** Shaper
- **Unit:** -1 to 1
- **Value range:** -1 to 1

## What for

A shaper reshapes what comes before it: `tanh(x * 3.0)` distorts it. If there is no Osc or Shaper slot below, `x` is 0. Allowed only in Shaper slots.

## Example (in an Shaper slot)

```
tanh(x * 3.0)
```

## See also

- [tanh](tanh.md)
- [clamp](clamp.md)

[All entries](index.md)
