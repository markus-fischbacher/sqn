# Macros

Ein **Macro** ist ein großer Griff, `M1` bis `M8`, der mehrere Dinge im Klang auf einmal bewegen kann. Warum: Beim Spielen willst Du nicht zehn Regler suchen. In einer DAW bleiben die Macros außerdem bei jedem Preset dieselben Parameter, Automation und Controller treffen also immer `M1` bis `M8`.

## Macros spielen

In der Ansicht **Einfach** stehen die Macros oben. Ist eines blass, tut es in diesem Klang nichts. Ein Doppelklick auf den Namen benennt es um. Hinter dem eigenen Namen steht dann klein der Name für Formeln, zum Beispiel **Helligkeit (m1)**.

## Ein Macro mit einem Regler verbinden

Das geht in der Ansicht **Experte**, zwei Wege:

- Reiter **Regler**: Rechtsklick auf den Regler, **Mit Macro verbinden**, dann `M1` bis `M8`.
- Reiter **Klang**: Rechtsklick auf das Macro, **Regler verbinden (Lernen)**, dann den Regler bewegen. **Esc** bricht ab.

Unter dem Regler erscheint ein Balken. Seine zwei Enden sagen, welchen Bereich das Macro überstreicht. Solange die Verbindung besteht, bestimmt das Macro den Wert. **Verbindung lösen** im Rechtsklick-Menü trennt sie.

## Ein Macro in eine Formel schreiben

Du kannst ein Macro auch direkt lesen. Schreib in einen Osc-Slot:

```
sin(tau * ph) + m1 * sin(2 * tau * ph)
```

`M1` steht am Anfang auf 0. Zieh es auf: Ein Ton eine Oktave höher kommt dazu. Ein Macro läuft immer von 0 bis 1. Brauchst Du einen anderen Bereich, rechne ihn aus, zum Beispiel `1 + 10 * m1` für 1 bis 11.

## Macros an Effekten

Auch die Regler der Effekte lassen sich mit einem Macro verbinden: Rechtsklick auf den Regler.

## Ein Macro an die Resonanz

Die **Resonanz** sagt, wie stark das Filter an seiner Eckfrequenz betont. Du kannst sie an ein Macro hängen, in beiden Ansichten: Rechtsklick auf **Resonanz**, **Mit Macro verbinden**, dann `M1` bis `M8`. In der Experten-Ansicht findest Du sie im Reiter **Klang**.

An dieser Stelle erscheint der Balken mit zwei Enden. Sie sagen, von wo bis wo das Macro die Resonanz dreht. Dreh das Macro, während Du eine Note hältst: Du hörst die Änderung sofort. Weit oben wird der Klang deutlich schärfer als weiter unten. Dein eigener Wert bleibt gespeichert und gilt wieder nach **Verbindung lösen**. In der DAW automatisierst Du das Macro.

Würfelst Du neu, löst der Wurf die Verbindung. Sperrst Du vorher den Filter, bleibt sie.

Zwei Werks-Presets bringen die Verbindung schon mit: Bei **Bass** und **Pad** dreht **Helligkeit (m1)** auch die Resonanz, beim Pad nur ein wenig. Solange Du nichts drehst, klingen beide wie ohne die Verbindung.

[Erste Schritte](erste-schritte.md)
