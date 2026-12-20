<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P013: Value missing

**Message:** Expected a number, an input or a function

## What happened

A value must stand here, but there is an operator or something else.

## Where

The disturbing token is marked.

## What to do

Add a value (number, input such as `t` or `k1`, function such as `sin(...)`) or delete the token.

## Example

```
1 + * 2
```

[All errors](index.md)
