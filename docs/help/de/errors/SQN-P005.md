<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P005: Zahl beginnt mit einem Punkt

**Meldung:** Eine Zahl muss mit einer Ziffer beginnen, zum Beispiel 0.5

## Was ist passiert

Ein Punkt steht ohne Ziffer davor. Die Formelsprache verlangt die Null vor dem Dezimalpunkt.

## Wo

Der Punkt ist markiert.

## Was tun

Schreibe `0.5` statt `.5`.

## Beispiel

```
.5 * t
```

[Alle Fehler](index.md)
