<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P043: Slot rechnet mit Rechenrate „schnell“

**Meldung:** Der Baustein buzz ändert sich zu schnell für die langsame Rechenrate: Der Slot rechnet schnell

## Was ist passiert

Langsame Rollen rechnen nur etwa 1500-mal pro Sekunde. Eine Kurve, die schneller wackelt als etwa halb so oft, würde falsch abgetastet. Darum rechnet dieser Slot jedes Sample. Das ist eine Warnung, kein Fehler.

## Wo

Die Warnung gehört zum Slot mit dem Aufruf. Der Klang läuft, er kostet etwas mehr Rechenzeit.

## Was tun

Du musst nichts tun. Wird es zu teuer, nimm den Aufruf heraus.

## Beispiel

Ein Baustein mit `maxFrequencyHz` 2000 in einem Amp-Slot

[Alle Fehler](index.md)
