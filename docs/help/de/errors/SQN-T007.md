<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T007: Kontrast zu niedrig

**Meldung:** Im Theme example.json ist der Kontrast zu niedrig: syntax.comment/field 1.8

## Was ist passiert

Text oder Syntaxfarben haben auf ihrem Hintergrund weniger als 4,5 : 1, oder Signalfarben, Griffe und die Akzentfarbe weniger als 3 : 1 (Formel des WCAG-Standards). In der Meldung steht je Paar das gemessene Verhältnis.

## Wo

Das Theme wird trotzdem angewendet und trägt ein Warnzeichen. SQN meldet nur und entscheidet nicht über Geschmack.

## Was tun

Mache die erste Farbe des Paares heller oder dunkler, oder ändere den Hintergrund. Die Farbe "line" ist von der Prüfung ausgenommen.

## Beispiel

"comment" in "syntax" fast so dunkel wie das Formelfeld

[Alle Fehler](index.md)
