<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C018: Befehl während einer Änderungsmeldung

**Meldung:** Während eine Änderung gemeldet wird, sind keine neuen Befehle möglich

## Was ist passiert

Ein Zuhörer hat versucht, aus seiner Änderungsmeldung heraus einen Befehl auszuführen.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Führe den Befehl nach der Meldung aus, zum Beispiel über die Ereignisschleife.

## Beispiel

Ein Zuhörer führt in der Meldung einen Befehl aus

[Alle Fehler](index.md)
