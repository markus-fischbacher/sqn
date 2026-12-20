<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# smooth: Stateful operator

Smooths x with the time constant sek (first-order low-pass).

- **Syntax:** `smooth(x, sek)`
- **Group:** Stateful operators
- **Roles:** all roles
- **Unit:** sek in seconds
- **Value range:** same as x

## What for

After sek seconds the output reaches 63 % of a step, after three times sek about 95 %. If sek is 0 or less, x passes through unchanged. The output starts at the first value of x, so there is no slide up from 0.

## Example (in an Amp slot)

```
smooth(gate, 0.02)
```

## See also

- [integ](integ.md)
- [hold](hold.md)
- [delay](delay.md)

[All entries](index.md)
