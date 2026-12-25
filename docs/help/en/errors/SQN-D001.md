<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-D001: No usable throw

**Message:** No attempt passed. Most frequent reason: patch does not compile

## What happened

The dice built several candidates and refused every one, for example because it did not compile, was silent or would have needed too much compute time. The same seed fails in the same way again.

## Where

The patch is unchanged and there is no new undo step.

## What to do

Roll again. If something is locked, a locked slot may be silent or no longer fit its place: unlock it or repair the slot. If the reason is “does not die away”, a locked Amp often does not suit the chosen type: a pad holds its tone, an effect has to end by itself. Unlock the Amp then.

## Example

A locked slot with the formula sin(

[All errors](index.md)
