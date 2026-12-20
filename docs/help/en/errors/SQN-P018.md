<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P018: Formula text too long

**Message:** Formula text is too long (limit 4096 characters)

## What happened

The text of a formula is longer than the allowed 4096 characters. The length is checked before the formula is read.

## Where

The mark is where the limit is exceeded.

## What to do

Split the formula over several slots (slots read their predecessors with `s1`, `s2`, ...) or shorten it.

## Example

A formula of 4097 digits

[All errors](index.md)
