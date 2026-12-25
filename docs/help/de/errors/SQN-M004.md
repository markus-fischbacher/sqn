<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M004: Zu viele Anfragen

**Meldung:** Es kommen mehr Anfragen, als der MCP-Server annimmt.

## Was ist passiert

Die Grenzen sind 20 Anfragen pro Sekunde, davon 5 Änderungen, und 4 Verbindungen gleichzeitig. Die Anfrage wurde nicht ausgeführt.

## Wo

Im Aktivitätsprotokoll des MCP-Servers. Der Absender bekommt nur den Status 429.

## Was tun

Warte kurz. Passiert es oft, arbeiten vielleicht mehrere KI-Programme gleichzeitig mit dem Synth.

## Beispiel

Die einundzwanzigste Anfrage innerhalb einer Sekunde

[Alle Fehler](index.md)
