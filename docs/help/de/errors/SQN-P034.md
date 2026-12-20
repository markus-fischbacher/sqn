<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P034: Stimmenzahl gesenkt (Rechenlast)

**Meldung:** Dein Patch ist rechenintensiv: SQN spielt höchstens 1 Stimmen gleichzeitig

## Was ist passiert

Das ist eine Warnung (gelb), kein Fehler. Mit der eingestellten Stimmenzahl würde der Patch mehr als ein Viertel eines Prozessorkerns brauchen (Referenz: M3 Pro, 48 kHz). Damit es keine Aussetzer gibt, senkt SQN die höchste Stimmenzahl selbst. Gezählt werden alle Stimmen, auch die des Unison. Bei mehr gleichzeitigen Noten gibt die älteste Stimme nach.

## Wo

Die Meldung gilt für den ganzen Patch. Die Einstellung "Stimmen" bleibt wie sie ist; wirksam ist der kleinere Wert.

## Was tun

Willst Du mehr Stimmen, mach den Patch billiger: weniger teure Funktionen (`pow`, `tan`, `sin1`, `cos1`), eine kleinere Überabtastung im Shaper, weniger Unison-Stimmen oder Rechnungen in Slots mit langsamer Rechenrate. Sonst nichts tun, der Patch klingt wie er ist.

## Beispiel

Patch mit teurem Shaper und 16 eingestellten Stimmen

[Alle Fehler](index.md)
