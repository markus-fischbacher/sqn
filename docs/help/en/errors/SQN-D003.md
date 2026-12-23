<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-D003: Nothing to mutate

**Message:** There is nothing to mutate

## What happened

Mutate changes knobs that a formula reads. All of them are locked, or there are none.

## Where

The patch is unchanged and there is no new undo step.

## What to do

Unlock something, bind a number to a knob, or use Roll new.

## Example

A patch with sin(tau * ph) and no knob

[All errors](index.md)
