<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P021: Slot liest nach vorn

**Meldung:** Slot 3 kann Slot 3 nicht lesen. Ein Slot liest nur Slots unter seiner Nummer

## Was ist passiert

Eine Formel liest den eigenen oder einen späteren Slot. Slots werden von links nach rechts gerechnet, und eine Rückkopplung gibt es in Version 1 nicht.

## Wo

Der Name des gelesenen Slots (`s3`) ist markiert.

## Was tun

Lies nur Slots mit kleinerer Nummer. Tausche gegebenenfalls die Reihenfolge der Slots.

## Beispiel

```
s3
```

[Alle Fehler](index.md)
