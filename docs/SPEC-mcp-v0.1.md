# Spezifikation MCP-Server v0.1

**Status: Entwurf, nicht freigegeben.** Phase 4. Nichts davon ist gebaut. Alles, was Du noch entscheiden musst, steht in Abschnitt 11 (O1, O2, …). Wo der Text dort verweist, ist er nur ein Vorschlag.

**Stand der Protokollrecherche:** MCP-Revision **2026-07-28** (laut [Versionsseite](https://modelcontextprotocol.io/specification/versioning) „current“), gelesen am 23.12.2026.

**Zum Namen „MCP 2.0“:** Eine Spezifikation mit diesem Namen gibt es nicht. MCP-Revisionen heißen nach ihrem Datum. „2.0“ ist die Hauptversion einiger offizieller SDKs zu dieser Revision; die Nachrichten selbst sind JSON-RPC 2.0. Vorschlag: In Plan, Regeln und Texten „MCP (Revision 2026-07-28)“ schreiben (O1).

## 1. Ziel und Nicht-Ziele

**Ziel:** Ein externer KI-Client liest Patches, ändert sie und prüft das Ergebnis. Er nutzt dafür dieselben Befehle wie die Oberfläche. **Warum:** Prüfung, Undo und Redo gibt es dann nur einmal.

**Nicht-Ziele:**

- Kein KI-Code, kein API-Key und keine ausgehende Netzwerkverbindung im Synth. **Warum:** Projektregel; der Synth sendet nichts.
- Kein Zugriff von anderen Rechnern. Kein Tunnel.
- Keine Fernbedienung der DAW (Transport, Speichern, Spuren).
- Keine Noten an die Live-Ausgabe. **Warum:** Ein Client soll nie überraschend Ton erzeugen.
- Kein Dateisystem-Werkzeug.

## 2. Transport und Lebenszyklus

### 2.1 Protokoll

Streamable HTTP, ein Endpunkt `/mcp`, nur `POST` ([Transport](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)). Die Revision ist zustandslos: keine Sitzung, kein `initialize` ([Änderungen](https://modelcontextprotocol.io/specification/2026-07-28/changelog)).

| Pflicht | Inhalt |
| --- | --- |
| Methoden | `server/discover`, `tools/list`, `tools/call`, `resources/list`, `resources/read`, `resources/templates/list` |
| In jeder Anfrage | `_meta` mit Protokollversion und `clientCapabilities`, sonst 400 mit `-32602` |
| Header | `MCP-Protocol-Version`, `Mcp-Method`, bei Werkzeugen und Ressourcen `Mcp-Name`. Weicht ein Header vom Inhalt ab: 400 mit `-32020` |
| Fremde Version | 400 mit `-32022` und der Liste der unterstützten Versionen |
| Unbekannte Methode | 404 mit `-32601` |
| `GET`, `DELETE` | 405 |
| In jedem Ergebnis | `resultType`; bei `discover`, Listen und `resources/read` zusätzlich `ttlMs` und `cacheScope` |

Der Server antwortet immer mit einem einzelnen JSON-Objekt. Er bietet keine Änderungsmeldungen an (`subscriptions/listen`). **Warum:** Der Plan sagt „kein Push“, und offene Datenströme kosten Verbindungen und Threads. Wie man diese Methode korrekt ablehnt, ist noch zu klären (O2).

Ältere Clients sprechen Revisionen mit `initialize` (bis 2025-11-25). Ob wir sie zusätzlich bedienen, ist offen (O3). Claude Code spricht 2026-07-28 ([Doku](https://code.claude.com/docs/en/mcp)). Der Inspector steht ab Werk auf „legacy“ ([Protocol eras](https://modelcontextprotocol.io/docs/2026-07-28/tools/inspector/protocol-eras)): Der Gate-Test muss ihn auf `modern` stellen.

Manche Clients starten lokale Server nur über stdio. Dann braucht es eine Brücke zwischen stdio und HTTP (O4).

### 2.2 Adresse und Port

- Gebunden wird nur an `127.0.0.1`, nie an `0.0.0.0`. **Warum:** Sonst wäre der Synth im WLAN erreichbar. Ob zusätzlich `::1` nötig ist: O5.
- Ein Server pro DAW-Prozess (entschieden im Plan). Er hält die Instanzliste.
- Port: Vorschlag fester Wunschport 47800, bei Belegung der nächste freie (O6). **Warum fest:** Im Client steht eine Adresse, die morgen noch stimmen soll. Die Socket-Probe in Phase 0 lief ab 47800 in Live und Logic ohne Firewall-Dialog.
- Die Oberfläche zeigt immer den Port, der wirklich benutzt wird.
- Ein zweiter Prozess (zweite DAW, Standalone-App, Host mit Plugins in eigenen Prozessen) hat einen eigenen Server und Port. VST3 und AU sind getrennte Binärdateien und haben im selben Prozess je einen Server (O7).

### 2.3 Lebenszyklus

| Fall | Verhalten | Warum |
| --- | --- | --- |
| Plugin-Scan | Kein Port, kein Thread | Sonst öffnet jeder Scan einen Port |
| Schalter aus (Standard) | Kein Port, kein Thread | Was nicht läuft, ist nicht angreifbar |
| Schalter an | Server startet beim ersten Zeitgeber-Lauf einer Instanz, nicht im Konstruktor | Der Start des Plugins bleibt schnell |
| Instanz entsteht | Meldet sich mit neuer zufälliger `instance_id` an; sie wird nicht gespeichert | Eine duplizierte Spur hätte sonst dieselbe Kennung |
| Instanz wird gelöscht | Meldet sich zuerst ab. Wartende Aufträge enden mit `SQN-M005` | Kein Zugriff auf freigegebenen Speicher |
| Letzte Instanz weg / Projekt zu | Port schließen, Threads beenden und abwarten, bevor die Binärdatei entladen wird | Ein laufender Thread in entladenem Code stürzt die DAW ab |
| Port belegt | Nächster Port, Hinweis in den Einstellungen; findet sich keiner, bleibt der Server aus und sagt es | Nie still scheitern |
| Offline-Bounce | Lesen ja, Schreiben `SQN-M009` (O8) | Eine Änderung mitten im Bounce landet in der Datei |
| Standalone-App | Gleicher Server, genau eine Instanz | Ein Verhalten, ein Testweg |

Die Instanzliste steht zusätzlich als Datei im Nutzerordner (Plan): Prozess, Port, Instanzen, nie das Token. Einträge toter Prozesse werden beim Start entfernt.

## 3. Sicherheit

Der Server läuft im Prozess der DAW mit Deinen Rechten. Er ist die einzige Verbindung des Plugins nach außen. Grundlage: [Sicherheitshinweise](https://modelcontextprotocol.io/specification/2026-07-28/basic/security_best_practices) und Security-Review im Plan.

### 3.1 Anmeldung

Die MCP-Autorisierung (OAuth 2.1) ist **optional**. HTTP-Server *sollen* sie nutzen; Client und Server *dürfen* auch ein eigenes Verfahren vereinbaren ([Authorization](https://modelcontextprotocol.io/specification/2026-07-28/basic/authorization), [Overview](https://modelcontextprotocol.io/specification/2026-07-28/basic#auth)). Damit ist die offene Frage aus dem Plan beantwortet: Ein festes Token ist erlaubt. Wir weichen bewusst von der „sollte“-Regel ab. **Warum:** Ein OAuth-Server im Plugin wäre viel Angriffsfläche ohne Nutzen auf einem Rechner.

- `Authorization: Bearer <Token>` in jeder Anfrage, auch bei `server/discover`. Sonst 401 ohne Inhalt.
- Mindestens 128 Bit aus dem Zufallsgenerator des Betriebssystems, eines pro Installation.
- Datei im Nutzerordner, nur für Dich lesbar. Nie in Logs, Adressen, Patches, Projekten oder im Repository.
- Vergleich in konstanter Zeit. **Warum:** Die Antwortzeit verrät sonst, wie viele Zeichen stimmen.
- Knopf „Token erneuern“: Das alte gilt sofort nicht mehr, in allen Prozessen.

### 3.2 Prüfungen vor jeder Verarbeitung (in dieser Reihenfolge)

1. Größe von Kopfzeilen und Körper.
2. `Host` ist genau `127.0.0.1:<Port>` oder `localhost:<Port>`, sonst 403.
3. `Origin` vorhanden: 403. Fehlt er, geht es weiter. Die Spezifikation verlangt 403 bei ungültigem `Origin`. **Warum so streng:** Unsere Clients sind keine Webseiten; wir kennen keinen gültigen. So scheitert DNS-Rebinding.
4. Token.
5. Erst jetzt wird JSON gelesen, mit dem strengen Leser des Kerns (`sqn/json.h`).

Keine CORS-Header, `OPTIONS` wird abgelehnt.

### 3.3 Grenzen (Vorschlagswerte, O9)

| Grenze | Wert |
| --- | --- |
| Kopfzeilen / Körper | 16 KiB / 2 MiB (ein Patch darf 1 MiB groß sein, als JSON-Text wächst er) |
| Gleichzeitige Verbindungen | 4 |
| Anfragen / davon Änderungen | 20 pro s / 5 pro s |
| Lesen einer Anfrage / Warten auf Message-Thread | 5 s / 2 s |
| Render | 1 gleichzeitig, höchstens 4 s Ton, höchstens 10 s Rechenzeit |
| Befehle in einer Gruppe | 1024, Tiefe 4 (`kMaxBatchCommands`, `kMaxBatchDepth`) |

### 3.4 Was ein Client nie kann

- Dateien oder Pfade lesen, schreiben oder nennen. **Warum:** kein Path Traversal möglich, wenn es keinen Pfad gibt.
- Programme starten, ins Netz gehen.
- Token, MCP-Schalter oder Bestätigungsmodus ändern.
- Den Limiter ausschalten oder seine Grenze anheben. **Achtung:** `limiter` und `limiter_ceiling_db` sind normale Patch-Einstellungen, `SetSetting` und `SetPatch` würden beides annehmen. Der Server braucht eine eigene Sperre (`SQN-M011`), auch beim Laden eines Patches (O10).
- Das Rechenbudget sprengen oder Audio-Werte am NaN-Schutz vorbeischieben (gleicher Prüfer, gleiche Kostenregel).

### 3.5 Prompt-Injection

Texte aus Dateien landen beim KI-Client und können Anweisungen enthalten: Patch-Name, `meta` (Autor, Beschreibung, Lizenz, Tags), Slot-, Regler- und Macro-Namen und **Formeltexte**. Eine fehlerhafte Formel wird gespeichert, wie sie ist. Sie kann beliebigen Text enthalten. Auch Fehlermeldungen zitieren daraus.

- Diese Texte stehen nur in benannten Feldern unter `structuredContent`, unter `untrusted`. Nie in Werkzeugbeschreibungen, `instructions` oder Hinweistexten.
- Längen begrenzen, Steuerzeichen und unsichtbare Unicode-Zeichen entfernen oder maskieren.
- MCP hat keine verbindliche Markierung „unvertraut“. Ein Feldname schützt nicht. Der echte Schutz ist: wenige Werkzeuge, alle Änderungen geprüft, sichtbar, rückgängig zu machen, Bestätigung.
- `clientInfo` ist eine Selbstauskunft. Anzeigen ja, Rechte daran knüpfen nein.

### 3.6 Robustheit

Keine Ausnahme verlässt einen Server-Thread. Ein Schreiben auf eine geschlossene Verbindung darf den Prozess nicht beenden (Mac: `SIGPIPE` abschalten). Parser und HTTP-Schicht werden gefuzzt, mit AddressSanitizer und UndefinedBehaviorSanitizer.

## 4. Threading

| Thread | Aufgabe | Regel |
| --- | --- | --- |
| Audio | wie bisher | Der Server ruft `Synth` nie auf. Änderungen kommen nur über `Session` und `PatchExchange` |
| Server | Verbindungen, HTTP, Prüfungen, JSON, Antwort | Fasst `Session` nie an |
| Message | führt Aufträge aus, einziger Zugriff auf `Session` | Wartet nie auf einen Server-Thread |
| Arbeit | Render, Trockenlauf | Arbeitet nur auf Kopien |

**Auftrag:** Der Server-Thread stellt einen Auftrag in eine Warteschlange und wartet höchstens 2 s. Der Message-Thread holt ihn ab. Beide Seiten „beanspruchen“ den Auftrag atomar: Läuft die Zeit ab, wird er verworfen und **nie später ausgeführt** (`SQN-M007`). Hat die Ausführung schon begonnen, wartet der Server auf das Ergebnis. **Warum:** Sonst meldet er einen Fehler, und die Änderung passiert trotzdem. Ein modaler Dialog oder ein beschäftigter Host führt so zu einer klaren Meldung statt zu einem Hänger.

Beim Abbau wartet der Message-Thread nie auf einen Server-Thread, der auf ihn wartet (Verklemmung). Zuerst werden alle Aufträge abgesagt.

**Vorbild:** `src/plugin/DevMailbox.cpp` zeigt „nur der Message-Thread, aus dem Zeitgeber, atomar beansprucht“. Für Sicherheit ist es kein Vorbild (kein Token, keine Prüfungen, nur Entwickler-Build).

**Weg in die Session:**

- Änderungen laufen über `SqnProcessor::execute()`, damit der Host Gesten sieht. Mehrere Befehle einer Anfrage werden ein `Batch`: alles oder nichts, ein Undo-Schritt.
- Zieht gerade jemand an einem Regler (`Session::inGesture()`), wird Schreiben mit `SQN-M009` abgelehnt. **Warum:** Sonst verschmilzt die KI-Änderung mit Deinem Undo-Schritt.
- Ein Patch wird mit `parsePatch` und `makeSetPatch` geladen, wie in `SqnEditor::loadFile`. **Nicht** mit `Session::loadFromBytes`: das löscht den Verlauf.

**Revisionsnummer:** Jedes Ändern nennt `revision`. Passt sie nicht: `SQN-M006` mit der aktuellen Nummer. Aber `Session::revision()` zählt auch Host-Automation (`executeFromHost`). Bei laufender Automation wäre jede Änderung ein Konflikt. Der Server braucht eine zweite Nummer, die Host-Werte nicht zählt (O11). Zusammen mit `instance_id` und Revision ist jede Anfrage in sich vollständig.

## 5. Werkzeuge

Alle Werkzeuge außer `list_instances`, `get_reference` und `list_presets` verlangen `instance_id`; Änderungen zusätzlich `revision`. Änderungen antworten mit `{revision, changed, problems[], warnings[]}`; `problems` kommt aus `Session::status()`. Regler heißen wie in Formeln (`k1`, `m1`), intern zählt der Befehl ab 0. Slots werden mit `SlotId` angesprochen, nie mit Position. Die Liste ist sortiert und immer gleich (Vorgabe der [Tools-Seite](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)).

| Name | Eingabe | Ergebnis | Vorhandener Befehl / Funktion | Fehler |
| --- | --- | --- | --- | --- |
| `list_instances` | – | Kennung, Anzeigename, Revision | neu (Instanzliste) | – |
| `get_patch` | `if_revision?` | Patch-JSON, Revision oder „unverändert“ | `serializePatch(Session::document())` | M005 |
| `get_status` | – | Fehler je Slot, Kosten, Stimmen | `Session::status()` | M005 |
| `validate_formula` | `slot`, `text` | Fehler mit Position, Warnungen; ändert nichts | Trockenlauf: `Session` ohne Exchange auf einer Kopie, `makeFormulaEdit`; `boundConstantWarnings` | P, C001, C013 |
| `set_formula` | `slot`, `text` | Änderung (O12) | `makeFormulaEdit` (`SetFormula` + `RebindConstants`) | P, C001, C007, C013, C024 |
| `edit_slots` | Liste: hinzufügen, entfernen, verschieben, Rolle, Name, Option | Änderung | `AddSlot`, `RemoveSlot`, `MoveSlot`, `SetRole`, `SetSlotName`, `SetSlotOption` | C001–C009, C021, C027, P027–P031 |
| `set_knob` | Liste: `knob`, `value?`, `default?`, `range?`, `name?` | Änderung | `SetParam`, `SetParamDefault`, `SetParamRange`, `RenameParam` | C008–C012, C022 |
| `set_macro` | `macro`, `value?`, `name?`, `bind?`/`unbind?` | Änderung | `SetParam`, `RenameParam`, `BindMacro`, `UnbindMacro` | C008–C012 |
| `set_constant_binding` | `slot`, `ordinal`, `knob` oder `id` | Änderung | `BindConstant`, `UnbindConstant` | C014–C017 |
| `set_setting` | `name`, `value` (Namen aus `settingInfo`) | Änderung | `SetSetting`, `SetPatchName` | C010, C011, M011 |
| `set_effect` | Effekt-Regler, `value?`, Macro-Bindung | Änderung | `SetSetting`, `BindEffectMacro`, `UnbindEffectMacro` | C011, M011 |
| `set_morph` | Knoten oder XY-Pad, Position | Änderung | `SetMorph`, `SetXy`, `SetParam` | C025, C026, P036–P039 |
| `get_proposal` | `proposal_id` | wartet, übernommen, abgelehnt oder verfallen | neu (Abschnitt 7) | M005, M008 |
| `list_presets` | – | Werks-Presets und Vorlagen (`id`, Name) | `builtinPresets()`, `builtinTemplates()` | – |
| `load_preset` | `id` | Änderung (rückgängig machbar) | `makeSetPatch` | M010 |
| `load_patch` | Patch-JSON | Änderung (rückgängig machbar) | `parsePatch`, `makeSetPatch` | F001–F014, C, M011 |
| `render_preview` | Note, Anschlag, Dauer | Messwerte, kein Audio (O13) | neu, aus `core/tools/render_lib.h` (`measure`) | M009, M012 |
| `get_reference` | `name?` | Referenzeintrag oder Liste | `functions.json` | M013 |

**Messwerte:** Spitze, True Peak, LUFS, RMS, DC, Zahl der NaN/Inf-Werte. Das gibt es in `render_lib.h` schon. Helligkeit und Attack (Plan) gibt es noch nicht (O14). Gerendert wird mit eigenem `Synth` auf einer Kopie, außerhalb von Audio- und Message-Thread.

**Noch ohne vorhandenen Befehl:** „Preset speichern“ (es gibt keine Nutzer-Preset-Bibliothek, nur „Datei speichern“ mit Dateidialog, O15) und „Würfeln“ (Würfel ist Phase 3; das Werkzeug ruft dann denselben Befehl). Ein Werkzeug „Rückgängig“: O16. Knotenlagen (`SetNodePos`) bietet der Server nicht an, sie ändern den Klang nicht.

**Warnungen statt stiller Wirkungslosigkeit:** Ein gebundener Regler ignoriert seinen Wert; ein automatisierter Regler wird vom Host überschrieben. Das Ergebnis sagt es.

### 5.1 Fehler

Zwei Arten ([Tools, Error Handling](https://modelcontextprotocol.io/specification/2026-07-28/server/tools#error-handling)):

- **Protokollfehler** (JSON-RPC): kaputte Anfrage, unbekanntes Werkzeug.
- **Werkzeugfehler** (`isError: true`): alles, was das Modell beheben kann. Mit `{id, message, hint, position?}`, Text englisch.

`P`, `C`, `F` sind die vorhandenen Kennungen (`SQN-…`). Neu ist `M` (im Plan der Formelsprache reserviert). Vorschlag, jede Kennung braucht Text (DE/EN) und Hilfeseite:

| ID | Bedeutung | HTTP |
| --- | --- | --- |
| M001 | Token fehlt oder falsch | 401 |
| M002 | `Origin` oder `Host` abgelehnt | 403 |
| M003 | Anfrage zu groß | 413 |
| M004 | zu viele Anfragen | 429 |
| M005 | Instanz unbekannt oder geschlossen | 200 |
| M006 | Revision veraltet | 200 |
| M007 | Plugin antwortet nicht (Message-Thread beschäftigt) | 200 |
| M008 | von Dir abgelehnt oder Vorschlag verfallen | 200 |
| M009 | gerade nicht möglich (Geste, Offline-Bounce, Render läuft) | 200 |
| M010 | Preset unbekannt | 200 |
| M011 | diese Einstellung darf MCP nicht ändern | 200 |
| M012 | Render-Grenze überschritten | 200 |
| M013 | Referenzeintrag unbekannt | 200 |

M001–M004 erscheinen im Aktivitätsprotokoll; die Antwort selbst bleibt knapp.

## 6. Ressourcen

| URI | Inhalt | Quelle |
| --- | --- | --- |
| `sqn://reference` | Index aller Funktionen, Eingänge, Konstanten | `core/reference/functions.json` |
| `sqn://reference/{name}` | ein Eintrag mit Signatur, Rollen, Einheit, Bereich, Beispiel | ebd. |
| `sqn://roles` | was die Zahl je Rolle bedeutet | `role_outputs` |
| `sqn://errors/{id}` | Bedeutung und Abhilfe | `core/errors/*.json` |

Ressourcen wählt die Anwendung aus, Werkzeuge das Modell. Deshalb gibt es `get_reference` zusätzlich. Unbekannte URI: `-32602`. Die URIs sind feste Namen, kein Dateizugriff. Patches und Presets sind keine Ressourcen (sie enthalten fremde Texte und ändern sich).

## 7. Was Du als Nutzer siehst

- **Schalter** in den Einstellungen, Standard aus, mit Datenschutzhinweis (der KI-Client sendet Patch-Inhalte an seinen Anbieter). Er steht nie im Patch oder Projekt. **Warum:** Ein fremdes Projekt darf den Server nicht einschalten. Gültigkeit global oder je Instanz: O17.
- **„Verbindung einrichten“:** Schritt für Schritt, Adresse und Token zum Kopieren.
- **Anzeige** in der Kopfzeile: aus = nichts, an = klein, leuchtet bei Aktivität. Geänderte Knoten und Regler blinken kurz.
- **Aktivitätsprotokoll:** Zeit, Client-Name, Werkzeug, Ergebnis. Auch abgelehnte Anfragen. Nur im Speicher, ohne Token.
- **Bestätigungsmodus** (Plan-Empfehlung: an, O18): Eine Änderung wird ein **Vorschlag**. Das Werkzeug antwortet sofort mit `proposal_id` und „wartet“; der Client fragt mit `get_proposal` nach. **Warum:** Die Anfrage darf nicht minutenlang offen bleiben. Übernehmen geht nur im Plugin. Hat sich die Revision inzwischen geändert, verfällt der Vorschlag.
- **Undo:** Jede Anfrage ist ein Schritt „Von MCP“. Der Verlauf kennt heute keine Beschriftung (`Session::Entry`), das muss ergänzt werden. Eine KI-Änderung leert wie jede Änderung den Wiederholen-Stapel.

Alle Texte der Oberfläche kommen aus der Texttabelle, deutsch und englisch.

## 8. Texte aus einer Quelle

| Text | Quelle | Erzeugung |
| --- | --- | --- |
| Referenz, `get_reference` | `functions.json` | `core/tools/gen_reference.py` erweitern: heute fehlen `what` und `range` im erzeugten Katalog |
| Fehlertexte, `hint` | `core/errors/*.json` plus neue Datei für `M` | `gen_errors.py` |
| Einstellungen: Bereich, Standard | `settingInfo()` | zur Laufzeit ins `inputSchema` |
| Werkzeugbeschreibungen (englisch: Einheiten, Bereiche, Beispiel, Fehler-IDs) | neu: eine Datei `core/reference/mcp_tools.json` | derselbe Generatorweg |

CI prüft: jedes Werkzeug hat Beschreibung, Schema, Beispiel; jede genannte ID existiert; jedes Beispiel besteht die eigene Prüfung. Schemas sind JSON Schema 2020-12 ohne externe `$ref`.

## 9. Tests

**Gate Phase 4 (Plan):** Protokolltest mit dem offiziellen Inspector (Ära `modern`); falsches Token; falscher `Origin`; zu große Anfrage; Zugriff auf geschlossene Instanz; zwei Instanzen ohne Vermischung.

**Dazu:**

- Falscher `Host`, fehlendes Token, abweichende Header, fremde Version, kaputtes und tief verschachteltes JSON, langsame Anfrage, fünfte Verbindung, Rate-Limit.
- Instanz während eines Auftrags löschen; Projekt während eines Renders schließen; letzte Instanz entladen.
- Blockierter Message-Thread: Fehler nach Ablauf, **keine** späte Ausführung.
- Zwei Clients, gleiche Revision: der zweite bekommt M006. Laufende Automation: **kein** M006.
- Limiter aus oder höhere Grenze, direkt und im geladenen Patch: abgelehnt.
- Kein Werkzeug nimmt Pfade an. Token steht in keinem Protokoll.
- Injection-Texte in Namen und Formeln kommen nur unter `untrusted` an.
- Schalter aus und Plugin-Scan: kein offener Port.
- Belegter Port; zwei Prozesse gleichzeitig.
- RealtimeSanitizer: Audio-Thread bleibt frei von Locks und Allokationen unter Anfragelast.
- Fuzzing von HTTP- und JSON-RPC-Schicht; OWASP-Checkliste vor dem Release.

Tests laufen ohne DAW gegen den Server mit einer `Session`; dazu Handprüfung in Live, am Phasenende in Logic.

## 10. Schnittstelle zum Baustein-Format

Das Format beschreibt `docs/SPEC-bausteine-v0.1.md` (entsteht parallel, hier nicht festgelegt). MCP braucht davon: die Bibliothek auflisten, einen Baustein mit Metadaten lesen, ihn als rückgängig machbaren Befehl einsetzen. Metadaten fremder Bausteine sind unvertraut wie in 3.5. Die Werkzeuge werden erst nach Freigabe des Formats beschrieben.

## 11. Offene Fragen

| Nr. | Frage | Optionen | Empfehlung | Grund |
| --- | --- | --- | --- | --- |
| O1 | Begriff „MCP 2.0“ | behalten / „MCP (2026-07-28)“ | ersetzen | Der Begriff ist nicht offiziell |
| O2 | `subscriptions/listen` | 404 / leere Bestätigung und schließen | zu Beginn mit Inspector und Clients prüfen | Die Basis-Seite verlangt die Nachrichtenmuster, wir wollen keinen Strom |
| O3 | Ältere Revisionen | nur 2026-07-28 / zusätzlich 2025-11-25 | nur neu; alt erst, wenn ein Ziel-Client es braucht | Zweiter Protokollweg heißt doppelte Tests |
| O4 | stdio-Clients | keine / eigene Brücke / fremde Brücke nennen | Bedarf zu Beginn prüfen, fremde nur nennen | Eigene Brücke ist ein zweites Programm zum Pflegen |
| O5 | `::1` | nur IPv4 / beide | nur `127.0.0.1` | Weniger Fläche; wir schreiben die Adresse selbst vor. Widerspricht dem Security-Review |
| O6 | Port | dynamisch / fest mit Ausweichen | fest mit Ausweichen | Client-Konfiguration bleibt gültig |
| O7 | Mehrere Prozesse | je eigener Server / ein Hauptserver leitet weiter / Brücke liest Instanzliste | je eigener Server | Einfach; Weiterleiten ist neue Angriffsfläche |
| O8 | Schreiben beim Offline-Bounce | ablehnen / erlauben | ablehnen | Bounce bleibt reproduzierbar |
| O9 | Grenzwerte | Tabelle 3.3 / andere | Tabelle, dann messen | Ungemessene Startwerte |
| O10 | Limiter in geladenen Patches | ganze Anfrage ablehnen / still anheben / deine Werte behalten | deine Werte behalten und warnen | Preset-Laden bleibt möglich, Schutz bleibt. Gilt auch für `load_preset` |
| O11 | Konflikt-Nummer | `revision()` / eigene Nummer ohne Host-Werte | eigene Nummer im Kern | Sonst unbenutzbar bei Automation |
| O12 | Formel mit Fehler | speichern wie im Editor / ablehnen | ablehnen (vorher Trockenlauf) | Die KI soll keinen kaputten Stand und keinen freien Text hinterlassen |
| O13 | Audio zurückgeben | nur Messwerte / auch WAV | nur Messwerte | Klein; kein Ton beim Anbieter |
| O14 | Messung in Version 1 | vorhandene Werte / auch Helligkeit und Attack / erst später | vorhandene Werte | Der Code existiert; der Plan nennt die Hörschleife „später“ |
| O15 | Preset speichern | weglassen / Nutzer-Bibliothek bauen | in Version 1 weglassen | Braucht Produktentscheidung zur Bibliothek |
| O16 | Undo-Werkzeug | keines / nur eigene Schritte | nur, wenn der oberste Schritt von MCP ist | Nie Deine Arbeit zurücknehmen |
| O17 | Geltung des Schalters | global / je Instanz / global mit Ausschluss je Instanz | global, je Installation | Der Server ist pro Prozess; einfach zu verstehen |
| O18 | Bestätigungsmodus | an / aus | an (Plan) | Du siehst jede Änderung vorher |
| O19 | Anzeigename der Instanz | Patch-Name / Spurname vom Host / Nummer | Spurname, sonst Patch-Name | So findest Du „Kick“; im Code gibt es den Spurnamen noch nicht |
| O20 | C++-Bibliothek | fremde / eigene HTTP-Schicht | eigene, Lizenzprüfung bleibt | Eine kurze Suche fand keine C++-Bibliothek, die 2026-07-28 nennt |

## 12. Widersprüche im Plan und Ungeprüftes

**Widersprüche und Lücken** (nach Deinen Entscheidungen im Plan nachziehen):

- „Nur 127.0.0.1“ (MCP-Abschnitt) gegen „127.0.0.1 und ::1“ (Security-Review): O5.
- „Port wird dynamisch vergeben“ (Host-Review) gegen „Ports ab 47800“ (Probe): O6.
- Messwert-Analyse ist „spätere Ausbaustufe“; „Preset speichern“ und „würfeln“ stehen als Werkzeuge im Plan, haben aber keine Grundlage (O14, O15).
- Bestätigungsmodus: im Security-Review „Zu entscheiden“, unter „Alle Punkte sind entschieden“ nicht aufgeführt.
- „Die KI kann den Limiter nicht aushebeln“ stimmt für die Befehlsschicht allein nicht (3.4).
- „Seit Revision n geändert“: Die Session führt kein Änderungsprotokoll. Vorschlag: nur `if_revision` („hat sich etwas geändert?“).
- „Von MCP“ im Verlauf: Beschriftungen fehlen in `Session`.

**Ungeprüft:**

- Verhalten einzelner Clients bei 401 ohne OAuth-Angaben und bei statischem Token (außer Claude Code, das laut Doku eigene Header erlaubt).
- Ob Claude Desktop lokale HTTP-Server direkt anbindet; Fundstellen Dritter sagen nein.
- Ob der Inspector einen `Origin`-Header an unseren Server schickt.
- Ob Logic das AU in einem eigenen Prozess lädt und was das für „ein Server pro Prozess“ heißt.
- Trockenlauf außerhalb des Message-Threads: ob der Kern dafür frei von gemeinsamem Zustand ist.
- Windows: Dateirechte für das Token, Firewall (Windows ist zurückgestellt).
