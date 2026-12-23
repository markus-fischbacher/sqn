<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P042: Block does not fit this role

**Message:** The block heartbeat is not valid in a Osc slot

## What happened

Every block names the roles it is made for (for example Amp only). In another slot its values would have a different unit, or it reads something that does not exist there (for example `noise()`, which needs the fast compute rate).

## Where

The place in the text is marked: the name of the block in your formula. The slot plays what worked last, the others keep running.

## What to do

Call the block in a slot with a fitting role, or change the role of the slot.

## Example

`heartbeat(1.25, 0.035)` in an Osc slot

[All errors](index.md)
