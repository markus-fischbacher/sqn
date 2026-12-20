<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F014: Ungültiger Wert

**Meldung:** Der Eintrag "slots[0].role" hat einen ungültigen Wert

## Was ist passiert

Der Wert hat den richtigen Typ, ist aber nicht erlaubt: außerhalb des Bereichs, keine ganze Zahl, wo eine nötig ist, oder ein unbekannter Name (zum Beispiel eine Rolle).

## Wo

Die Datei wurde nicht geladen. Der aktuelle Patch bleibt unverändert.

## Was tun

Setze einen erlaubten Wert. Rollen sind osc, pitch, amp, filter, shaper und gate.

## Beispiel

Eine Rolle "banjo"

[Alle Fehler](index.md)
