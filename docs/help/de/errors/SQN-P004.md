<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P004: Ziffern nach dem Dezimalpunkt fehlen

**Meldung:** Nach dem Dezimalpunkt fehlen Ziffern, zum Beispiel 1.0

## Was ist passiert

Eine Zahl endet mit einem Punkt, nach dem keine Ziffer folgt.

## Wo

Die Zahl mit dem Punkt ist markiert.

## Was tun

Schreibe `1.0` statt `1.`. Eine ganze Zahl brauchst du ohne Punkt: `1`.

## Beispiel

```
1. * t
```

[Alle Fehler](index.md)
