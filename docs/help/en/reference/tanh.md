<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# tanh: Function

Soft saturation: gently pushes large values to +/-1.

- **Syntax:** `tanh(x)`
- **Group:** Trigonometry in radians
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** -1 to 1

## What for

The standard for distortion. The more you amplify x beforehand, the more the wave turns into a square. In Shaper slots SQN also works against aliasing (ADAA) when you have switched it on.

## Example (in an Shaper slot)

```
tanh(x * 3.0)
```

## See also

- [clamp](clamp.md)
- [arctan](arctan.md)

[All entries](index.md)
