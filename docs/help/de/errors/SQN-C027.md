<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C027: Slot wird von einem Knoten gelesen

**Meldung:** Slot 1 wird von morph1 gelesen und kann nicht gelöscht werden

## Was ist passiert

Ein Morph-Knoten oder das XY-Pad benutzt die Ausgabe dieses Slots. Mit dem Slot würden auch die Automation und der Morph still verloren gehen.

## Wo

Der Befehl wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Lösche zuerst den Knoten oder nimm den Slot aus seinen Eingängen, dann den Slot. Die Oberfläche bietet an, den Knoten mitzulöschen.

## Beispiel

Slot 1 löschen, den `morph1` liest

[Alle Fehler](index.md)
