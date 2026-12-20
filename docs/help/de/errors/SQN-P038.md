<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P038: Parameter-Morph: nicht die gleiche Form

**Meldung:** Der Parameter-Morph morph1 braucht zwei Slots mit der gleichen Form

## Was ist passiert

Beim Parameter-Morph rechnet der Knoten nur eine Formel (die von Slot A) und blendet ihre Regler von den Werten in A zu den Werten in B. Das geht nur, wenn beide Slots dieselbe Rolle haben und ihre Formeln sich nur in Zahlen unterscheiden, die einen Regler haben. Zahlen ohne Regler (0, 1, 2, Exponenten, festgepinnte Zahlen) müssen gleich sein.

## Wo

Der Knoten liefert 0, der Patch läuft sonst weiter.

## Was tun

Gleiche die Formeln an, bis sie sich nur noch in Reglerzahlen unterscheiden, oder stelle das Verfahren auf Crossfade um.

## Beispiel

Parameter-Morph zwischen `sin1(ph)` und `tri(ph)`

[Alle Fehler](index.md)
