<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M003: Request too large

**Message:** The request is larger than the MCP server accepts.

## What happened

Headers may be 16 KiB, the body 2 MiB. The request was not read.

## Where

In the activity log of the MCP server. The sender only gets status 413.

## What to do

Ask the AI to send smaller steps.

## Example

A request announcing 3 MiB

[All errors](index.md)
