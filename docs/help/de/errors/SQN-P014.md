<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P014: Unbekannter Name

**Meldung:** Der Name 'foo' ist unbekannt

## Was ist passiert

Der Name ist weder ein Eingang (`t`, `ph`, `k1` bis `k64`, `m1` bis `m8`, `s1` bis `s8`, ...) noch eine Konstante (`pi`, `tau`, `phi`, `e`).

## Wo

Der Name ist markiert.

## Was tun

Prüfe die Schreibweise (Kleinbuchstaben) und ob der Regler existiert: es gibt `k1` bis `k64`, nicht `k0` oder `k65`. Die Liste aller Namen steht in der Referenz.

## Beispiel

```
foo
```

[Alle Fehler](index.md)
