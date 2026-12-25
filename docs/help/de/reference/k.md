<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# k1–k64: Eingang

Einer der 64 Regler k1 bis k64, die Du automatisieren kannst.

- **Schreibweise:** `k1 … k64`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** alle Rollen
- **Einheit:** Bereich je Regler
- **Wertebereich:** Bereich je Regler

## Wozu

Schreibe `k1` bis `k64` in eine Formel, dann liest sie diesen Regler. Bausteine, Vorlagen und der Würfel bringen ihre Regler selbst mit. Eine Zahl, die Du tippst, bekommt keinen Regler; mit Rechtsklick auf die Zahl kannst Du sie zum Regler machen. Die DAW sieht und automatisiert die Regler als Parameter.

## Beispiel (in einem Osc-Slot)

```
sin1(ph) * k1
```

## Siehe auch

- [m1–m8](m.md)
- [s1–s8](s.md)

[Alle Einträge](index.md)
