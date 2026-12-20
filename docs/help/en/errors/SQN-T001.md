<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T001: Theme file unreadable

**Message:** The theme file example.json cannot be read (line 1)

## What happened

The file is not valid JSON (a comma, bracket or quotation mark is missing or extra), it does not contain an object, it is larger than 256 KB, or it cannot be opened. Line 0 means: the file is too large or not readable.

## Where

The theme is not offered. If it is the active one, the last valid theme stays; at start-up Neon Cyber is used. The file is never changed.

## What to do

Check the line mentioned. A template to copy is in the Themes folder (_vorlage.json). As soon as you save the file it is read again.

## Example

A file with one comma too many: {"a":1,}

[All errors](index.md)
