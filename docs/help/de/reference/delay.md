<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# delay: Operator mit Zustand

Verzögerung: der Wert von x vor sek Sekunden.

- **Schreibweise:** `delay(x, sek)`
- **Gruppe:** Operatoren mit Zustand
- **Rollen:** alle Rollen
- **Einheit:** sek in Sekunden
- **Wertebereich:** sek 0 bis 0.1 (Rolle Osc, Shaper) oder 0 bis 1 (andere Rollen)

## Wozu

Am Anfang liefert `delay` 0, bis genug Werte da sind. Mit Rückkopplung über mehrere Slots geht das nicht (nur vorwärts), aber für Kammfilter-Effekte reicht `x + delay(x, 0.003)`. Der Speicher ist pro Stimme begrenzt, zu viele Verzögerungen melden einen Fehler.

## Beispiel (in einem Shaper-Slot)

```
x + 0.5 * delay(x, 0.003)
```

## Siehe auch

- [smooth](smooth.md)
- [integ](integ.md)

[Alle Einträge](index.md)
