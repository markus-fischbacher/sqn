<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P020: Formula nested too deeply

**Message:** Formula is nested too deeply (limit 32 levels)

## What happened

Brackets and function calls are nested deeper than allowed.

## Where

The mark is where the limit is exceeded.

## What to do

Calculate partial results in a separate slot and read them on with `s1`, `s2`, ...

## Example

40 opening brackets around `t`

[All errors](index.md)
