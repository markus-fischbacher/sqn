<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C013: Formeltext zu lang

**Meldung:** Der Formeltext darf höchstens 16384 Bytes haben

## Was ist passiert

Ein Formeltext wird gespeichert, auch wenn er Fehler hat. Damit das nicht unbegrenzt Speicher braucht, gibt es eine Obergrenze. Sie liegt weit über der Formelgrenze von 4096 Zeichen.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Kürze den Text. Eine Formel dieser Länge ist ohnehin zu groß.

## Beispiel

Ein Formeltext mit 20000 Zeichen

[Alle Fehler](index.md)
