# Spezifikation Patch-Dateiformat v1.0 (`.sqnpatch`)

**Status:** Phase-1-Teil: Entwurf, vom Hauptthread nach Maxx' Vorgabe entschieden (20.12.2026). Teil 1.1.0 (Morph, XY): freigegeben von Maxx am 20.12.2026.
**Dokument-Version:** 1.4.2 (29.12.2026, nur redaktionelle Korrektur: Angaben an den Stand des Codes angeglichen, keine Regel geändert); 1.4.1 (24.12.2026, Einstellung `start_phase`, Format 5, von Maxx nach dem Hören entschieden); 1.4.0 (24.12.2026, Macro-Bindung an die Filter-Resonanz, Format 5, von Maxx nach dem Hören entschieden); 1.3.0 (23.12.2026, Baustein-Kopien im Patch, Format 4, nach der freigegebenen `SPEC-bausteine-v0.1.md`, Abschnitte 7 und 8); 1.2.2 (21.12.2026, Macro-Bindung an Effekt-Regler, Format 3, von Maxx entschieden); 1.2.1 (21.12.2026, Abschnitt 3b Knotenlage im Canvas, freigegeben von Maxx am 21.12.2026); 1.2.0 (21.12.2026, Effekte, Format 3, freigegeben von Maxx am 21.12.2026 mit `SPEC-effekte-v1.0.md`); 1.1.0 (20.12.2026, für Phase 2, freigegeben von Maxx am 20.12.2026). Das ist die Version dieser Spezifikation; die Zahl `formatVersion` in der Datei ist ein anderer Zähler und steht in Abschnitt 5.
**Format-Version:** 1 (bisher), **2** (nur Patches mit Morph-Knoten, XY oder Macro-Bindung, Abschnitt 3a) **3** (nur Patches mit Effekten oder mit einer Macro-Bindung an einen Effekt-Regler, Abschnitt 3a und 5) **4** (nur Patches, deren Formeln einen Baustein aufrufen, Abschnitt 3c) und **5** (nur Patches, in denen ein Macro die Filter-Resonanz steuert oder der Beginn der Schwingung wechselt, Abschnitt 3 und 5). **Sprachversion:** 1, oder 2 nur, wenn eine Formel die neuen Namen benutzt (Abschnitt 5, `SPEC-formelsprache-v2.0.md`).
Code: `core/include/sqn/patch_file.h`, `json.h`. Tests: `core/tests/patch_test.cpp`. Fehlerkatalog: `SQN-F001` bis `SQN-F016` (Bausteine: `SQN-B`, `SQN-P042` bis `P044`, `SQN-C028` bis `C030`).

## 1. Wofür das Format da ist

Eine Datei, ein Format, überall: die Patch-Datei, der Zustand im VST3, im AU und in der Standalone-App, Presets im Repository und das, was ein MCP-Client liest und schreibt. **Warum eins:** Jedes zweite Format wäre eine zweite Fehlerquelle und ein zweiter Migrationspfad.

## 2. Grundentscheidungen und warum

| Entscheidung | Warum |
| --- | --- |
| **UTF-8 JSON**, lesbar eingerückt, feste Schlüsselreihenfolge, ein Slot pro Zeile | Presets liegen in git: Änderungen müssen als Zeilen-Diff lesbar sein. MCP-Clients und Menschen können Patches ohne Werkzeug lesen und schreiben. |
| Dateiendung `.sqnpatch` | Eindeutig, vom Betriebssystem zuordenbar. |
| **Plugin-Zustand = dieselben Bytes**, ohne eigenen Vorspann | Hosts speichern einen undurchsichtigen Block. Das JSON beginnt mit `{` und enthält Format und Version selbst; ein zusätzlicher Binär-Vorspann (Magic, Länge) würde nur eine zweite Versionsangabe schaffen. Zusätze fürs Plugin (z. B. Fenstergröße) kommen später als optionale Felder, die alte Versionen mit Warnung ignorieren. |
| Einstellungen **mit stabilem Namen**, nicht mit Nummer | Neue Einstellungen (zum Beispiel `master_gain_db`) brauchen keine neue Format-Version, und die Reihenfolge der Aufzählung im Code darf sich ändern. |
| **Eigener strenger JSON-Leser** statt Bibliothek | Die Eingabe ist nicht vertrauenswürdig (Dateien, MCP, Host). Wir brauchen harte Grenzen, doppelte Schlüssel als Fehler, geprüftes UTF-8 und Fehlerpositionen für den Fehlerkatalog. Das sind rund 300 Zeilen, werden mit dem Rest des Kerns gefuzzt und bringen keine neue Lizenz ins Projekt (nichts in `THIRD_PARTY_LICENSES.md`). |
| Zahlen: **kürzeste Schreibweise, die bitgleich zurückgelesen wird**, immer mit Punkt | Speichern, Laden, Speichern muss byte-identisch sein, und der Klang nach dem Laden bitgleich. Die Zahlen werden unabhängig von der Spracheinstellung des Rechners geschrieben und gelesen. |

## 3. Aufbau

Oberste Ebene (feste Reihenfolge beim Schreiben, beim Lesen egal):

| Feld | Typ | Pflicht | Bedeutung |
| --- | --- | --- | --- |
| `format` | Text `"sqn-patch"` | ja | Erkennt SQN-Dateien. |
| `formatVersion` | ganze Zahl ab 1 | ja | Version dieses Formats. |
| `languageVersion` | ganze Zahl ab 1 | ja | Nach welcher Formelsprache die Formeln gelesen werden. |
| `name` | Text, bis 64 Zeichen | nein (leer) | Patch-Name. |
| `meta` | Objekt | nein | Freier Text, wird nie ausgeführt: `author` (64), `description` (1024, darf Zeilenumbrüche haben), `licence` (64), `tags` (Liste, höchstens 16 Texte zu je 32 Zeichen). Es wird nur geschrieben, was nicht leer ist. |
| `settings` | Objekt | nein | Zahlen nach Namen: `unison`, `unison_detune_cents`, `unison_width`, `filter_resonance`, `polyphony`, `voice_mode`, `glide_time`, `pitch_bend_range`, `tuning_a4`, `filter_type`, `master_gain_db`, `limiter_ceiling_db`, `patch_gain_db` (Pegel-Angleichung des Presets, −24 bis +24 dB, Standard 0, nicht automatisierbar), `scale`, `scale_root` (Note-Index, siehe SPEC Formelsprache 1.0.7), `start_phase` (Beginn der Schwingung: 0 = gleich, 1 = wechselnd, Standard 0, nur 0 oder 1, nicht automatisierbar, SPEC Formelsprache; **nur geschrieben, wenn er 1 ist**, ab Format 5), die 19 Effekt-Einstellungen (`chorus_on`, `chorus_mix`, `chorus_rate_hz`, `chorus_depth`, `delay_on`, `delay_mix`, `delay_sync`, `delay_time_ms`, `delay_note`, `delay_feedback`, `delay_pingpong`, `delay_lowcut_hz`, `delay_highcut_hz`, `reverb_on`, `reverb_mix`, `reverb_decay_s`, `reverb_damping`, `reverb_predelay_ms`, `reverb_quality`; Bereiche und Standardwerte in `SPEC-effekte-v1.0.md`, Abschnitt 3; **nur geschrieben, wenn sie vom Standard abweichen**, ab Format 3), `limiter` (Ausgangs-Limiter, 1 = an, 0 = aus, Standard 1, nur 0 oder 1, nicht automatisierbar, siehe SPEC Formelsprache 1.0.8; wird beim Speichern **nur geschrieben, wenn er aus ist**, damit Dateien mit Limiter an unverändert bleiben), später weitere. Fehlt eine, gilt ihr Standardwert. Bereiche wie in den Befehlen; ganzzahlige Einstellungen müssen ganze Zahlen sein. |
| `slots` | Liste, höchstens 8 | ja | Ein Objekt pro Slot, in Reihenfolge von links (s1) nach rechts. |
| `blocks` | Objekt | nein | Kopien der benutzten Bausteine, siehe Abschnitt 3c (ab Format 4). |
| `knobs` | Objekt | nein | Nur Regler, die nicht „0, Standard 0, ohne Namen“ sind. Schlüssel `k1` bis `k64`. |
| `macros` | Objekt | nein | Wie `knobs`, Schlüssel `m1` bis `m8`, Werte 0 bis 1. |
| `morphs` | Objekt | nein | Morph-Knoten `morph1` bis `morph4`, siehe Abschnitt 3a (ab Format 2). |
| `xy` | Objekt | nein | XY-Pad: Position und Ecken A bis D, siehe Abschnitt 3a (ab Format 2). |
| `macroBindings` | Liste | nein | Regler (ab Format 2), Effekt-Regler (ab Format 3) und die Filter-Resonanz (ab Format 5), die ein Macro steuert, siehe unten bei „Macro-Bindung“. |
| `layout` | Objekt | nein | Lage der Knoten im Canvas, siehe Abschnitt 3b (jedes Format). |
| `bindings` | Liste | nein | Konstanten, die an Regler gebunden sind. |

**Slot:** `id` (stabile Zahl 1 bis 1 000 000 000, bleibt beim Verschieben, **Pflicht**, weil Bindungen und Tonhöhen-Quellen darauf zeigen), `role` (`osc`, `pitch`, `amp`, `filter`, `shaper`, `gate`, `note_index`; **Pflicht**), `formula` (Text, **Pflicht**, auch mit Fehlern erlaubt: sie werden beim Kompilieren gemeldet, nicht beim Laden), `name` (nur wenn nicht leer), `pitchSource` (Slot-`id`, nur Osc, fehlt = 0), `oversample` (0 = automatisch, 1, 2, 4, 8; fehlt = 0), `adaa` (`false`; fehlt = `true`), `bypass` (`true` = Slot aus; fehlt = `false`; der Schreiber schreibt es nur, wenn der Slot aus ist; optionales Feld **ohne Formatversionssprung**, ältere Dateien laden mit allen Slots an, ein falscher Typ ist `SQN-F013`; Bedeutung: SPEC-formelsprache „Slot aus (Bypass)“; **Entschieden (Maxx, 21.12.2026)**: Feld und Name `bypass`).

**Regler/Macro:** `{"value": x, "default": y, "min": a, "max": b, "name": "…"}`. Der Schreiber schreibt `value` und `default` immer, `min` und `max` nur bei Reglern mit einem anderen Bereich als 0 bis 1 (Macros haben immer 0 bis 1 und kein `min`/`max`), `name` nur wenn nicht leer. Beim Lesen nimmt ein fehlendes von `value`/`default` den Wert des anderen, beide fehlen = 0. **Fehlen `min` und `max` bei einem Regler** (handgeschriebene Datei), wählt SQN einen runden Bereich, der Wert und Standard enthält (wie beim Übernehmen einer Zahl aus der Formel, `rangeFor`). Regler-Grenzen: −1 000 000 bis 1 000 000, `min` < `max`, Wert und Standard liegen im Bereich (sonst `SQN-C011`/`SQN-C022`), Name bis 14 Zeichen. Gespeichert ist genau ein Name; dass die englische Oberfläche mitgelieferte Namen übersetzt anzeigt, ändert die Datei nicht (`SPEC-presetverwaltung` 3a). **Warum der Bereich in der Datei steht:** Der Host sieht Regler als 0..1 und bildet linear auf `min`..`max` ab; ohne Bereich würde dieselbe Datei in der Automation anders klingen.

**Bindung:** `id`, `slot` (Slot-`id`), `ordinal` (die wievielte Zahl der Formel, von 0 links nach rechts; **65536 + `id`** heißt: die Zahl ist aus der Formel verschwunden, die Bindung bleibt „hängend“, damit keine Automation still verloren geht), `knob` (Text `"k1"` bis `"k64"`).

**Macro-Bindung (Format 2, neu mit Phase 2 Paket 5):** `{"knob": "k3", "macro": "m1", "min": 0, "max": 1}`. Der Regler liest dann `min + m · (max − min)` (`m` = Wert des Macros), sein eigener Wert zählt nicht, solange die Bindung besteht. Höchstens eine Bindung je Regler, ein Macro darf viele Regler steuern; `min` und `max` liegen zwischen −1 000 000 und 1 000 000 (in beliebiger Reihenfolge: `min` > `max` dreht die Richtung um); falsche Namen sind `SQN-F014`. Geschrieben wird die Liste nur, wenn sie nicht leer ist, sortiert nach Regler. Beim Lesen ist die Reihenfolge egal; ein doppelter Regler ist `SQN-F014`. **Warum Format 2:** Ein älteres Programm würde die Bindung ignorieren und den Regler mit seinem eigenen Wert spielen: der Klang änderte sich (wie bei Morph). **Warum `min` und `max` in Reglereinheiten:** Der Ring in der Oberfläche zeigt denselben Bereich wie der Regler, und die Datei sagt, was der Regler wirklich liest. **Warum eine eigene Liste und nicht in `knobs`:** Die Bindung gehört zum Patch (Macros sind je Preset benannt und gebunden), nicht zum Wert des Reglers; so bleibt `knobs` für Host und Automation unverändert.

**Macro-Bindung an Effekt-Regler (Format 3, neu mit 1.2.2, Entschieden von Maxx am 21.12.2026):** Ein Eintrag in derselben Liste `macroBindings`, aber mit dem Feld `"setting"` (dem Schlüssel aus `settings`, Spec Effekte, Abschnitt 3) statt `"knob"`: `{"setting": "delay_lowcut_hz", "macro": "m1", "min": 20, "max": 1000}`. `min` und `max` liegen im Bereich des Reglers (sonst `SQN-F014`) und dürfen vertauscht sein. Die Bedeutung ist die der Regler-Bindung: der Effekt-Regler liest `min + m · (max − min)` (bei den zwei Hz-Reglern geometrisch: `min · (max / min)^m`), gerundet bei Schaltern und Auswahlen; sein eigener Wert in `settings` zählt nicht, solange die Bindung besteht, bleibt aber erhalten. Höchstens eine Bindung je Regler; ein Eintrag hat `setting` **oder** `knob`, nicht beide; unbekannter Schlüssel, doppelter Regler, falsches Macro: `SQN-F014`. Geschrieben werden die Regler-Bindungen zuerst (nach Regler sortiert), dann die Effekt-Bindungen (in der Reihenfolge der Tabelle der Effekte). **Warum Format 3 ohne eigenen Zähler:** Das neue Feld erscheint nur in Dateien, die ohnehin Effekte nutzen können; ein Programm, das Format 3 kennt, kennt auch dieses Feld. Ein Programm mit Format 1 oder 2 würde die Bindung nicht ignorieren können, ohne dass der Klang sich ändert (der Regler spielte seinen eigenen Wert), deshalb gilt wie bei den Effekten: **Format 3, und zwar immer, sobald so ein Eintrag vorkommt**, auch wenn alle Effekt-Einstellungen Standard sind; ein älteres Programm lehnt die Datei dann mit `SQN-F010` ab, statt falsch zu klingen. Eine neue Format-Nummer (4) war nicht nötig, weil Format 3 noch nicht freigegeben ist (nur Vorschauen) und nach keinem Programm geladen wird, das die Datei falsch läse. Ein Eintrag mit `"setting"` in einer Datei mit Format 1 oder 2 ist ein Fehler (`SQN-F014`).

**Macro-Bindung an die Filter-Resonanz (Format 5, Entschieden von Maxx am 24.12.2026, nach dem Hören):** Ein Eintrag in `macroBindings` mit `"setting": "filter_resonance"`: `{"setting": "filter_resonance", "macro": "m1", "min": 0.1, "max": 0.85}`. Die Resonanz liest dann `min + m · (max − min)` (gerade Linie ohne Kennlinie, `m` = Wert des Macros). `min` und `max` liegen zwischen 0 und 1 und dürfen vertauscht sein. Der eigene Wert in `settings` zählt nicht, solange die Bindung besteht, bleibt aber gespeichert und gilt wieder nach dem Lösen. Höchstens ein solcher Eintrag; außerhalb des Bereichs, falsches Macro, doppelt oder in einer Datei mit Format 2 bis 4: `SQN-F014`. Geschrieben wird er nach den Regler-Bindungen und vor den Effekt-Bindungen. **Kein neuer Host-Parameter:** Die DAW automatisiert das Macro. **Klang:** Der Wert gleitet mit 10 ms (wie die Morph-Positionen), damit Sprünge nicht knacken, und wirkt auch auf gehaltene Noten. **Warum Format 5:** Ein älteres Programm ließe die Bindung weg und spielte die eigene Resonanz, der Patch klänge anders; darum lehnt es die Datei mit `SQN-F010` ab. Jeder Patch ohne diese Bindung wird Byte für Byte wie bisher geschrieben und klingt bitgleich.

**Regel „fehlt = Standard“:** Alles Optionale wird nur geschrieben, wenn es vom Standard abweicht. **Warum:** kürzere Dateien, kleinere Diffs, und neue optionale Felder ändern alte Dateien nicht.

**Würfel:** Dazu kommen die optionalen Felder `dice` (Herkunft des letzten Wurfs) und `locks` (Sperren) auf oberster Ebene, siehe Abschnitt 6a (jedes Format).

## 3a. Morph-Knoten und XY-Pad (Format 2, neu in 1.1.0)

Regeln der Knoten: `SPEC-formelsprache-v1.0.md`, Abschnitt „Morph-Knoten und XY-Pad (1.1.0)“. Hier nur, wie sie in der Datei stehen. Alle Felder sind optional; ein Patch ohne Knoten hat keines davon.

**Quelle eines Eingangs** ist ein Objekt `{"slot": 3}` (Slot-`id`, **nicht** die Position, damit Verschieben nichts bricht) oder `{"morph": 1}` (Knoten `morph1`).

**`morphs`:** Schlüssel `morph1` bis `morph4`, unbekannte Schlüssel sind ein Fehler (`SQN-F014`, wie bei `knobs`: ein Tippfehler würde sonst eine Automation still verlieren). Je Knoten:

| Feld | Typ | Pflicht | Bedeutung |
| --- | --- | --- | --- |
| `a`, `b` | Quelle | ja | Die zwei Eingänge. |
| `method` | `"crossfade"` oder `"params"` | nein (`crossfade`) | Verfahren. |
| `mix` | `"auto"`, `"linear"`, `"equal_power"` | nein (`auto`) | Mischart; bei `params` ohne Wirkung und wird nicht geschrieben. |
| `pos` | Regler-Objekt (wie Macro: `value`, `default`, `name`) | nein (0, Standard 0) | Morph-Position 0 bis 1; Host-Parameter `morph1` bis `morph4`. |
| `control` | Text | nein | Steuerformel (Control-Rate, Grenzen wie ein Slot); ersetzt `pos`. Fehler werden beim Kompilieren gemeldet, nicht beim Laden. |

**`xy`:** `x`, `y` (Regler-Objekte, Standard und Wert 0,5), `a`, `b`, `c`, `d` (Quellen, **entweder alle vier oder keine**, sonst `SQN-F014`), `mix` wie oben. Ein Pad ohne Ecken speichert nur die Position (die Formeln lesen `xy_x`, `xy_y`); auch das ist Format 2, weil ein älteres Programm diese Namen nicht kennt.

**Prüfung beim Laden** (`validateDocument`, Fehler `SQN-C025` und `SQN-C026`): Quelle zeigt auf einen Slot oder Knoten, den es nicht gibt; ein Knoten liest sich selbst oder einen Knoten mit höherer Nummer. Die Regeln, die erst der Compiler prüft (gleiche Einheit, gleiche Form, Vorwärtsregel, `SQN-P036` bis `SQN-P038`), sind wie Formelfehler **Warnungen des Slots/Knotens, kein Ladefehler**: der Patch lädt, der Knoten liefert 0. **Warum:** Dasselbe wie bei Formeln: eine halbfertige Datei soll sich öffnen und reparieren lassen.

Beispiel (Herzschlag in Slot 1, Sirene in Slot 2, Slot 3 liest den Morph):

```json
{
  "format": "sqn-patch",
  "formatVersion": 2,
  "languageVersion": 1,
  "name": "heart-to-siren",
  "slots": [
    {"id": 1, "role": "osc", "formula": "sin(tau * ph)"},
    {"id": 2, "role": "osc", "formula": "tri(ph)"},
    {"id": 3, "role": "osc", "formula": "morph1"}
  ],
  "morphs": {
    "morph1": {"a": {"slot": 1}, "b": {"slot": 2}, "pos": {"value": 0.25, "default": 0, "name": "Morph"}}
  }
}
```

**Standardwerte und „fehlt = Standard“:** Fehlt `method`, `mix`, `pos` oder `control`, gilt der Standard und der Schreiber schreibt das Feld nicht. Ein Knoten wird geschrieben, sobald er existiert (er ist durch `a` und `b` definiert, auch bei Position 0).

## 3b. Knotenlage im Canvas (neu in 1.2.1, Paket 8)

**Status:** Freigegeben (Maxx, 21.12.2026). Die Entscheidung selbst (Lage wird im Patch gespeichert) steht in SPEC-oberflaeche, Entscheidung 4.

Feld `layout` (optional): ein Objekt, ein Eintrag pro Knoten, jeweils `[x, y]` in Canvas-Einheiten (keine Pixel; Zoom und Verschiebung der Ansicht gehören nicht zum Patch). Schlüssel: `slot<id>` (die Slot-`id`, **nicht** die Position, damit Verschieben der Slots die Lage nicht ändert), `morph1` bis `morph4`, `xy`, `m1` bis `m8`, `out` (der Ausgang). Beispiel:

```json
  "layout": {
    "slot1": [0, 96],
    "slot3": [328, 140],
    "out": [1320, 96]
  },
```

* **Keine neue Format-Version.** Das Feld ändert den Klang nicht; ein älteres Programm ignoriert es mit Warnung `SQN-F015` (Abschnitt 6) und zeigt die Knoten an ihren Standardplätzen. Ein Patch ohne `layout` wird Byte für Byte wie bisher geschrieben, **alle mitgelieferten Presets und Archivdateien bleiben unverändert**.
* **Fehlt ein Eintrag,** steht der Knoten an seinem Standardplatz (Slots von links nach rechts in der Reihenfolge der Nummer, Makros darüber, Morph-Knoten und Pad in einer eigenen Spalte hinter dem Slot, den sie zuletzt lesen, Ausgang rechts). Geschrieben werden nur Knoten, die der Nutzer verschoben hat. **Warum:** kleine Diffs, und ein neuer Slot bekommt von selbst einen sinnvollen Platz.
* **Prüfung beim Laden:** ein anderer Schlüssel als oben, eine Slot-`id`, die es nicht gibt, ein Wert, der keine Liste aus zwei Zahlen ist, oder eine Zahl mit Betrag über 100 000 ist `SQN-F014` (bzw. `SQN-F013` bei falschem Typ). **Warum streng:** wie bei `knobs`: ein Tippfehler soll auffallen. Die Lage von Slots, die der Nutzer gelöscht hat, wird nicht geschrieben (im Speicher bleibt sie für Rückgängig).
* Die Lage ist Teil des Patches und damit des Rückgängig-Verlaufs (Befehl `SetNodePos`, ein Schritt je Ziehen).

## 3c. Baustein-Kopien (Format 4, neu in 1.3.0)

Regeln der Bausteine: `SPEC-bausteine-v0.1.md`, Abschnitte 4, 7 und 8. Hier nur, wie die Kopie in der Datei steht. Sie steht zwischen `slots` und `knobs`, ein Baustein pro Zeile, sortiert nach Name:

```json
  "blocks": {
    "heartbeat": {"version": 1, "params": ["rate", "width"], "formula": "gauss(wrapdist(t * rate, 0.1), width) + 0.7 * gauss(wrapdist(t * rate, 0.32), width * 1.2)", "maxFrequencyHz": 400, "roles": ["amp"]}
  },
```

| Feld | Typ | Pflicht | Bedeutung |
| --- | --- | --- | --- |
| Schlüssel | Name des Bausteins | ja | Kleinbuchstaben, Ziffern, `_`, beginnt mit einem Buchstaben, 2 bis 24 Zeichen. |
| `version` | ganze Zahl ab 1 | ja | Version des Bausteins, aus der die Kopie stammt. |
| `params` | Liste aus höchstens 8 Namen | ja | Die Argumente in der Reihenfolge des Aufrufs. |
| `formula` | Text, bis 4096 Zeichen | ja | Die Formel des Bausteins. |
| `maxFrequencyHz` | Zahl 0 bis 1 000 000 | ja | Für die Rechenrate (Baustein-Spezifikation, Abschnitt 4). |
| `roles` | Liste von Rollen wie bei `role` | nein (alle) | Rollen, in denen der Aufruf gilt. Damit meldet SQN die falsche Rolle auch ohne die Bibliothek. |

* **Gerechnet wird immer mit der Kopie,** nie mit der Bibliothek. Eine geänderte oder fehlende Datei in der Bibliothek ändert den Klang eines gespeicherten Patches nicht. Beim Laden holt SQN nichts aus der Bibliothek.
* **Gespeichert werden nur benutzte Kopien** (eine Slot-Formel ruft den Namen auf). Eine unbenutzte Kopie in einer Datei (von Hand geändert) wird schon beim Laden verworfen, damit Speichern und Laden dasselbe Dokument ergeben. Ruft keine Formel einen Baustein auf, ist die Datei Format 1 bis 3 wie bisher, **Byte für Byte**. In einer Datei mit Format 1 bis 3 ist `blocks` ein unbekanntes Feld (`SQN-F015`).
* **Prüfung beim Laden:** Form und Größen (falscher Typ `SQN-F013`, fehlendes Feld `SQN-F012`, Wert außerhalb der Grenzen oder mehr als 32 Bausteine `SQN-F014`/`SQN-C`), Zusatzfelder `SQN-F015`. Ob die Formel der Kopie gültig ist, prüft wie bei jeder Formel erst der Compiler: **Die Datei lädt, der Slot mit dem Aufruf meldet `SQN-P043`** (mit der ID des eigentlichen Fehlers), und die Kopie bleibt beim Speichern erhalten. Die Kopie durchläuft dieselbe Prüfung wie eine Baustein-Datei: Parser, Prüfer, Grenzen des Slots, Kostenregel; sie darf weder Regler, Macros, andere Slots noch Bausteine lesen.

## 4. Vollständiges Beispiel (Referenz-Patch Kick, so schreibt es SQN)

```json
{
  "format": "sqn-patch",
  "formatVersion": 1,
  "languageVersion": 1,
  "name": "kick",
  "settings": {
    "unison": 1,
    "unison_detune_cents": 0,
    "unison_width": 0,
    "filter_resonance": 0.2,
    "polyphony": 16,
    "voice_mode": 0,
    "glide_time": 0,
    "pitch_bend_range": 2,
    "tuning_a4": 440,
    "filter_type": 0,
    "master_gain_db": -6.020599913279624,
    "limiter_ceiling_db": -1,
    "patch_gain_db": 0,
    "scale": 0,
    "scale_root": 0
  },
  "slots": [
    {"id": 1, "role": "pitch", "formula": "k2 * exp(-(t * k3)^2)"},
    {"id": 2, "role": "amp", "formula": "exp(-t * k4) * (gate + (1 - gate) * exp(-t_off * 60))"},
    {"id": 3, "role": "osc", "formula": "sin(tau * ph)", "pitchSource": 1},
    {"id": 4, "role": "shaper", "formula": "tanh(k1 * s3) / tanh(k1)", "oversample": 2}
  ],
  "knobs": {
    "k1": {"value": 3, "default": 3, "min": 0, "max": 10},
    "k2": {"value": 36, "default": 36, "min": 0, "max": 100},
    "k3": {"value": 25, "default": 25, "min": 0, "max": 100},
    "k4": {"value": 7, "default": 7, "min": 0, "max": 10}
  },
  "macros": {},
  "bindings": []
}
```

Alle Felder in Benutzung: siehe `core/tests/patch-archive/v1/rich.sqnpatch` (Meta, Namen, Bindungen, Macros, Sonderzahlen).

## 5. Versionen und Migration

* **Neuere `formatVersion` als SQN kennt:** Fehler `SQN-F010`, es wird nichts geladen. **Warum:** Lüde SQN die Datei trotzdem, ginge beim nächsten Speichern still etwas verloren.
* **Ältere Version:** Die Datei wird beim Laden Schritt für Schritt umgestellt (Version n → n+1), mit einer eigenen Funktion je Schritt (`Migration` in `patch_file.h`). Ist ein Schritt nicht vorhanden: `SQN-F009`. Schlägt einer fehl: `SQN-F016`. Die Originaldatei wird nie verändert. Der Mechanismus ist mit einer erfundenen Version 0 getestet.
* **Migration 1 → 2 (neu in 1.1.0):** Version 2 ist Version 1 **plus optionale Felder** (`morphs`, `xy`). Die Migration ändert deshalb **nichts**: Sie hebt nur die Nummer, es wird nichts hinzugefügt oder umgerechnet. Jeder Patch der Version 1 lädt dadurch unverändert und klingt bitgleich (Test: alle Dateien in `patch-archive/v1/` mit unverändertem Render-Hash).
* **Welche Version wird geschrieben (geändert in 1.1.0, Entscheidung 10 der Formelsprache-Spezifikation):** nicht mehr „immer die aktuelle“, sondern die **kleinste Version, die den Patch ausdrückt**: Format 2 nur, wenn `morphs`, `xy` oder `macroBindings` vorkommen (Format 3 und 4: siehe unten) (`xy` wird nur geschrieben, wenn Position oder Ecken vom Standard abweichen), sonst Format 1. **Warum:** (a) Alle bisherigen Presets und Archivdateien bleiben beim erneuten Speichern Byte für Byte gleich (die Regel „Speichern, Laden, Speichern ist byte-identisch“ gilt weiter), und (b) ein Patch ohne Morph lässt sich weiter in älteren Programmen öffnen.
* **Warum Format 2 und nicht nur ein Zusatzfeld:** Die Regel unten („Zusätze steigen nicht“) setzt voraus, dass ein älteres Programm das Feld **ohne Klangänderung** ignorieren kann. Ein Patch mit Morph klänge in einem 1.0-Programm anders (der Knoten fehlt), und beim Speichern ginge er verloren. Darum liest ein 1.0-Programm Format 2 als „neuer als ich“ (`SQN-F010`, nichts wird geladen). Die Datenschutzregel in Abschnitt 7 schützt dann die Bytes.
* **Migration 2 → 3 (neu in 1.2.0, Paket 11):** Version 3 ist Version 2 **plus Effekt-Einstellungen** in `settings`. Die Migration ändert **nichts**, sie hebt nur die Nummer. Jeder Patch der Versionen 1 und 2 lädt unverändert; die Effekte sind aus, der Klang ist bitgleich.
* **Format 3 nur bei Effekten:** SQN schreibt Version 3 genau dann, wenn **irgendeine** der 19 Effekt-Einstellungen vom Standard abweicht (auch ein Regler bei ausgeschaltetem Effekt). Sonst bleibt es bei 1 oder 2. **Warum:** Ein Programm ohne Effekte würde den Hall weglassen und ihn beim Speichern verlieren; darum liest es Format 3 als „neuer als ich“ (`SQN-F010`). Patches ohne geänderte Effekt-Einstellung bleiben Byte für Byte gleich.
* **Migration 3 → 4 (neu in 1.3.0):** Version 4 ist Version 3 **plus `blocks`**. Die Migration ändert **nichts**.
* **Format 4 nur bei Bausteinen:** SQN schreibt Version 4 genau dann, wenn eine Slot-Formel einen Baustein aufruft, dessen Kopie im Patch steckt. Ein älteres Programm kennt den Aufruf nicht und würde die Kopie beim Speichern verlieren; darum lehnt es die Datei mit `SQN-F010` ab.
* **Migration 4 → 5 (neu in 1.4.0):** Version 5 ist Version 4 **plus der Eintrag `filter_resonance`** in `macroBindings` **und die Einstellung `start_phase`** (1.4.1). Die Migration ändert **nichts**.
* **Format 5 nur bei Bedarf:** SQN schreibt Version 5 genau dann, wenn ein Macro die Filter-Resonanz steuert **oder** `start_phase` 1 ist. Ein älteres Programm spielte einen Patch mit wechselndem Beginn sonst mit gleichem Beginn; darum lehnt es die Datei mit `SQN-F010` ab.
* **`languageVersion` 2** (Sprache 2, `SPEC-formelsprache-v2.0.md`, Abschnitt 9): wird nur geschrieben, wenn eine Formel, eine Steuerformel oder eine **benutzte** Baustein-Kopie einen der neuen Namen aufruft, sonst bleibt es bei 1. In einer Datei mit `languageVersion` 1 bleiben die neuen Namen unbekannt, auch in Baustein-Kopien (der Slot meldet `SQN-P043` mit `SQN-P015`), bis eine neue oder geänderte Formel sie benutzt.
* **Neue `languageVersion`:** Fehler `SQN-F011`.
* **Wann steigt `formatVersion`?** Nur bei einer Änderung, die alte Programme falsch lesen würden (Feld umbenannt, Bedeutung geändert, Pflichtfeld neu) **oder die ein älteres Programm nicht ohne Klangänderung ignorieren kann** (Morph, XY, seit 1.1.0). **Zusätze**, die den Klang nicht ändern (neues optionales Feld wie Meta, neue Einstellung mit Standardwert), steigen **nicht**: ältere Programme ignorieren sie mit Warnung.
* **Archiv:** `core/tests/patch-archive/v1/` enthält die ersten Version-1-Dateien samt `manifest.txt` (Dateiname und Render-Hash). Der Test lädt **jede** Datei dort. Dateien werden nie gelöscht oder geändert; eine neue Format-Version bekommt einen Ordner `v2/` und ändert `v1/` nicht. `v2/` enthält mit 1.1.0 die ersten Morph- und XY-Dateien samt `manifest.txt`; `v3/` enthält mit 1.2.0 einen Kick mit allen drei Effekten (`effects-all-on.sqnpatch`); der Test lädt jeden Ordner (`v1/` bis `v5/` und `lang2/`) und prüft den Render-Hash (er deckt nur die Stimmen ab; die Effekte prüft `sqn_effects_tests`). `v4/` enthält mit 1.3.0 einen Patch mit den drei mitgelieferten Bausteinen (`blocks.sqnpatch`), `v5/` mit 1.4.0 eine Säure-Linie mit gebundener Resonanz (`macro-resonance.sqnpatch`), mit 1.4.1 dazu eine Fläche mit wechselndem Beginn (`start-phase.sqnpatch`). `lang2/` enthält Patches mit Sprachversion 2.

## 6. Unbekannte Felder

Unbekannte Felder (Tippfehler, Zusätze neuerer Version 1-Programme) werden **ignoriert und mit Warnung `SQN-F015` gemeldet**, der Patch lädt trotzdem. Sie werden **nicht aufgehoben**: beim nächsten Speichern fehlen sie. **Warum nicht aufheben:** Das Dokument müsste einen JSON-Baum mitschleppen, den Befehle, Rückgängig und Vergleich nicht kennen; und weil neuere Formate ohnehin abgelehnt werden, geht damit nichts verloren, was ein älteres Programm verstehen könnte. Eigene Notizen gehören nach `meta`. Unbekannte Schlüssel in `knobs`/`macros` (`k65`, `x1`) sind dagegen ein **Fehler** (`SQN-F014`): ein Tippfehler dort würde sonst eine Automation still verlieren.

## 6a. Würfel: `dice` und `locks` (Paket 6)

Regeln des Würfels: `SPEC-wuerfel-v0.1.md`, Abschnitte 7 und 12. Hier nur, wie die beiden Felder in der Datei stehen. Beide sind optional, stehen auf oberster Ebene nach `layout` und vor `bindings`, je eine Zeile:

```json
  "dice": {"version": 1, "type": "bass", "seed": "7K3M9QXD", "mode": "new", "strengthNew": 50, "strengthMutate": 30},
  "locks": {"slots": [2, 5], "knobs": ["k3", "k14"]},
```

| Feld | Typ | Pflicht | Bedeutung |
| --- | --- | --- | --- |
| `dice.version` | ganze Zahl ab 1 | ja | Würfel-Version des letzten Wurfs. Eine höhere als die eigene ist kein Fehler. |
| `dice.type` | `kick`, `bass`, `arp`, `pad`, `stab`, `fx` (`SPEC-wuerfel`, Abschnitt 19) | ja | Stellung des Instrumenttyps. |
| `dice.seed` | 8 Zeichen | ja | Seed (Crockford Base32, ohne Bindestrich). |
| `dice.mode` | `new`, `mutate` | ja | „Neu würfeln“ oder „Mutieren“. |
| `dice.strengthNew`, `dice.strengthMutate` | ganze Zahl 0 bis 100 | nein (50, 30) | Stellung der beiden Stärke-Regler. |
| `locks.slots` | Liste von Slot-`id`s, höchstens 8 | nein | Gesperrte Slots. |
| `locks.knobs` | Liste aus `k1` bis `k64` | nein | Gesperrte Regler. |

* **Keine neue Format-Version,** weil sich der Klang nicht ändert (Regel aus Abschnitt 5, wie bei `layout`). Ein Patch ohne die Felder wird Byte für Byte wie bisher geschrieben. Ein älteres Programm ignoriert sie mit `SQN-F015`; dort gehen die Angaben beim Speichern verloren.
* **Geschrieben** wird `dice` erst nach einem Wurf, `locks` nur mit Inhalt; leere Listen fehlen. Die Sperre eines inzwischen gelöschten Slots wird nicht geschrieben.
* **Prüfung beim Laden:** falscher Typ `SQN-F013`, fehlendes Pflichtfeld in `dice` `SQN-F012`, unbekannter Typ oder Modus, ungültiger Seed, Slot-`id`, die es nicht gibt, doppelter Eintrag oder `k65`: `SQN-F014`. Zusatzfelder `SQN-F015`.

## 7. Laden ist Eingabe von außen

Alles, was geladen wird, gilt als nicht vertrauenswürdig (Datei, MCP, Host-Zustand).

| Grenze | Wert | Warum |
| --- | --- | --- |
| Dateigröße | **1 MiB** (`SQN-F001`) | Der größte gültige Patch: 8 Formeln zu 16 KiB plus Parameter und Meta, auch mit lauter Maskierungen rund 200 KiB. 1 MiB ist fünffach Luft und begrenzt Speicher und Zeit. |
| Verschachtelung | **16 Ebenen** (`SQN-F004`) | Ein Patch braucht 4. |
| Anzahl Werte | **20 000** (`SQN-F005`) | Ein Patch hat unter 2000. Begrenzt Speicher bei bösartigen Listen. |
| Zahl | höchstens 40 Zeichen, endlich (`SQN-F007`) | Kein `1e999`, keine Zahl mit tausend Stellen. |
| Rekursion | keine tiefer als die Verschachtelung | Kein Stapelüberlauf. |

Weitere Regeln (streng nach RFC 8259):

* Keine Kommentare, keine Kommas am Ende, keine Einzelanführungszeichen, kein `NaN`/`Infinity`, keine führenden Nullen, nur `.` als Dezimalzeichen: `SQN-F002` mit Byte-Position.
* **UTF-8 wird geprüft** (keine Überlängen, keine Surrogate, nichts über U+10FFFF): `SQN-F003`. `\u`-Maskierungen müssen gültige Paare sein. Rohe Steuerzeichen in Texten sind verboten, geschrieben werden sie als `\n`, `\t`, `\u00XX`. Ungültige Bytes in Formeln schreibt SQN als U+FFFD, nie als ungültige Datei.
* **Doppelte Schlüssel** im selben Objekt: Fehler `SQN-F006`. **Warum:** Zwei Leser, die sich für verschiedene Einträge entscheiden, wären eine Lücke.
* **BOM:** Ein UTF-8-BOM am Anfang wird ignoriert (Windows-Editoren fügen es ein), SQN schreibt nie eines.
* Jeder Wert läuft durch dieselben Regeln wie die Befehle (`validateDocument`): Bereiche, Namen, Slot-Anzahl, Bindungen. Der erste Fehler wird gemeldet (`SQN-F` für das Format, `SQN-C` für Dokumentregeln). Es gibt keine Ausnahmen nach außen; bei einem Fehler bleibt der aktuelle Patch unverändert.
* **Formeln werden beim Laden synchron kompiliert** (`Session::load`), bevor der erste Audioblock läuft. Eine Formel mit Fehler lädt trotzdem; der Slot fällt auf `0` zurück und `Session::status()` meldet den Fehler.

**Datenschutz bei fehlgeschlagenem Laden (Regel):** Schlägt das Laden eines Zustands fehl (beschädigt, oder von einer neueren SQN-Version, `SQN-F010`/`F011`), bleibt der aktuelle Patch unverändert, **aber `Session::save()` gibt die ungeladenen Bytes unverändert zurück**, bis der Nutzer wirklich etwas ändert (jeder Befehl, Rückgängig/Wiederholen oder ein erfolgreiches Laden). Automation vom Host zählt nicht. **Warum:** Sonst speichert das nächste Projekt-Speichern den Standard-Patch über den echten Patch des Nutzers, und ein Projekt, das mit einer neueren SQN-Version gemacht wurde, verlöre beim Öffnen und Speichern in einer älteren Version seine Daten. Der Fehler wird protokolliert. **Gilt unverändert für Format 2:** Ein 1.0-Programm, das eine Morph-Datei nicht laden kann (`SQN-F010`), gibt beim Speichern die ursprünglichen Bytes zurück. Ebenso bleiben die Bytes erhalten, wenn eine Format-2-Datei in den neuen Feldern ungültig ist (zum Beispiel `{"slot": 99}` ohne Slot 99).

## 8. Fehler-IDs

| ID | Bedeutung |
| --- | --- |
| F001 | Datei zu groß |
| F002 | kein gültiges JSON (Byte-Position) |
| F003 | ungültiges UTF-8 |
| F004 | zu tief verschachtelt |
| F005 | zu viele Werte |
| F006 | doppelter Schlüssel |
| F007 | Zahl zu groß oder zu lang |
| F008 | keine SQN-Patch-Datei |
| F009 | Format-Version ungültig oder kein Weg zur aktuellen |
| F010 | Datei neuer als SQN (auch: Format 2 in einem Programm, das nur Format 1 kennt) |
| F011 | Formelsprache neuer als SQN |
| F012 | Pflichtfeld fehlt |
| F013 | falscher Typ |
| F014 | ungültiger Wert |
| F015 | unbekanntes Feld (**Warnung**, Patch lädt) |
| F016 | Migration fehlgeschlagen |

Texte (DE/EN) und Hilfeseiten: `core/errors/errors_files.json`, erzeugt nach `docs/help/{de,en}/errors/`.

## 9. Programmierschnittstelle

```cpp
std::string serializePatch(const Document&);                 // deterministisch
ParseResult parsePatch(std::string_view bytes);              // {ok, doc, errors, warnings}
CommandResult Session::loadFromBytes(std::string_view, std::vector<Diagnostic>* warnings = nullptr);
std::string Session::save() const;
CommandResult Session::loadState(std::string_view, std::vector<Diagnostic>* warnings = nullptr);  // Plugin und App
std::string Session::saveState() const;
```

Das Plugin (`src/plugin/PluginProcessor.cpp`) ruft `saveState()` in `getStateInformation` und `loadState()` in `setStateInformation` (Nachrichten-Thread; ein leerer Block = neue Instanz, Standard-Patch behalten). Beide arbeiten wie `save()` und `loadFromBytes()`, nur trägt der Zustand zusätzlich das Feld `ai_unreleased`, solange der Schutz vor ungehörten KI-Änderungen an ist (`SPEC-mcp-v0.1.md`); Patch- und Preset-Dateien haben es nie. Nach dem Laden schiebt der Dokument-Listener die geladenen Werte in die Host-Parameter, ohne Undo-Schritt. Die Datei-Auswahl der Oberfläche liest Bytes, ruft `loadFromBytes` und zeigt den Fehler samt Hilfeseite. Details: `core/docs/commands.md`.

## 10. Entscheidungen, die Maxx prüfen sollte

1. Unbekannte Felder verwerfen statt aufheben (Abschnitt 6).
2. Ein einziges Format für Datei und Plugin-Zustand ohne Vorspann (Abschnitt 2).
3. Eigener JSON-Leser statt Bibliothek.
4. Die Grenzen aus Abschnitt 7.
