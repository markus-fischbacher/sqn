# Kein Ton?

Du spielst, aber Du hörst nichts. SQN misst dann selbst, wie weit der Klang kommt, und schreibt den Grund unten in die Statuszeile. Von allein erscheint der Satz erst, wenn Du Noten gespielt hast und es ein paar Sekunden still geblieben ist. Du kannst auch selbst fragen: Klick auf die Pegelanzeige oben oder auf die MIDI-Lampe unten rechts oder wähle im Zahnrad-Menü „Kein Ton?“.

## Was die Sätze bedeuten

| Satz | Was Du tun kannst |
| --- | --- |
| Kein Audioausgang gewählt (nur App) | Knopf „Kein Audioausgang gewählt“ anklicken und ein Gerät wählen. |
| Keine Note kam an | Keyboard anschließen und einschalten. In der DAW: die Spur mit SQN scharf schalten und den MIDI-Eingang prüfen. In der App: „Audio und MIDI …“. |
| Der Master ist zugedreht | Den Regler „Master“ oben aufdrehen. |
| Der Oszillator ist ausgeschaltet | Den Slot mit dem Schalter in seiner Kopfzeile wieder einschalten. |
| Der Oszillator liefert nur Stille | Die Formel prüfen. Ein Oszillator braucht etwas, das schwingt, zum Beispiel `sin(tau * ph)`. |
| Der Shaper liefert nur Stille | Die Formel prüfen. Meist fehlt das `x`, also der Ton, der hineingeht. |
| Der Filter lässt nichts durch | Die Grenzfrequenz (Cutoff) höher setzen. Die Zahl der Filter-Formel zählt in Halbtönen über der gespielten Note. |
| Das Gate bleibt zu | Die Gate-Formel muss auch einmal mindestens 0.5 liefern. |
| Die Lautstärke-Formel liefert null | Die Amp-Formel muss über 0 liegen, solange die Taste gedrückt ist, zum Beispiel `gate`. Prüfe auch Regler und Macros, die darin vorkommen. |
| Die Zahlen in einem Slot werden zu groß | Die Formel rechnet etwas, das der Rechner nicht mehr darstellen kann, etwa `pow(10, 30) * pow(10, 30)`. SQN spielt dafür Stille, damit nichts kaputtgeht. Nimm kleinere Zahlen. |

## Es steht nur „es bleibt still“

Dann kann SQN den Grund nicht sicher nennen. Geh der Reihe nach durch:

1. Lade oben ein Werks-Preset. Klingt es, liegt es am vorigen Klang.
2. Prüfe den Master oben und die Effekte (ein Delay mit „Dry/Wet“ ganz auf Effekt klingt erst nach seiner Verzögerungszeit).
3. Spiele eine Note in der Mitte der Tastatur, nicht ganz tief und nicht ganz hoch.

## Es heißt „Der Ton ist da“, aber Du hörst nichts

SQN gibt ein Signal aus. Der Fehler liegt dahinter: Lautsprecher, Kopfhörer, Lautstärke am Rechner oder der Mixer der DAW (Spur stumm, anderer Ausgang).

## Fehlermeldungen

Steht in der Statuszeile eine Meldung mit einer Kennung wie `SQN-P001`, kommt sie zuerst: Behebe den Fehler, dann fragst Du noch einmal.

## Es hilft alles nichts

Melde es. Die technischen Angaben dazu kannst Du in eine Datei schreiben: [Diagnose speichern](diagnose.md).
