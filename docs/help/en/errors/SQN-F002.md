<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F002: Not valid JSON

**Message:** The file is not valid JSON (error at byte 7)

## What happened

The file cannot be read: a comma, bracket or quotation mark is missing or extra, or the file is cut off.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Open the file in a text editor and go to the position named. Comments and a comma before a closing bracket are not allowed in JSON. If the file is cut off, use your backup.

## Example

A comma before the closing bracket

[All errors](index.md)
