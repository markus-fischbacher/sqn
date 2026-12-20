<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C005: Einstellung passt nicht zur Rolle

**Meldung:** Die Einstellung 'oversampling' gibt es für die Rolle Osc nicht

## Was ist passiert

Überabtastung gilt nur für Shaper-Slots, die Tonhöhen-Quelle nur für Osc-Slots.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Ändere zuerst die Rolle des Slots oder lass die Einstellung auf dem Standardwert.

## Beispiel

Überabtastung 2 an einem Osc-Slot

[Alle Fehler](index.md)
