<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-B004: Name des Bausteins ungültig

**Meldung:** Der Name sin in example.sqnblock ist ungültig, schon vergeben oder ein Wort der Sprache

## Was ist passiert

Die `id` ist der Funktionsname in der Formel: Kleinbuchstaben, Ziffern und `_`, beginnt mit einem Buchstaben, 2 bis 24 Zeichen, kein Name der Sprache. Gibt es die `id` schon, gewinnt der mitgelieferte Baustein, sonst die erste Datei nach Namen.

## Wo

Der Baustein wird nicht angeboten. Die Datei wird nie verändert.

## Was tun

Wähle eine andere `id`.

## Beispiel

`"id": "sin"`

[Alle Fehler](index.md)
