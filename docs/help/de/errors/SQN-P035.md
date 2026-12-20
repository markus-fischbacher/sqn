<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P035: Note-Index kann das nicht lesen

**Meldung:** Ein Note-Index-Slot kann 'freq' nicht lesen

## Was ist passiert

Der Note-Index-Slot legt fest, welche Stufe der Skala die Note spielt, und das passiert vor allen anderen Slots. Darum darf er weder die Tonhöhe (`freq`, sie hängt von ihm selbst ab) noch den Wert eines anderen Slots (`s1`, `s2`, ...) lesen.

## Wo

Der Name des Eingangs ist markiert.

## Was tun

Rechne die Stufe aus Zeit (`t`, `beat`, `beat_frac`, `bar`), der Note (`note`), der Anschlagstärke (`vel`), `gate`, Reglern und Macros. Willst Du einen anderen Slot lesen, lege die Rechnung in den Note-Index-Slot.

## Beispiel

```
freq
```

[Alle Fehler](index.md)
