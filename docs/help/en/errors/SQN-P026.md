<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P026: Too many operators with memory

**Message:** A slot can use at most 16 operators with memory (integ, delay, smooth, hold)

## What happened

`integ`, `delay`, `smooth` and `hold` remember values, and this memory is reserved for every voice. That is why the number per slot is limited.

## Where

The operator that exceeds the limit is marked.

## What to do

Spread the operators over several slots or leave some out.

## Example

17 times `integ(t)` added

[All errors](index.md)
