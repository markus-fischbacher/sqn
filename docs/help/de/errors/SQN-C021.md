<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C021: Slot wird gelesen

**Meldung:** Slot 1 wird von Slot 2 gelesen und kann nicht gelöscht werden

## Was ist passiert

Eine andere Formel benutzt die Ausgabe dieses Slots (`s1` bis `s8`). Nach dem Löschen würde sie stillschweigend einen anderen Slot lesen.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Ändere zuerst die Formeln der genannten Slots, sodass sie diesen Slot nicht mehr lesen, und lösche dann den Slot.

## Beispiel

Slot 1 löschen, den Slot 2 mit `s1` liest

[Alle Fehler](index.md)
