# Morph und XY-Pad

Beides blendet stufenlos zwischen Klängen. Warum: So wird aus zwei Formeln ein ganzer Bereich von Klängen, den Du beim Spielen durchfährst.

## Ein Morph-Knoten

In der Ansicht **Experte**:

1. Lege zwei Osc-Slots an, Slot 1 mit `sin(tau * ph)`, Slot 2 mit `saw(ph)`.
2. Im Reiter **Morph** wähle bei Morph 1 als A den Slot 1 und als B den Slot 2.
3. Lege einen dritten Osc-Slot an mit der Formel `morph1`. Warum: Ein Morph-Knoten ist kein Ausgang, erst ein Slot macht ihn hörbar.
4. Beweg die Position: 0 ist nur A, 1 ist nur B.

Du kannst nur Slots gleicher Art mischen (zum Beispiel zwei Osc oder zwei Filter). Gate und Note-Index lassen sich nicht überblenden.

**Überblenden** rechnet beide Slots und mischt ihren Klang. **Parameter-Morph** braucht zweimal dieselbe Formel mit anderen Reglern und blendet die Reglerwerte.

## Das XY-Pad

Das Pad mischt vier Ziele, A bis D, nach der Lage des Punktes. Wähle im Reiter **Morph** alle vier Ziele, sonst blendet es nicht. Eine Formel liest das Ergebnis als `xy`. Die Lage selbst liest sie als `xy_x` und `xy_y`, beide von 0 bis 1.

In der Ansicht **Einfach** siehst Du das Pad nur, wenn der Klang es benutzt.

[Erste Schritte](erste-schritte.md)
