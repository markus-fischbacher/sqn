<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# t_off: Eingang

Zeit seit dem Loslassen der Taste, 0 solange sie gehalten wird.

- **Schreibweise:** `t_off`
- **Gruppe:** Eingänge: Zeit und Takt
- **Rollen:** alle Rollen
- **Einheit:** Sekunden
- **Wertebereich:** 0 und größer

## Wozu

Damit definierst du den Ausklang (Release) einer Amp-Formel, zum Beispiel `exp(-t_off * 8.0)`. Eine Amp-Formel muss den Ausklang nach dem Loslassen selbst festlegen, sonst klingt die Stimme weiter.

## Beispiel (in einem Amp-Slot)

```
exp(-t_off * 8.0)
```

## Siehe auch

- [t](t.md)
- [gate](gate.md)

[Alle Einträge](index.md)
