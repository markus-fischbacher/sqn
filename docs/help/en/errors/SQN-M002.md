<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M002: Request with unexpected origin refused

**Message:** The request names an Origin or Host that the MCP server does not accept.

## What happened

This is what a request from a web page in a browser looks like. Web pages may never operate the synth.

## Where

In the activity log of the MCP server. The sender only gets status 403.

## What to do

Connect your AI program directly to the shown address on 127.0.0.1, not through a web page, a proxy or another host name.

## Example

A request with an Origin header

[All errors](index.md)
