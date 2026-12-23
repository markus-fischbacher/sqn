<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-D001: No usable throw

**Message:** No attempt passed. Most frequent reason: patch does not compile

## What happened

The dice built several candidates and refused every one, for example because it did not compile, was silent or would have needed too much compute time. The same seed fails in the same way again.

## Where

The patch is unchanged and there is no new undo step.

## What to do

Roll again. If something is locked, a locked slot may be silent or no longer fit its place: unlock it or repair the slot.

## Example

A locked slot with the formula sin(

[All errors](index.md)
