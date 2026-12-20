<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C013: Formula text too long

**Message:** The formula text can have at most 16384 bytes

## What happened

A formula text is stored even when it has errors. To keep memory bounded there is an upper limit. It is far above the formula limit of 4096 characters.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Shorten the text. A formula of this length is too large anyway.

## Example

A formula text with 20000 characters

[All errors](index.md)
