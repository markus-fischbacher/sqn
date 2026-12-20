<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P031: Invalid oversampling

**Message:** Oversampling is 0 (automatic), 1, 2, 4 or 8 and only works in Shaper slots

## What happened

The slot has an oversampling value that does not exist, or it is not a Shaper.

## Where

The affected slot is meant.

## What to do

Choose 1, 2, 4 or 8, and a value above 1 only for Shaper slots.

## Example

An Osc slot with oversampling 2

[All errors](index.md)
