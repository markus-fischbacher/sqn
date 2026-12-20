<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C025: Eingang des Knotens zeigt ins Leere

**Meldung:** Ein Eingang von morph1 zeigt auf einen Slot oder Knoten, den es nicht gibt

## Was ist passiert

Ein Morph-Knoten und das XY-Pad lesen Slots (nach Kennung) und andere Morph-Knoten. Hier fehlt das Ziel eines Eingangs, oder es fehlt ein Eingang.

## Wo

Der Befehl wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Nimm eine Slot-Kennung, die es gibt, oder einen Morph-Knoten, der angelegt ist.

## Beispiel

Morph-Knoten anlegen, dessen Eingang Slot 99 liest

[Alle Fehler](index.md)
