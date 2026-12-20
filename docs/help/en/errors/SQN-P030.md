<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P030: Invalid pitch source

**Message:** The pitch source of an Osc slot must be a Pitch slot with a lower slot number

## What happened

An Osc slot gets its pitch from a slot that is not a Pitch slot or that stands further right.

## Where

The Osc slot with the wrong source is meant.

## What to do

Choose a Pitch slot with a smaller number as the source, or choose no source (then the note is used).

## Example

Osc in slot 1 with slot 2 (Pitch) as pitch source

[All errors](index.md)
