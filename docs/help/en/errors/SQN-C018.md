<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C018: Command during a change notification

**Message:** No new commands are possible while a change is being reported

## What happened

A listener tried to run a command from inside its change notification.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Run the command after the notification, for example through the event loop.

## Example

A listener runs a command inside the notification

[All errors](index.md)
