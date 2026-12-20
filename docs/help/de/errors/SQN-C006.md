<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C006: Ungültige Tonhöhen-Quelle

**Meldung:** Die Tonhöhen-Quelle von Slot 2 wäre kein Pitch-Slot links davon

## Was ist passiert

Ein Osc-Slot darf seine Tonhöhe nur von einem Pitch-Slot mit kleinerer Nummer bekommen. Das passiert auch, wenn der Pitch-Slot gelöscht, verschoben oder umgestellt würde.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Wähle eine andere Quelle oder entferne sie zuerst am Osc-Slot.

## Beispiel

Einen Pitch-Slot löschen, den ein Osc-Slot als Quelle nutzt

[Alle Fehler](index.md)
