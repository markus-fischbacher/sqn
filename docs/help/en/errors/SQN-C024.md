<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C024: Bound constant would be lost

**Message:** The constant bound to knob k1 (slot 1) disappears from the formula

## What happened

The change removes a number that is bound to a pool knob. The knob and its automation stay, but no longer affect the sound until you bind it to a number.

## Where

Nothing was changed: the warning comes before the command (`boundConstantWarnings`), the UI asks first.

## What to do

This is a warning, not an error. You can still carry out the change. To keep the automation, leave the number in the formula.

## Example

Edit a formula so that a bound number is removed

[All errors](index.md)
