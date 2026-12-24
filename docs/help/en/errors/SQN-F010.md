<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F010: File is newer than SQN

**Message:** The file has format version 6, this SQN version understands up to 5

## What happened

The file was saved with a newer SQN version. If this version loaded it anyway, it could silently drop parts of it.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Update SQN to the latest version.

## Example

Format version 6

[All errors](index.md)
