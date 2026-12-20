<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P023: Too many intermediate values

**Message:** Formula needs too many intermediate values

## What happened

The formula holds more intermediate results at the same time than a slot can store.

## Where

The mark is at the part that needs one more intermediate result.

## What to do

Simplify the formula, or calculate a part in a separate slot.

## Example

Cannot be triggered with today's limits (256 parts, 32 levels): the formula fails earlier with P019 or P020. The check stays as a safety net.

[All errors](index.md)
