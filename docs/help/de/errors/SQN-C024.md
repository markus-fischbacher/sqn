<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C024: Automatisierte Konstante geht verloren

**Meldung:** Die Konstante, die an Regler k1 (Slot 1) hängt, verschwindet aus der Formel

## Was ist passiert

Die Änderung entfernt eine Zahl, die an einen Pool-Regler gebunden ist. Der Regler bleibt mit seiner Automation bestehen, wirkt aber nicht mehr auf den Klang, bis Du ihn an eine Zahl bindest.

## Wo

Nichts wurde geändert: Die Warnung kommt vor dem Befehl (`boundConstantWarnings`), die Oberfläche fragt nach.

## Was tun

Das ist eine Warnung, kein Fehler. Du kannst die Änderung trotzdem ausführen. Willst Du die Automation behalten, lass die Zahl in der Formel stehen.

## Beispiel

Eine Formel ändern, sodass eine gebundene Zahl wegfällt

[Alle Fehler](index.md)
