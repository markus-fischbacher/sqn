<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C017: Constant already bound

**Message:** Constant number 0 of this slot already has a knob

## What happened

A constant has at most one knob.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Remove the existing binding first.

## Example

Bind the same constant twice

[All errors](index.md)
