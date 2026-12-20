<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P017: Function without brackets

**Message:** sin needs brackets: sin(...)

## What happened

The name of a function stands alone, without brackets and arguments.

## Where

The function name is marked.

## What to do

Call the function with brackets: `sin(tau * ph)`. Did you mean an input? Function names cannot be used as inputs.

## Example

```
sin
```

[All errors](index.md)
