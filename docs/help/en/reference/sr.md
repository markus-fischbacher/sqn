<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# sr: Input

Sample rate of the slot after oversampling, in Hz.

- **Syntax:** `sr`
- **Group:** Inputs: signals
- **Roles:** all roles
- **Unit:** Hz
- **Value range:** above 0

## What for

For formulas that depend on the sample rate, for example to state a cutoff as a fraction of the Nyquist frequency. You rarely need it.

## Example (in an Osc slot)

```
sin1(ph) * min(1.0, 20000.0 / sr)
```

## See also

- [freq](freq.md)

[All entries](index.md)
