<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M003: Anfrage zu groß

**Meldung:** Die Anfrage ist größer, als der MCP-Server annimmt.

## Was ist passiert

Kopfzeilen dürfen 16 KiB groß sein, der Inhalt 2 MiB. Die Anfrage wurde nicht gelesen.

## Wo

Im Aktivitätsprotokoll des MCP-Servers. Der Absender bekommt nur den Status 413.

## Was tun

Bitte die KI, kleinere Schritte zu schicken.

## Beispiel

Eine Anfrage, die 3 MiB ankündigt

[Alle Fehler](index.md)
