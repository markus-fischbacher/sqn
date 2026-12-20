<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P016: Wrong number of arguments

**Message:** Wrong number of arguments for sin: expected 1

## What happened

The function was called with too many or too few values.

## Where

The function name is marked, with too many arguments the first extra one.

## What to do

Give exactly as many values as the message says, separated by commas: `clamp(x, 0, 1)`. The reference shows every function with an example.

## Example

```
sin(t, t)
```

[All errors](index.md)
