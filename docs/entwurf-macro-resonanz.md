# Entwurf, nicht freigegeben: Ein Macro steuert die Filter-Resonanz

Stand 24.12.2026. Zum Anhören und Entscheiden. Gebaut ist nur der Kern (ohne Oberfläche), auf dem Branch `draft/macro-resonance`.

## Worum es geht

Ein Macro kann heute Pool-Regler und Effekt-Regler drehen. Die **Resonanz** (wie stark das Filter an der Eckfrequenz betont) ist eine Einstellung des Patches und bleibt fest. Mit diesem Entwurf kannst Du sie an ein Macro hängen.

## Vorschlag: genauso wie bei den Effekt-Reglern

- **Bindung:** Resonanz liest `min + m · (max − min)`, `m` ist das Macro von 0 bis 1. `min` und `max` liegen zwischen 0 und 1. Solange die Bindung besteht, zählt der eigene Wert der Resonanz nicht. Er bleibt gespeichert.
- **Patch-Datei:** ein Eintrag in `macroBindings`, wie bei den Effekten: `{"setting": "filter_resonance", "macro": "m1", "min": 0.1, "max": 0.85}`.
- **Alte Versionen:** Eine Datei mit so einem Eintrag bekommt **Format 5**. Ein älteres SQN lädt sie nicht und sagt „Datei ist neuer als SQN“ (`SQN-F010`). Warum: Ohne die Bindung klänge der Patch anders. Alle anderen Patches werden unverändert geschrieben und klingen bitgleich.
- **DAW:** Kein neuer Host-Parameter. IDs und Reihenfolge bleiben. Du automatisierst das Macro.
- **Glättung:** Der Wert gleitet mit 10 ms (wie die Morph-Positionen), damit Sprünge nicht knacken. Er wirkt auch auf gehaltene Noten. (Die feste Resonanz wirkt nur auf neu angeschlagene.)

Für den richtigen Bau kommt dazu:

- **Rückgängig:** zwei Befehle wie `BindEffectMacro` / `UnbindEffectMacro`, ein Schritt je Änderung.
- **Ansicht:** Der gebundene Regler zeigt „← M1 Name“, einen Bereichsbalken mit zwei Griffen und ist gesperrt. Das gilt für beide Stellen (Einfach-Ansicht und Seitenleiste). Rechtsklick öffnet „Mit Macro verbinden“. Die Filterkurve muss den wirksamen Wert zeigen.
- **Würfel:** Ist der Filter-Slot **nicht** gesperrt, löst der Wurf die Bindung (sonst wäre die gewürfelte Resonanz wirkungslos). Ist er gesperrt, bleibt sie, mit Macro-Name und Wert. „Verändern“ darf eine gebundene Resonanz nicht anstoßen. Im Entwurf ist nur das Lösen gebaut.

## Preis

- Eine neue Format-Nummer.
- Die Resonanz selbst kannst Du nicht automatisieren, nur das Macro.
- Ein Sonderfall neben den Effekten. Sauberer wäre, die Effekt-Bindung zu einer „Bindung an eine Einstellung“ zu verallgemeinern.

## Was Du beim Hören wissen solltest

- Die Resonanz wirkt **fast nur oben**: Bei einem gehaltenen Ton steigt die betonte Frequenz von 0 bis 0,8 um etwa 14 dB, von 0,8 bis 1 um weitere 20 dB. Ein Macro von 0 bis 1 fühlt sich deshalb lange zahm an und wird am Ende plötzlich scharf. Möglich wäre später eine Kennlinie für diese Bindung.
- Viel Resonanz macht Spitzen lauter (hier bis etwa +13 dB Spitzenpegel), die empfundene Lautheit steigt bei Musik nur wenig. Einen Pegelausgleich gibt es nicht.
- Bei Säure (Preset steht schon auf 0,86) ist der Unterschied klein. Bei Bass, Pad und Zupfton ist er deutlich.

## Alternativen

1. **Resonanz an einen Pool-Regler hängen** (z. B. `k6`), das Macro dreht den Regler wie gewohnt. Vorteil: in der DAW direkt automatisierbar. Preis: ein neuer Begriff „Regler steuert eine Einstellung“, ein Pool-Regler ist belegt, trotzdem Format 5.
2. **Resonanz als eigene Formel** im Filter-Slot (Hüllkurve, Anschlag, alles möglich). Vorteil: am mächtigsten. Preis: deutlich größer (Sprache, Spec, Oberfläche, Rechenkosten, Würfel).

## Offene Fragen an Dich

1. Willst Du das überhaupt (nach dem Hören)?
2. Reicht die gerade Kennlinie, oder soll der Macro-Weg oben gespreizt werden?
