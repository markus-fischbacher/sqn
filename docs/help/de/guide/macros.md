# Macros

Ein **Macro** ist ein großer Griff, `M1` bis `M8`, der mehrere Dinge im Klang auf einmal bewegen kann. Warum: Beim Spielen willst Du nicht zehn Regler suchen. In einer DAW bleiben die Macros außerdem bei jedem Preset dieselben Parameter, Automation und Controller treffen also immer `M1` bis `M8`.

## Macros spielen

In der Ansicht **Einfach** stehen die Macros oben. Ist eines blass, tut es in diesem Klang nichts. Ein Doppelklick auf den Namen benennt es um.

## Ein Macro mit einem Regler verbinden

Das geht in der Ansicht **Experte**, zwei Wege:

- Reiter **Regler**: Rechtsklick auf den Regler, **Mit Macro verbinden**, dann `M1` bis `M8`.
- Reiter **Klang**: unter dem Macro auf **Lernen** klicken, dann den Regler bewegen.

Unter dem Regler erscheint ein Balken. Seine zwei Enden sagen, welchen Bereich das Macro überstreicht. Solange die Verbindung besteht, bestimmt das Macro den Wert. **Verbindung lösen** im Rechtsklick-Menü trennt sie.

## Ein Macro in eine Formel schreiben

Du kannst ein Macro auch direkt lesen. Schreib in einen Osc-Slot:

```
sin(tau * ph) + m1 * sin(2 * tau * ph)
```

`M1` steht am Anfang auf 0. Zieh es auf: Ein Ton eine Oktave höher kommt dazu. Ein Macro läuft immer von 0 bis 1. Brauchst Du einen anderen Bereich, rechne ihn aus, zum Beispiel `1 + 10 * m1` für 1 bis 11.

## Macros an Effekten

Auch die Regler der Effekte lassen sich mit einem Macro verbinden: Rechtsklick auf den Regler.

[Erste Schritte](erste-schritte.md)
