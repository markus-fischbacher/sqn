<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# delay: Stateful operator

Delay: the value of x from sec seconds ago.

- **Syntax:** `delay(x, sec)`
- **Group:** Stateful operators
- **Roles:** all roles
- **Unit:** sec in seconds
- **Value range:** sec 0 to 0.1 (roles Osc, Shaper) or 0 to 1 (other roles)

## What for

At the start `delay` gives 0 until enough values exist. Feedback across slots is not possible (forward only), but for comb effects `x + delay(x, 0.003)` is enough. Memory is limited per voice, too many delays report an error.

## Example (in an Shaper slot)

```
x + 0.5 * delay(x, 0.003)
```

## See also

- [smooth](smooth.md)
- [integ](integ.md)

[All entries](index.md)
