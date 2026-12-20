<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T003: Theme entry missing

**Message:** In the theme example.json the entry id is missing, invalid or used twice

## What happened

"id" (only a–z, 0–9 and minus, at most 48 characters) or "name" (with "de" and/or "en") is missing or invalid, or another theme file has the same "id".

## Where

The theme is not offered. With a duplicate "id" the file that comes first in the alphabet wins.

## What to do

Add or change the entry. Every theme file needs its own "id".

## Example

A file without "id"

[All errors](index.md)
