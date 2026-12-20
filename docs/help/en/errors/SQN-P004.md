<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P004: Digits missing after the decimal point

**Message:** A number needs digits after the decimal point, for example 1.0

## What happened

A number ends with a point that is not followed by a digit.

## Where

The number with the point is marked.

## What to do

Write `1.0` instead of `1.`. A whole number needs no point: `1`.

## Example

```
1. * t
```

[All errors](index.md)
