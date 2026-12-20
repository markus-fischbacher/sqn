<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C020: Command group too large

**Message:** A command group has at most 1024 commands and is at most 4 levels deep

## What happened

A group of commands is larger or more deeply nested than allowed. The limit protects against requests that only burn CPU time.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Split the group into several commands.

## Example

A group of 1025 commands

[All errors](index.md)
