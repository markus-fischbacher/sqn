<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C023: Range is fixed

**Message:** Macros, morph positions and the XY pad always have the range 0 to 1

## What happened

Only the pool knobs (`k1` to `k64`) have their own range. Macros, the positions of the morph nodes and the XY pad always run from 0 to 1, so they work the same in every patch.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Change the range of a pool knob instead of a macro.

## Example

Change the range of a macro

[All errors](index.md)
