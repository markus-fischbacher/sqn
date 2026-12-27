<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M001: Zugangs-Token fehlt oder ist falsch

**Meldung:** Das Zugangs-Token fehlt oder ist falsch.

## Was ist passiert

Ein Programm wollte den MCP-Server benutzen und hat kein gültiges Token mitgeschickt. Es hat nichts erfahren und nichts geändert.

## Wo

Im Aktivitätsprotokoll des MCP-Servers. Das Programm selbst bekommt nur den Status 401.

## Was tun

Trage in Deinem KI-Programm das aktuelle Token ein. Hast Du das Token erneuert, gilt das alte nicht mehr. Kennst Du die Anfrage nicht, erneuere das Token.

## Beispiel

Eine Anfrage ohne Token

[Alle Fehler](index.md)
