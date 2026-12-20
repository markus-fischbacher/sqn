<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P019: Formula has too many parts

**Message:** Formula is too long (limit 256 parts)

## What happened

The formula consists of more numbers, inputs and functions than a slot can process.

## Where

The mark is at the part that exceeds the limit.

## What to do

Simplify the formula or split it over several slots.

## Example

`t + t + t + ...` with 200 terms

[All errors](index.md)
