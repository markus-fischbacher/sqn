<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P041: Fast compute rate only

**Message:** 'noise' only works in Osc and Shaper slots. Use 'randstep' here

## What happened

`noise()` and `pink()` are sound signals: they need the fast compute rate of Osc and Shaper slots. Pitch, Amp, Filter, Gate, Note-Index and the control formula of a morph node use the slow rate (about 1500 values per second). There the noise would depend on the sample rate.

## Where

The name is marked in the formula.

## What to do

Use `randstep(rate)`: random steps, `rate` new values per second, for example `randstep(8)`. Or put the noise into an Osc slot and read it with `s1`.

## Example

```
noise()
```

[All errors](index.md)
