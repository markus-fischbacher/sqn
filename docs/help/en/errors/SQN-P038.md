<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P038: Parameter morph: not the same form

**Message:** The parameter morph morph1 needs two slots with the same form

## What happened

With a parameter morph the node calculates just one formula (the one of slot A) and fades its knobs from the values in A to the values in B. That only works if both slots have the same role and their formulas differ only in numbers that have a knob. Numbers without a knob (0, 1, 2, exponents, pinned numbers) must be equal.

## Where

The node outputs 0, the patch otherwise keeps running.

## What to do

Make the formulas match until they differ only in knob numbers, or switch the method to crossfade.

## Example

Parameter morph between `sin1(ph)` and `tri(ph)`

[All errors](index.md)
