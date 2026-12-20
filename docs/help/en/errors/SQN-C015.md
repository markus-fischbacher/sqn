<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C015: Constant not in the formula

**Message:** The formula has no constant number 3, it contains 2

## What happened

Constants are counted in the formula from left to right starting at 0. The number given does not exist.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Use a number from 0 to the number of constants minus 1.

## Example

Constant 3 in a formula with two constants

[All errors](index.md)
