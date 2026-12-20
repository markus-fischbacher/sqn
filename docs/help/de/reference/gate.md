<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# gate: Eingang

1 solange die Taste gehalten wird, sonst 0.

- **Schreibweise:** `gate`
- **Gruppe:** Eingänge: Zeit und Takt
- **Rollen:** alle Rollen
- **Einheit:** 1 oder 0
- **Wertebereich:** 0 oder 1

## Wozu

Für Formeln, die auf Taste gedrückt oder losgelassen reagieren, zum Beispiel `smooth(gate, 0.02)` als einfache Hüllkurve mit weichem Ein- und Ausklang.

## Beispiel (in einem Amp-Slot)

```
smooth(gate, 0.02)
```

## Siehe auch

- [t](t.md)
- [t_off](t_off.md)
- [smooth](smooth.md)

[Alle Einträge](index.md)
