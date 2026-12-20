<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T002: Theme format unknown

**Message:** The theme example.json has format version 2. It is for a newer version of SQN, or the entry is missing

## What happened

"format" holds a higher number than this version of SQN knows, or the entry is missing or not a whole number (the found value is then shown as –). This theme is for a newer version of SQN.

## Where

The theme is not offered.

## What to do

Update SQN, or write "format": 1 in the file.

## Example

A file with "format": 2

[All errors](index.md)
