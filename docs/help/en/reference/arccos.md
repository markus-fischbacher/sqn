<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# arccos: Function

Inverse of the cosine. The argument is clamped to -1 to 1.

- **Syntax:** `arccos(x)`
- **Group:** Trigonometry in radians
- **Roles:** all roles
- **Unit:** radians
- **Value range:** 0 to pi

## What for

The counterpart of `arcsin`. Here too clamping prevents invalid values.

## Example (in an Osc slot)

```
arccos(cos1(ph)) / pi * 2.0 - 1.0
```

## See also

- [arcsin](arcsin.md)
- [cos](cos.md)

[All entries](index.md)
