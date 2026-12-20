<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P006: Number too large

**Message:** Number is too large

## What happened

The number is outside what the 32-bit floating point calculation can represent (about 3e38).

## Where

The number is marked.

## What to do

Use a smaller number or write it as a calculation, for example `1000 * k1` instead of a huge constant.

## Example

```
1e999
```

[All errors](index.md)
