<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P042: Baustein passt nicht zu dieser Rolle

**Meldung:** Der Baustein heartbeat ist in einem Osc-Slot nicht gültig

## Was ist passiert

Jeder Baustein nennt die Rollen, für die er gemacht ist (zum Beispiel nur Amp). Seine Werte hätten in einem anderen Slot eine andere Einheit oder er liest etwas, das es dort nicht gibt (zum Beispiel `noise()`, das die schnelle Rechenrate braucht).

## Wo

Die Stelle im Text ist markiert: der Name des Bausteins in Deiner Formel. Der Slot spielt, was zuletzt ging, die anderen laufen weiter.

## Was tun

Ruf den Baustein in einem Slot mit passender Rolle auf, oder ändere die Rolle des Slots.

## Beispiel

`heartbeat(1.25, 0.035)` in einem Osc-Slot

[Alle Fehler](index.md)
