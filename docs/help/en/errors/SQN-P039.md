<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P039: Node control formula invalid

**Message:** The control formula of morph1 is invalid (SQN-P025)

## What happened

The control formula replaces the parameter for the morph position and follows the same rules as a slot with slow compute rate. It may read `t`, `beat`, `note`, `vel`, `gate`, knobs, macros, `xy_x`, `xy_y` and slots and morph nodes with a lower number, but neither `ph` nor `x`. The message names the ID of the actual error.

## Where

The place in the text of the control formula is marked. The position stays as it was (the last control formula that worked, otherwise the parameter).

## What to do

Look up the ID of the actual error and correct the formula.

## Example

Control formula `ph` in a morph node

[All errors](index.md)
