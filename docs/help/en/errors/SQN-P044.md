<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P044: Slot computes at the fast rate

**Message:** The block buzz changes too fast for the slow compute rate: the slot runs fast

## What happened

Slow roles compute only about 1500 times per second. A curve that wiggles faster than about half as often would be sampled wrongly. That is why this slot computes every sample. This is a warning, not an error.

## Where

The warning belongs to the slot with the call. The sound runs, it costs a little more compute time.

## What to do

Nothing to do. If it gets too expensive, remove the call.

## Example

A block with `maxFrequencyHz` 2000 in an Amp slot

[All errors](index.md)
