<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P036: Node inputs do not match

**Message:** The inputs of morph1 do not match: Osc, Amp

## What happened

A morph node and the XY pad blend inputs, and that only makes sense if all of them have the same unit. Osc and Shaper count as one group (audio), Pitch, Amp and Filter are a group each. Gate and Note-Index are never allowed: a gate is a yes-no decision and a note index is a whole number, the average of two steps would be a value neither slot wanted.

## Where

The node outputs 0, the patch otherwise keeps running. The message belongs to the node, not to a slot.

## What to do

Choose inputs with the same unit (for example two Osc slots), or do the switching with `select` in the formula of a slot.

## Example

Morph node between an Osc slot and an Amp slot

[All errors](index.md)
