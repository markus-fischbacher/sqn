<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P018: Formeltext zu lang

**Meldung:** Der Formeltext ist zu lang (Grenze: 4096 Zeichen)

## Was ist passiert

Der Text einer Formel ist länger als die erlaubten 4096 Zeichen. Die Länge wird geprüft, bevor die Formel gelesen wird.

## Wo

Die Markierung steht an der Stelle, an der die Grenze überschritten wird.

## Was tun

Teile die Formel auf mehrere Slots auf (Slots lesen ihre Vorgänger mit `s1`, `s2`, ...) oder kürze sie.

## Beispiel

Eine Formel aus 4097 Ziffern

[Alle Fehler](index.md)
