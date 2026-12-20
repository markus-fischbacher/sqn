<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F013: Wrong type

**Message:** The entry "name" has the wrong type

## What happened

The entry is there, but it holds for example a number where text is expected, or a list instead of an object.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Fix the entry: text is in quotation marks, numbers are not, yes/no is true or false.

## Example

A name that is a number

[All errors](index.md)
