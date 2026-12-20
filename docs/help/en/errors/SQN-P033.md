<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P033: Patch too demanding

**Message:** This patch is too demanding: a single voice alone needs more than the whole compute budget

## What happened

SQN estimates the compute time of one voice from the instructions of the formulas, the compute rate, the oversampling, the operators with state, the filter and the unison. A single voice alone would need more than a quarter of one processor core (reference: M3 Pro, 48 kHz). That would cause dropouts, and even one voice cannot be saved.

## Where

The slot with the largest share of the cost is marked. The formula of this slot is not accepted; the last version that worked stays.

## What to do

Use fewer expensive functions (`pow`, `tan`, `sin1` and `cos1` cost a lot), lower the oversampling of the Shaper (8x costs eight times the formula), use fewer slots with fast compute rate (Osc, Shaper) or move calculations into slots with slow compute rate (Pitch, Amp, Filter, Gate).

## Example

Osc and Shaper with 8x oversampling and many `pow` in every slot

[All errors](index.md)
