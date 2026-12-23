<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-B004: Block id invalid

**Message:** The id sin in example.sqnblock is invalid, already taken or a word of the language

## What happened

The `id` is the function name in the formula: lower-case letters, digits and `_`, starts with a letter, 2 to 24 characters, no name of the language. If the `id` exists already, the built-in block wins, otherwise the first file by name.

## Where

The block is not offered. The file is never changed.

## What to do

Choose another `id`.

## Example

`"id": "sin"`

[All errors](index.md)
