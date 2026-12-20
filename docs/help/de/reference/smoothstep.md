<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# smoothstep: Funktion

Weicher Übergang von 0 bei x = a zu 1 bei x = b.

- **Schreibweise:** `smoothstep(a, b, x)`
- **Gruppe:** Kurven
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Eine S-förmige Kurve ohne Knick am Anfang und Ende, ideal für Einblendungen. Bei a gleich b entsteht eine harte Stufe, bei b kleiner als a die fallende Kurve.

## Beispiel (in einem Amp-Slot)

```
smoothstep(0.0, 0.05, t)
```

## Siehe auch

- [clamp](clamp.md)
- [gauss](gauss.md)

[Alle Einträge](index.md)
