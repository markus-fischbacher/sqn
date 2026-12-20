<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P032: Delay memory too large

**Message:** The delays of this patch need too much memory. Use fewer delay operators or put them in control-rate slots

## What happened

Every `delay` reserves a ring buffer per voice, and in fast slots (Osc, Shaper) it is large. All delays together exceed the limit of 1 MiB per voice.

## Where

The slot in which the limit is exceeded is meant.

## What to do

Use fewer `delay` operators, put them in slots with slow compute rate (Pitch, Amp, Filter, Gate) or lower the oversampling.

## Example

14 delays in Osc slots

[All errors](index.md)
