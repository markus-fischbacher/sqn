<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# hold: Stateful operator

Sample and hold: takes x when trig rises through 0.5 and holds it.

- **Syntax:** `hold(x, trig)`
- **Group:** Stateful operators
- **Roles:** all roles
- **Unit:** same as x
- **Value range:** same as x

## What for

Between two rising edges the value stays still. Before the first edge it is 0. If trig is already high at the very first moment, that counts as an edge. Classic for steps: `hold(sin1(t * 7.3), sqr(t * 4.0, 0.5))`.

## Example (in an Pitch slot)

```
hold(sin1(t * 7.3), sqr(t * 4.0, 0.5))
```

## See also

- [smooth](smooth.md)
- [select](select.md)
- [sqr](sqr.md)

[All entries](index.md)
