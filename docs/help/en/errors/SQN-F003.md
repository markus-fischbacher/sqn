<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F003: Invalid characters

**Message:** The file contains invalid text (UTF-8) at byte 9

## What happened

Patch files are UTF-8 text. At this position there is a byte sequence that is not a valid character, often caused by an editor with the wrong encoding.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Save the file as UTF-8 in your editor and remove the faulty character.

## Example

A name with the invalid byte 0xFF

[All errors](index.md)
