<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P039: Steuerformel des Knotens ungültig

**Meldung:** Die Steuerformel von morph1 ist ungültig (SQN-P025)

## Was ist passiert

Die Steuerformel ersetzt den Parameter für die Morph-Position und hat dieselben Regeln wie ein Slot mit langsamer Rechenrate. Sie darf `t`, `beat`, `note`, `vel`, `gate`, Regler, Macros, `xy_x`, `xy_y` sowie Slots und Morph-Knoten mit kleinerer Nummer lesen, aber weder `ph` noch `x`. In der Meldung steht die ID des eigentlichen Fehlers.

## Wo

Die Stelle im Text der Steuerformel ist markiert. Die Position bleibt, wie sie zuletzt war (die letzte Steuerformel, die ging, sonst der Parameter).

## Was tun

Schlage die ID des eigentlichen Fehlers nach und korrigiere die Formel.

## Beispiel

Steuerformel `ph` in einem Morph-Knoten

[Alle Fehler](index.md)
