<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# t: Eingang

Zeit seit dem Start der Note in Sekunden.

- **Schreibweise:** `t`
- **Gruppe:** Eingänge: Zeit und Takt
- **Rollen:** alle Rollen
- **Einheit:** Sekunden
- **Wertebereich:** 0 und größer

## Wozu

Die wichtigste Größe für Hüllkurven: `exp(-t * 5.0)` ist ein Ausklang. Jede Stimme hat ihre eigene Zeit. Im Legato-Modus läuft `t` bei einem überlappenden Anschlag weiter.

## Beispiel (in einem Amp-Slot)

```
exp(-t * 5.0)
```

## Siehe auch

- [t_off](t_off.md)
- [gate](gate.md)
- [exp](exp.md)

[Alle Einträge](index.md)
