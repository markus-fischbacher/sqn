<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# Was der Wert einer Slot-Formel bedeutet

Jeder Slot hat eine Rolle. Die Rolle legt fest, was die Zahl bedeutet, die die Formel liefert. Dieselben Texte zeigt die Legende am Slot.

## Osc

- **Einheit:** Pegel (Klangsignal)
- **Wertebereich:** −1 bis 1, 0 ist Stille

Das Klangsignal der Stimme, für jedes einzelne Sample neu berechnet. Hier schreibst du die Wellenform, zum Beispiel `sin(tau * ph)`.

## Pitch

- **Einheit:** Halbtöne
- **Wertebereich:** 0 = die gespielte Note, 12 = eine Oktave höher

Die Zahl wird zur Note addiert. Damit baust du Vibrato oder einen Tonhöhen-Fall. Wirkt auf die Osc-Slots, die diesen Slot als Tonhöhen-Quelle wählen.

## Amp

- **Einheit:** Lautstärke (linear)
- **Wertebereich:** 0 bis 1, 0 ist stumm, 1 ist volle Lautstärke

Das Signal wird mit dieser Zahl multipliziert. Werte außerhalb von 0 bis 1 werden abgeschnitten. Die Formel legt auch den Ausklang nach dem Loslassen fest: Die Stimme endet, wenn sie nach dem Loslassen leise genug ist.

## Filter

- **Einheit:** Halbtöne über oder unter der gespielten Note
- **Wertebereich:** 0 = Eckfrequenz auf der Note, 12 = eine Oktave darüber

Die Eckfrequenz des Filters, relativ zur Note: Das Filter folgt der gespielten Tonhöhe. Für eine feste Frequenz ziehst du `note` ab, zum Beispiel `69 - note` für 440 Hz. Typ und Resonanz sind Einstellungen des Patches. Die Eckfrequenz bleibt zwischen 20 Hz und knapp unter der halben Samplerate.

## Shaper

- **Einheit:** Pegel (Signal)
- **Wertebereich:** −1 bis 1, wie der Eingang x

Aus dem hereinkommenden Signal `x` wird ein neues Signal: x → y. So verformst du die Welle, zum Beispiel `tanh(3 * x)` macht sie sanft kantig. Rechnet für jedes Sample.

## Gate

- **Einheit:** Schalter
- **Wertebereich:** 0 = still, 1 = offen

Das Signal wird mit dieser Zahl multipliziert, Werte außerhalb von 0 bis 1 werden abgeschnitten. Mit 0 und 1 baust du Rhythmen, zum Beispiel `select(frac(beat * 2) < 0.5, 1, 0)`.

## Note-Index

- **Einheit:** Stufe in der Skala
- **Wertebereich:** ganze Zahl, −64 bis 64, 0 = die gespielte Note

Die Zahl wird auf eine ganze Zahl gerundet und wählt die Stufe in der eingestellten Skala, relativ zur gespielten Note. Das ist die Rolle für Arpeggios, zum Beispiel `mod(floor(beat * 4), 4)`. Dieser Slot läuft vor allen anderen und liest deshalb keine Slots, kein `freq`, `ph` und `x`.

[Alle Einträge](index.md)
