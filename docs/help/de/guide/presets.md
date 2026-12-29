# Presets: finden, speichern, vergleichen

Ein **Preset** ist ein fertiger Klang zum Spielen. Klick oben auf den Namen: Die Preset-Liste öffnet sich. Die Pfeile ◀ und ▶ daneben gehen durch die Liste, so wie Du sie gerade gefiltert hast.

## Finden

- **Suche** findet Name, Autor, Beschreibung und Tags. Mit Cmd+F springst Du hinein. Die Fundstellen sind markiert. Steht das Wort nicht im Namen, sagt die Zeile, wo es steht.
- **Kategorie**, **Tags**, **Nur Favoriten** und **Werk / Eigene** wirken zusammen.
- Das Herz vor dem Namen merkt ein Preset als Favorit.
- Die Raute hinter einem Namen heißt: Das ist Dein eigenes Preset.
- Die Pfeiltasten gehen durch die Liste und laden gleich. So hörst Du durch, während Du spielst. Ein Doppelklick lädt und schließt die Liste. Esc schließt.

## Speichern und vergleichen

- Ein **Sternchen** hinter dem Namen heißt: Du hast etwas geändert. „Zurück zum Original“ stellt den geladenen Stand wieder her.
- **A** und **B** sind zwei Plätze zum Vergleichen.
- **Speichern** überschreibt nur Deine eigenen Presets. Bei Werks-Presets fragt SQN nach einem neuen Namen.
- Deine Presets liegen im Ordner `Library/Klirrwerk/SQN/Presets` in Deinem Benutzerordner („Mehr“, dann „Ordner öffnen“).
- Dateien mit der Endung `.sqnpatch` kannst Du auch auf das Fenster ziehen. SQN kopiert sie in Deinen Ordner, das Original bleibt.
- Der Master (die Ausgangslautstärke) bleibt beim Wechsel stehen. So vergleichst Du fair.

## Weitere Knöpfe

- **Speichern unter …** sichert den Klang als neues eigenes Preset, mit Name, Kategorie und Tags.
- **Initialisieren** lädt den Ausgangsklang. Rückgängig holt den alten zurück.
- **Mehr**: Umbenennen, Papierkorb, Ordner öffnen, Importieren, als Datei exportieren, Patch-Datei laden, Vorlagen und Instrumente, in der Ansicht Experte auch die Bibliothek.
- In einem DAW-Projekt steckt Dein Klang auch ohne Preset: [In Ableton Live und Logic Pro](daw.md).

## Was beim Schließen verloren geht

Ein Preset zu wechseln fragt nicht nach. **Rückgängig** holt Deinen Stand zurück, auch die Änderungen, die Du nicht gespeichert hast. Dieser Verlauf lebt nur, solange das Projekt oder die App offen ist. Nach dem Schließen sind er und die Plätze A und B weg. Gespeichert bleibt im Projekt nur der Klang, den Du hörst. Willst Du einen Stand behalten, speichere ihn als Preset.

## Automation beim Preset-Wechsel

- Ein Preset zu laden ändert die Regler. Steht Deine Spur in der DAW auf **Schreiben** (Latch oder Touch), kann die DAW diese Sprünge als Automation aufzeichnen. Stell die Spur vorher auf Lesen.
- Vorhandene Automation gewinnt wieder, sobald sie den Wert das nächste Mal bewegt.
- Die Namen der Regler gehören zum Preset. Automation auf `k3` steuert nach dem Wechsel also etwas anderes. Gleich bleiben nur die Macros `m1` bis `m8`.
- In der DAW-eigenen Preset-Auswahl stehen nur die Werks-Presets.
