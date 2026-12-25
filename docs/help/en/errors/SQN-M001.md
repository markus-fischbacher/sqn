<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M001: Access token missing or wrong

**Message:** The access token is missing or wrong.

## What happened

A program tried to use the MCP server without a valid token. It learned nothing and changed nothing.

## Where

In the activity log of the MCP server. The program itself only gets status 401.

## What to do

Enter the current token in your AI program. After renewing the token, the old one no longer works. If you do not know where the request came from, renew the token.

## Example

A request without a token

[All errors](index.md)
