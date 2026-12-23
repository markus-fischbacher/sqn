<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C028: Zu wenige freie Regler

**Meldung:** Für den Baustein heartbeat fehlen 2 freie Regler

## Was ist passiert

Jeder Regler-Eingang eines Bausteins bekommt beim Einsetzen einen freien Regler. Frei heißt: keine Formel liest ihn, nichts ist daran gebunden, und er ist unberührt (Wert 0, ohne Namen, Bereich 0 bis 1).

## Wo

Der Befehl wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Gib Regler frei: entferne Formeln oder Bindungen, die sie benutzen, und setze sie zurück.

## Beispiel

Alle 64 Regler sind belegt, `heartbeat` braucht zwei

[Alle Fehler](index.md)
