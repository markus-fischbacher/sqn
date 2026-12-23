<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P042: Baustein im Patch ungültig

**Meldung:** Die Kopie des Bausteins heartbeat im Patch ist ungültig (SQN-P014)

## Was ist passiert

Ein Patch trägt eine Kopie jedes Bausteins, den er benutzt, und rechnet immer mit ihr. Diese Kopie besteht die Prüfung nicht: Ihre Formel hat einen Fehler oder liest etwas, das ein Baustein nicht lesen darf. In der Meldung steht die ID des eigentlichen Fehlers. Das passiert bei von Hand geänderten oder beschädigten Dateien.

## Wo

Die Stelle im Text ist markiert: der Name des Bausteins in Deiner Formel. Der Slot spielt, was zuletzt ging, die anderen laufen weiter.

## Was tun

Setz den Baustein aus der Bibliothek neu ein, oder korrigiere den Eintrag `blocks` in der Datei.

## Beispiel

Eine Patch-Datei, deren Kopie `k1` liest

[Alle Fehler](index.md)
