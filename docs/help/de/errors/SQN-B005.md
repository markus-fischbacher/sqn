<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-B005: Angaben zu einem Argument ungültig

**Meldung:** In example.sqnblock ist params[0] ungültig

## Was ist passiert

Bei einem Argument stimmt etwas nicht: Name, Art, Bereich (`min` kleiner `max`, `default` dazwischen, Betrag höchstens 1000000), Regler-Name (höchstens 14 Zeichen) oder Ersatzsignal. Höchstens 8 Argumente.

## Wo

Der Baustein wird nicht angeboten. Die Datei wird nie verändert.

## Was tun

Korrigiere die genannte Angabe.

## Beispiel

`min` 5, `max` 1

[Alle Fehler](index.md)
