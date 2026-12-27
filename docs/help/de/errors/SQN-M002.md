<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M002: Anfrage von unerwarteter Herkunft abgelehnt

**Meldung:** Die Anfrage nennt eine Herkunft (Origin) oder eine Adresse (Host), die der MCP-Server nicht annimmt.

## Was ist passiert

So sieht eine Anfrage aus, die aus einer Webseite im Browser kommt. Webseiten dürfen den Synth nie bedienen.

## Wo

Im Aktivitätsprotokoll des MCP-Servers. Der Absender bekommt nur den Status 403.

## Was tun

Verbinde Dein KI-Programm direkt mit der angezeigten Adresse auf 127.0.0.1, nicht über eine Webseite, einen Proxy oder einen anderen Namen.

## Beispiel

Eine Anfrage mit einem Origin-Kopf

[Alle Fehler](index.md)
