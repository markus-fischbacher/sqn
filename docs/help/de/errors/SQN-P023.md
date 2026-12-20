<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P023: Zu viele Zwischenwerte

**Meldung:** Die Formel braucht zu viele Zwischenwerte

## Was ist passiert

Die Formel hält gleichzeitig mehr Zwischenergebnisse, als ein Slot speichern kann.

## Wo

Die Markierung steht an dem Teil, der ein weiteres Zwischenergebnis braucht.

## Was tun

Vereinfache die Formel, oder rechne einen Teil in einem eigenen Slot aus.

## Beispiel

Mit den heutigen Grenzen (256 Teile, 32 Ebenen) nicht auslösbar: Die Formel scheitert vorher an P019 oder P020. Die Prüfung bleibt als Sicherung.

[Alle Fehler](index.md)
