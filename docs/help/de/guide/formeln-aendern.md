# Eine Formel ändern

Dafür brauchst Du die Ansicht **Experte**. Zum Üben nimm den kleinsten Klang: Klick oben auf den Namen, dann **Mehr**, **Vorlagen und Instrumente …** und dort **Leer**. Er hat zwei Slots: **Amp** (die Lautstärke über die Zeit) und **Osc** (die Schwingung, die Du hörst).

## Die Schwingung austauschen

Klick im Osc-Slot in das Formelfeld. Dort steht:

```
sin(tau * ph)
```

Das ist ein Sinus, der rundeste Ton, den es gibt. `ph` sagt, wo die Schwingung gerade steht; SQN zählt das selbst passend zur gespielten Taste hoch. Ersetze die Formel durch:

```
saw(ph)
```

Spiele eine Note: Der Ton ist jetzt hell und scharf (ein Sägezahn). Ein kurzer Moment ohne Tippen genügt, dann gilt die neue Formel. Eine Note, die schon klingt, bleibt beim alten Klang, die nächste bekommt den neuen.

Noch ein Versuch, ein Sinus, der übersteuert wird:

```
tanh(3 * sin(tau * ph))
```

## Wenn etwas rot wird

Ein Tippfehler macht nichts kaputt. Der Slot zeigt ein rotes Zeichen, unter der Formel steht, was nicht stimmt, und der letzte funktionierende Klang spielt weiter. Der Knopf **Hilfe** erklärt die Meldung. **Zurück** in der Kopfzeile holt die alte Formel wieder.

## Einen Regler benutzen

Eine Zahl, die Du tippst, bleibt fest. Willst Du beim Spielen drehen, schreibe einen Regler in die Formel, `k1` bis `k64`:

```
sin(tau * ph) + k1 * sin(3 * tau * ph)
```

Im Reiter **Regler** erscheint `k1`. Er steht am Anfang auf 0, deshalb klingt noch alles wie ein Sinus. Zieh ihn auf: Ein zweiter, dreimal so hoher Ton mischt sich dazu, der Klang wird heller. Doppelklick auf den Namen gibt dem Regler einen eigenen Namen, zum Beispiel **Cutoff**. In der Formel heißt er weiter `k1`: Der Name ist nur ein Schild. Deshalb steht am Regler **Cutoff (k1)**. Zeig in der Formel mit der Maus auf `k1`, dann siehst Du Name und Wert, und der Regler wird hervorgehoben. Tippst Du den Anfang des Namens (`cut`), bietet die Vervollständigung `k1` an.

Ein Regler am Anfang auf 0 kann eine Formel stumm machen, zum Beispiel wenn er alles malnimmt. Dann zuerst den Regler aufdrehen.

## Aus einer Zahl einen Regler machen

Klick mit der rechten Maustaste auf eine Zahl und wähle **Zahl … zum Regler machen**. Ohne Maus: Setz die Schreibmarke in die Zahl und drück **Umschalt+F10**.

SQN ersetzt die Zahl durch den nächsten freien Regler, zum Beispiel `k3`. Der Regler steht auf dem Wert der Zahl, der Klang bleibt genau gleich. Ein Klick auf **Zurück** macht beides wieder rückgängig. Der Bereich des Reglers geht von 0 bis 1, 10, 100 und so weiter, je nach Größe der Zahl (bei manchen Zahlen bis zur nächsten Zweierpotenz, etwa 512). Ein Minus vor der Zahl bleibt in der Formel stehen: aus `-0.5` wird `-k3`.

Manchmal ist der Eintrag grau, und darunter steht der Grund. Am häufigsten: eine Hochzahl von 0 bis 4, wie in `x^2`. SQN rechnet das als Malnehmen, mit einem Regler käme ein minimal anderer Klang heraus. Bei einem Shaper kann SQN das Oversampling fest einstellen, damit sich nichts ändert.

## Herausfinden, was es gibt

- Halte die Maus über ein Wort in der Formel: Ein kurzer Satz erklärt es. F1 oder Cmd-Klick öffnet die ganze Seite. Auf `k1`, `m1`, `s2`, `morph1`, `xy_x` und `xy_y` springt Cmd-Klick stattdessen dorthin: zum Regler, zum Macro oder in die Formel des Slots. Die Hilfeseite öffnet dort F1.
- Der Reiter **Funktionen** listet alles auf, ein Klick schreibt den Namen in die Formel.
- Die [Referenz](../reference/index.md) zeigt zu jedem Wort ein Beispiel.

Weiter: [Macros](macros.md) · [Erste Schritte](erste-schritte.md)
