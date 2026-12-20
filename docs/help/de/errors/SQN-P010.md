<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P010: Überzählige schließende Klammer

**Meldung:** Eine schließende Klammer ')' steht an der falschen Stelle

## Was ist passiert

Eine `)` hat keine passende öffnende Klammer, oder vor ihr fehlt ein Wert.

## Wo

Die `)` ist markiert.

## Was tun

Entferne die `)` oder setze die fehlende `(` oder den fehlenden Wert ein.

## Beispiel

```
1 + 2)
```

[Alle Fehler](index.md)
