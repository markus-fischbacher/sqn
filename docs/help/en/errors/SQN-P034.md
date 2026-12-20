<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P034: Voice count lowered (compute load)

**Message:** Your patch is demanding: SQN plays at most 1 voices at the same time

## What happened

This is a warning (yellow), not an error. With the set number of voices the patch would need more than a quarter of one processor core (reference: M3 Pro, 48 kHz). To avoid dropouts, SQN lowers the highest voice count by itself. All voices count, also those of the unison. With more notes at once, the oldest voice yields.

## Where

The message applies to the whole patch. The "Voices" setting stays as it is; the smaller value is in force.

## What to do

To get more voices, make the patch cheaper: fewer expensive functions (`pow`, `tan`, `sin1`, `cos1`), a lower oversampling in the Shaper, fewer unison voices or calculations in slots with slow compute rate. Otherwise do nothing, the patch sounds as it is.

## Example

A patch with an expensive Shaper and 16 voices set

[All errors](index.md)
