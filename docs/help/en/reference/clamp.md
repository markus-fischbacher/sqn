<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# clamp: Function

Clamps x to the range from lo to hi.

- **Syntax:** `clamp(x, lo, hi)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as x
- **Value range:** from lo to hi

## What for

Keeps a value inside a range: anything below `lo` becomes `lo`, anything above `hi` becomes `hi`. In Shaper slots SQN also works against aliasing (ADAA) when you have switched it on. That gives hard clipping with fewer unwanted tones.

## Example (in an Shaper slot)

```
clamp(x * 3.0, -0.5, 0.5)
```

## See also

- [min](min.md)
- [max](max.md)
- [tanh](tanh.md)

[All entries](index.md)
