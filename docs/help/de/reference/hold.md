<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# hold: Operator mit Zustand

Sample-and-Hold: übernimmt x, wenn trig durch 0.5 steigt, und hält es.

- **Schreibweise:** `hold(x, trig)`
- **Gruppe:** Operatoren mit Zustand
- **Rollen:** alle Rollen
- **Einheit:** wie x
- **Wertebereich:** wie x

## Wozu

Zwischen zwei steigenden Flanken bleibt der Wert ruhig. Vor der ersten Flanke ist er 0. Ist trig schon im ersten Moment hoch, zählt das als Flanke. Klassisch für Treppenstufen: `hold(sin1(t * 7.3), sqr(t * 4.0, 0.5))`.

## Beispiel (in einem Pitch-Slot)

```
hold(sin1(t * 7.3), sqr(t * 4.0, 0.5))
```

## Siehe auch

- [smooth](smooth.md)
- [select](select.md)
- [sqr](sqr.md)

[Alle Einträge](index.md)
