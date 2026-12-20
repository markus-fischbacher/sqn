<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P030: Ungültige Tonhöhen-Quelle

**Meldung:** Die Tonhöhen-Quelle eines Osc-Slots muss ein Pitch-Slot mit niedrigerer Nummer sein

## Was ist passiert

Ein Osc-Slot bekommt seine Tonhöhe von einem Slot, der kein Pitch-Slot ist oder weiter rechts steht.

## Wo

Der Osc-Slot mit der falschen Quelle ist gemeint.

## Was tun

Wähle einen Pitch-Slot mit kleinerer Nummer als Quelle, oder wähle keine Quelle (dann gilt die Note).

## Beispiel

Osc in Slot 1 mit Slot 2 (Pitch) als Tonhöhen-Quelle

[Alle Fehler](index.md)
