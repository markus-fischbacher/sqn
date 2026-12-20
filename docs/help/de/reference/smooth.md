<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# smooth: Operator mit Zustand

Glättet x mit der Zeitkonstante sek (Tiefpass erster Ordnung).

- **Schreibweise:** `smooth(x, sek)`
- **Gruppe:** Operatoren mit Zustand
- **Rollen:** alle Rollen
- **Einheit:** sek in Sekunden
- **Wertebereich:** wie x

## Wozu

Nach sek Sekunden erreicht der Ausgang 63 % einer Stufe, nach dreimal sek etwa 95 %. Ist sek 0 oder kleiner, geht x unverändert durch. Der Ausgang startet beim ersten Wert von x, es gibt kein Hochgleiten von 0.

## Beispiel (in einem Amp-Slot)

```
smooth(gate, 0.02)
```

## Siehe auch

- [integ](integ.md)
- [hold](hold.md)
- [delay](delay.md)

[Alle Einträge](index.md)
