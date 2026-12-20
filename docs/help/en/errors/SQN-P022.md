<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P022: Too many different values

**Message:** Formula uses too many different values

## What happened

The formula contains more different numbers and inputs than the calculation of a slot can hold.

## Where

The error applies to the whole formula, the mark is at the start.

## What to do

Reuse numbers instead of writing many similar ones, or split the formula over several slots.

## Example

Cannot be triggered with today's limits (256 parts, 32 levels): the formula fails earlier with P019 or P020. The check stays as a safety net.

[All errors](index.md)
