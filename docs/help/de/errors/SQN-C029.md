<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C029: Andere Version des Bausteins im Patch

**Meldung:** Im Patch steckt heartbeat in Version 2, die Bibliothek hat Version 1

## Was ist passiert

Ein Patch kennt je Baustein nur eine Version, sonst bedeutete derselbe Name zweierlei. Einsetzen würde alle Aufrufe im Patch auf die neue Version umstellen. Das passiert nie von selbst.

## Wo

Der Befehl wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Bestätige, dass alle Aufrufe im Patch auf die neue Version umgestellt werden sollen, oder brich ab.

## Beispiel

Version 2 im Patch, Version 1 in der Bibliothek

[Alle Fehler](index.md)
