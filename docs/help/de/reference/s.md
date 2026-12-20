<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# s1–s8: Eingang

Ausgang eines Slots mit kleinerer Nummer, zum Beispiel `s1`.

- **Schreibweise:** `s1 … s8`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Einheit:** Einheit der Rolle des Quell-Slots
- **Wertebereich:** je nach Rolle

## Wozu

So verkettest du Slots: Slot n darf nur `s1` bis `s(n−1)` lesen. Ein Verweis auf den eigenen oder einen höheren Slot ist ein Fehler, damit es keine Rückkopplung gibt. Ein Note-Index-Slot liest keine Slots (SQN-P035), andere Slots dürfen seine ganze Zahl lesen.

## Beispiel (in einem Amp-Slot)

```
s1 * 0.5
```

## Siehe auch

- [k1–k64](k.md)
- [m1–m8](m.md)
- [x](x.md)

[Alle Einträge](index.md)
