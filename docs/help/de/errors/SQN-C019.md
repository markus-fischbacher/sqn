<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C019: Patch ungültig

**Meldung:** Der Patch ist in sich nicht stimmig: Slot-Kennungen doppelt, Zuordnungen ohne Slot oder zu viele Slots

## Was ist passiert

Ein ganzer Patch (Laden oder Würfeln) besteht die Struktur-Prüfung nicht. Formeln mit Fehlern sind dagegen erlaubt, sie werden gespeichert und gemeldet.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Nimm einen anderen Patch. Bei einer Datei: sie ist beschädigt oder stammt von einer anderen Version.

## Beispiel

Ein Patch mit zwei Slots gleicher Kennung

[Alle Fehler](index.md)
