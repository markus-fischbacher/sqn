<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# ph: Input

Oscillator phase in turns from 0 to 1, only in Osc slots.

- **Syntax:** `ph`
- **Group:** Inputs: signals
- **Roles:** Osc
- **Unit:** turns
- **Value range:** 0 to 1

## What for

It tells where the oscillation currently is. The engine calculates it from the pitch: one turn per cycle. `sin1(ph)` is a sine tone, `saw(ph)` a sawtooth. In other roles SQN reports an error.

## Example (in an Osc slot)

```
sin1(ph)
```

## See also

- [sin1](sin1.md)
- [saw](saw.md)
- [freq](freq.md)

[All entries](index.md)
