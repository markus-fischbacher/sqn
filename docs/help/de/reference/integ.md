<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# integ: Operator mit Zustand

Integrator: summiert x über die Zeit, beginnt bei jeder Note bei 0.

- **Schreibweise:** `integ(x)`
- **Gruppe:** Operatoren mit Zustand
- **Rollen:** alle Rollen
- **Einheit:** x mal Sekunden
- **Wertebereich:** −10000 bis 10000

## Wozu

`integ(1.0)` ist die Zeit seit dem Notenstart. Mit `integ(freq)` baust du eine eigene Phase, zum Beispiel für Frequenzmodulation. Der Wert ist auf ±10 000 begrenzt. Jede Stimme hat ihren eigenen Zustand, und höchstens 16 Operatoren mit Zustand sind pro Slot erlaubt.

## Beispiel (in einem Osc-Slot)

```
sin1(integ(freq) + 0.5 * sin1(integ(freq * 2.0)))
```

## Siehe auch

- [smooth](smooth.md)
- [delay](delay.md)
- [t](t.md)

[Alle Einträge](index.md)
