<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P020: Formel zu tief verschachtelt

**Meldung:** Die Formel ist zu tief verschachtelt (Grenze: 32 Ebenen)

## Was ist passiert

Klammern und Funktionsaufrufe stecken tiefer ineinander als erlaubt.

## Wo

Die Markierung steht an der Stelle, an der die Grenze überschritten wird.

## Was tun

Rechne Teilergebnisse in einem eigenen Slot aus und lies sie mit `s1`, `s2`, ... weiter.

## Beispiel

40 öffnende Klammern um `t`

[Alle Fehler](index.md)
