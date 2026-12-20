<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C026: Knoten liest sich selbst oder einen späteren

**Meldung:** morph1 darf nur Morph-Knoten mit kleinerer Nummer lesen

## Was ist passiert

Ein Morph-Knoten darf sich nicht selbst und keinen Knoten mit höherer Nummer lesen, das XY-Pad darf kein Knoten lesen. So gibt es keine Schleife und keine Rückkopplung.

## Wo

Der Befehl wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Lies einen Morph-Knoten mit kleinerer Nummer oder Slots.

## Beispiel

Morph-Knoten 1 liest sich selbst

[Alle Fehler](index.md)
