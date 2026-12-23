<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# lorenz: Stateful operator

Chaotic, smooth oscillation (Lorenz system), about freq oscillations per second.

- **Syntax:** `lorenz(freq)`
- **Group:** Noise and chaos
- **Roles:** all roles
- **Unit:** freq in oscillations per second (roughly)
- **Value range:** -1 to 1, mostly within ±0.9

## What for

Swings around two centres and jumps between them unpredictably. As an LFO it moves filter or pitch in a lively way, as a sound it gives rough textures. `freq` goes up to 2000, in slow roles up to 100. A call in an Osc or Shaper slot needs a lot of computing power.

## Example (in an Filter slot)

```
24.0 * lorenz(2.0)
```

## See also

- [logistic](logistic.md)
- [sin1](sin1.md)
- [phasor](phasor.md)

[All entries](index.md)
