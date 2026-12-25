<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M004: Too many requests

**Message:** More requests arrive than the MCP server accepts.

## What happened

The limits are 20 requests per second, 5 of them changes, and 4 connections at a time. The request was not carried out.

## Where

In the activity log of the MCP server. The sender only gets status 429.

## What to do

Wait a moment. If it happens often, several AI programs may be working with the synth at once.

## Example

The twenty-first request within one second

[All errors](index.md)
