<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# randstep: Stateful operator

Random steps: rate new random values per second, held in between.

- **Syntax:** `randstep(rate)`
- **Group:** Noise and chaos
- **Roles:** all roles
- **Unit:** rate in new values per second
- **Value range:** -1 to just below 1

## What for

The random source for pitch, volume, filter and gate. `rate` goes up to 48000, in slow roles up to 1000. With `rate = 0` the first value stays. The same key gives the same sequence every time.

## Example (in an Pitch slot)

```
12.0 * randstep(8.0)
```

## See also

- [noise](noise.md)
- [logistic](logistic.md)
- [hold](hold.md)

[All entries](index.md)
