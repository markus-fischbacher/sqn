# Die Oberfläche

SQN hat zwei Ansichten. Beide zeigen denselben Klang: Beim Umschalten ändert sich nichts, was Du hörst. Der Knopf **Experte** beziehungsweise **Einfach** in der Kopfzeile wechselt. In kleinen Fenstern zeigen manche Knöpfe nur ein Zeichen statt des Wortes (der Wechsel zum Beispiel zwei Pfeile); halte die Maus darüber, dann steht da, was der Knopf tut.

## Oben, in beiden Ansichten

- **Name des Klangs** mit ◀ und ▶: die [Preset-Liste](presets.md).
- **Zurück** und **Wieder**: Rückgängig und Wiederholen. Probiere ruhig alles aus, Du kommst immer zurück.
- **Master** (Lautstärke, mit Schieber und Zahlenfeld) und Pegelanzeige. Ein Klick auf die Anzeige fragt [Kein Ton?](kein-ton.md)
- **Panik**: stoppt alle Noten und auch das Echo und den Hall.
- **Referenz** (nur Experte): alle Funktionen, Eingänge und Konstanten der Formelsprache.
- **Theme**: das Aussehen wählen, den Glow einstellen, eigene Themes.
- **Zahnrad**: Sprache, „Kurven animieren“, „KI-Zugriff …“, „Erste Schritte“, „Kurze Führung“, „Kein Ton?“, „Diagnose speichern …“, Über Sine Qua Non. In der Ansicht Experte auch „Legenden immer zeigen“, in der App auch Audio und MIDI, Aufnahme-Ordner und Klaviatur.

## Unten rechts: MIDI und CPU

- **MIDI**: Der Ring wird kurz zum vollen Punkt, wenn eine Note, ein Regler vom Controller, das Pitchrad oder ein Programmwechsel ankommt. Halte die Maus darüber, dann steht da, was zuletzt kam (zum Beispiel „Note C4 (60), Kanal 1“; Live und Logic nennen diese Note C3). Die Tasten im Fenster der App und „Anhören“ lassen die Lampe aus: Sie zeigt nur, was von außen kommt. Ein Klick fragt [Kein Ton?](kein-ton.md)
- **CPU**: wie viel von der Zeit für einen Tonblock SQN braucht. Der Strich im Balken hält die höchste Spitze der letzten Sekunden. Deine DAW zeigt eine andere Zahl, weil sie alle Spuren und Plugins zusammenzählt.
- Erscheint ein **Dreieck** (ab 70 % in der Spitze), kann es knacksen. Dann hilft: weniger Stimmen oder Unison-Stimmen (Reiter „Klang“), weniger Überabtastung im Slot, Slots mit Rechenrate „schnell“ vereinfachen.

## Regler fein einstellen

Halte **Umschalt**, während Du ziehst: Der Wert bewegt sich nur ein Zehntel so weit. Das geht bei jedem Drehregler und Schieber, beim XY-Punkt und bei den Griffen der Kurven. **Umschalt** mit dem Mausrad oder den Pfeiltasten stellt ebenfalls fein. Das Mausrad allein scrollt die Ansicht und verstellt keinen Regler; mit **Cmd** (Mac) oder **Strg** (Windows) verstellt es ihn.

## Einfach

Für das Spielen und Verändern ohne Formeln:

- **Macros M1 bis M8**: siehe [Macros](macros.md). Blasse Macros tun in diesem Klang nichts.
- **Klang**: Filter, Unison, Spielweise und so weiter.
- **Effekte**: Chorus, Delay und Hall, jeweils mit Schalter und Dry/Wet (wie viel Effekt zu hören ist).
- **Würfel**: neue Klänge nach Regeln, siehe [Würfel](wuerfel.md).
- **XY-Pad**: erscheint nur, wenn der Klang es benutzt, siehe [Morph und XY-Pad](morph-xy.md).

## Experte

Links stehen die **Slots**, das sind bis zu 8 Plätze für Formeln, mit einer Kurve dazu. Rechts liegen die Reiter:

| Reiter | Wofür |
| --- | --- |
| Klang | Macros und die Einstellungen des Klangs |
| Regler | die Regler `k1` bis `k64`, die eine Formel benutzt |
| Morph | [Morph und XY-Pad](morph-xy.md) |
| Funktionen | alles, was Du in eine Formel schreiben kannst, mit Suche |
| Effekte | Chorus, Delay, Hall |
| Canvas | dieselben Slots als Bild mit Kabeln; ein Klick auf einen Knoten zeigt seine Regler |
| Würfel | [neue Klänge würfeln](wuerfel.md) |

Unter den Slots liegt eine feste Leiste, die nicht mitscrollt. Dort findest Du **+ Slot hinzufügen** und die **Bibliothek** mit fertigen [Bausteinen](../blocks/index.md) und [ganzen Klängen](../sounds/index.md). Ein Baustein ersetzt die Formel eines Slots, ein ganzer Klang den ganzen Patch. Beides holt Rückgängig zurück.

## Nur in der App

Die App hat unter der Kopfzeile Tempo, Start und Stopp für den Beat, „Aufnehmen“ (schreibt eine WAV-Datei) und „Audio und MIDI …“. Unten liegt eine Klaviatur. In einer DAW macht das alles die DAW.

[Erste Schritte](erste-schritte.md)
