<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C020: Befehlsgruppe zu groß

**Meldung:** Eine Befehlsgruppe hat höchstens 1024 Befehle und ist höchstens 4 Ebenen tief

## Was ist passiert

Eine Gruppe von Befehlen ist größer oder tiefer verschachtelt als erlaubt. Die Grenze schützt vor Anfragen, die nur Rechenzeit verbrauchen.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Teile die Gruppe in mehrere Befehle.

## Beispiel

Eine Gruppe mit 1025 Befehlen

[Alle Fehler](index.md)
