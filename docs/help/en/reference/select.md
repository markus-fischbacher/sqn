<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# select: Function

Picks a if c is at least 0.5, otherwise b.

- **Syntax:** `select(c, a, b)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as a and b
- **Value range:** a or b

## What for

This is the if-then of the formula language. As the condition use a comparison such as `t < 0.1`, which gives 1 or 0. Both branches are always calculated, so stateful operators in the branch not chosen keep running.

## Example (in an Amp slot)

```
select(t < 0.1, 1.0, 0.3)
```

## See also

- [sign](sign.md)
- [hold](hold.md)
- [gate](gate.md)

[All entries](index.md)
