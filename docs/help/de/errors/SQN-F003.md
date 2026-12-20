<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F003: Ungültige Zeichen

**Meldung:** Die Datei enthält ungültigen Text (UTF-8) bei Byte 9

## Was ist passiert

Patch-Dateien sind Text in UTF-8. An dieser Stelle steht eine Bytefolge, die kein gültiges Zeichen ist, oft durch einen falsch eingestellten Editor.

## Wo

Die Datei wurde nicht geladen. Der aktuelle Patch bleibt unverändert.

## Was tun

Speichere die Datei im Editor als UTF-8 und entferne das fehlerhafte Zeichen.

## Beispiel

Ein Name mit dem ungültigen Byte 0xFF

[Alle Fehler](index.md)
