# Spezifikation MCP-Server v0.1

**Status: Freigegeben von Maxx am 23.12.2026.** Phase 4. Gebaut; wo der Bau vom Text abweicht, steht es in Abschnitt 13. Die Prüfung gegen die OWASP-Anleitung und die MCP-Sicherheitshinweise steht in [`mcp-sicherheits-checkliste.md`](mcp-sicherheits-checkliste.md). Die Entscheidungen stehen in Abschnitt 11 (O1, O2, …).

**Stand der Protokollrecherche:** MCP-Revision **2026-07-28** (laut [Versionsseite](https://modelcontextprotocol.io/specification/versioning) „current“), gelesen am 23.12.2026.

**Zum Namen:** Wir sagen einfach **MCP** (entschieden O1). Wo die Version technisch zählt, steht das Datum der Revision, 2026-07-28. **Warum:** MCP-Revisionen heißen nach ihrem Datum, eine Spezifikation mit einer Versionsnummer im Namen gibt es nicht. Die Nachrichten selbst sind JSON-RPC 2.0.

## 1. Ziel und Nicht-Ziele

**Ziel:** Ein externer KI-Client liest Patches, ändert sie und prüft das Ergebnis, mit Messwerten und auf Wunsch mit einer Probe zum Anhören (Abschnitt 5.2). Er nutzt dafür dieselben Befehle wie die Oberfläche. **Warum:** Prüfung, Undo und Redo gibt es dann nur einmal.

**Nicht-Ziele:**

- Kein KI-Code, kein API-Key und keine ausgehende Netzwerkverbindung im Synth. **Warum:** Projektregel; der Synth sendet nichts.
- Kein Zugriff von anderen Rechnern. Kein Tunnel.
- Keine Fernbedienung der DAW (Transport, Speichern, Spuren).
- `render_preview` spielt keinen wartenden Vorschlag, nur den geltenden Patch oder einen Entwurf, den die Anfrage selbst mitbringt, oder ein gespeichertes Preset (5.2, seit 26.12.2026).
- Keine Noten an die Live-Ausgabe. **Warum:** Ein Client soll nie überraschend Ton erzeugen.
- Nie Ton aus der Live-Ausgabe an den Client, keine Aufnahme. **Warum:** Dort kann Dein Spiel liegen. Ton gibt es nur als eigene Probe-Wiedergabe des Patches.
- Kein Dateisystem-Werkzeug. Die einzige Datei, die ein Client entstehen lassen kann, ist ein neues Preset (`save_preset`).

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

Der Server antwortet immer mit einem einzelnen JSON-Objekt. Er bietet keine Änderungsmeldungen an (`subscriptions/listen`). **Warum:** Der Plan sagt „kein Push“, und offene Datenströme kosten Verbindungen und Threads. Wie man diese Methode korrekt ablehnt (404 oder leere Bestätigung und schließen), prüfen wir zu Beginn mit Inspector und Ziel-Clients (entschieden O2).

Ältere Clients sprechen Revisionen mit `initialize`. Seit dem 27.12.2026 bedient SQN auch 2025-11-25 und 2025-06-18, weil LM Studio sie braucht (O3: erst, wenn ein Ziel-Client es braucht). Was dort anders ist:

- `initialize` nennt die gemeinsame Revision (bei einer fremden: 2025-11-25). Danach genügt der Header `MCP-Protocol-Version`; `_meta`, `Mcp-Method` und `Mcp-Name` entfallen.
- Es gibt keine Sitzung im Server. Die `Mcp-Session-Id` trägt nur den Namen des Clients, damit SQN ihn anzeigen kann. Sie gibt kein Recht: Schlüssel, Adresse und Limits prüft SQN bei jeder Anfrage wie immer.
- `ping` antwortet leer, eine unbekannte Methode kommt mit 200 und `-32601` (404 hieße dort: Sitzung beendet), `resultType`, `ttlMs` und `cacheScope` entfallen.

Claude Code spricht 2026-07-28 ([Doku](https://code.claude.com/docs/en/mcp)). Der Inspector steht ab Werk auf „legacy“ ([Protocol eras](https://modelcontextprotocol.io/docs/2026-07-28/tools/inspector/protocol-eras)): Der Gate-Test muss ihn auf `modern` stellen.

Manche Clients starten lokale Server nur über stdio. Dann braucht es eine Brücke zwischen stdio und HTTP. Wir bauen keine eigene: Den Bedarf prüfen wir zu Beginn, eine fremde nennen wir höchstens in der Anleitung (entschieden O4).

### 2.2 Adresse und Port

- Gebunden wird nur an `127.0.0.1`, nie an `0.0.0.0`. **Warum:** Sonst wäre der Synth im WLAN erreichbar. `::1` (IPv6) gibt es nicht (entschieden O5): weniger Angriffsfläche, und die Adresse schreiben wir selbst vor.
- Ein Server pro DAW-Prozess (entschieden im Plan). Er hält die Instanzliste.
- Port: fester Wunschport 47800, bei Belegung der nächste freie (entschieden O6). **Warum fest:** Im Client steht eine Adresse, die morgen noch stimmen soll. Die Socket-Probe in Phase 0 lief ab 47800 in Live und Logic ohne Firewall-Dialog.
- Die Oberfläche zeigt immer den Port, der wirklich benutzt wird.
- Ein zweiter Prozess (zweite DAW, Standalone-App, Host mit Plugins in eigenen Prozessen) hat einen eigenen Server und Port. VST3 und AU sind getrennte Binärdateien und haben im selben Prozess je einen Server (entschieden O7). Kein Server leitet an einen anderen weiter.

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
| Offline-Bounce | Lesen ja, Schreiben `SQN-M009` (entschieden O8) | Eine Änderung mitten im Bounce landet in der Datei |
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
- Knopf „Token erneuern“: Das alte gilt sofort nicht mehr, in allen Prozessen. Vorschläge, die mit dem alten Token kamen, verfallen: im selben Prozess sofort, in anderen spätestens beim Klick auf „Übernehmen“ (Entscheidung von Maxx, 26.12.2026). **Warum:** Man erneuert das Token meist, weil man einem Programm nicht mehr traut.
- War die Token-Datei für andere les- oder schreibbar, erzeugt SQN ein neues Token. Den Ordner `mcp` schließt SQN bei jedem Start ab. **Warum:** Wer die Datei lesen oder ändern konnte, kennt den alten Wert vielleicht schon.

### 3.2 Prüfungen vor jeder Verarbeitung (in dieser Reihenfolge)

1. Größe von Kopfzeilen und Körper.
2. `Host` ist genau `127.0.0.1:<Port>`, sonst 403, auch bei `localhost:<Port>` (**Entscheidung Maxx, 24.12.2026**). **Warum:** `localhost` kann auch `[::1]` bedeuten. Dort lauscht SQN nicht, ein fremdes Programm kann aber genau dort lauschen und bekäme das Token, ohne dass SQN etwas merkt. Trage in Deinem KI-Programm deshalb `127.0.0.1` ein.
3. `Origin` vorhanden: 403. Fehlt er, geht es weiter. Die Spezifikation verlangt 403 bei ungültigem `Origin`. **Warum so streng:** Unsere Clients sind keine Webseiten; wir kennen keinen gültigen. So scheitert DNS-Rebinding.
4. Token.
5. Erst jetzt wird JSON gelesen, mit dem strengen Leser des Kerns (`sqn/json.h`).

Keine CORS-Header, `OPTIONS` wird abgelehnt.

### 3.3 Grenzen (Startwerte, werden gemessen, entschieden O9)

| Grenze | Wert |
| --- | --- |
| Kopfzeilen / Körper einer Anfrage | 16 KiB / 2 MiB (ein Patch darf 1 MiB groß sein, als JSON-Text wächst er) |
| Körper einer Antwort mit Ton | höchstens 1,5 MiB (Rechnung in 5.2) |
| Gleichzeitige Verbindungen | 4 |
| Anfragen / davon Änderungen | 20 pro s / 5 pro s |
| Lesen einer Anfrage / Warten auf Message-Thread | 5 s / 2 s |
| Render | 1 gleichzeitig, höchstens 4 s Ton und 16 Noten, höchstens 10 s Rechenzeit (mit Macro-Test für alles zusammen) |
| Befehle in einer Gruppe | 1024, Tiefe 4 (`kMaxBatchCommands`, `kMaxBatchDepth`) |
| Preset speichern | höchstens 1 pro s, Datei höchstens 1 MiB, Ordner höchstens 2000 Dateien |

### 3.4 Was ein Client nie kann

- Dateien oder Pfade lesen oder nennen. **Warum:** kein Path Traversal möglich, wenn es keinen Pfad gibt.
- Eine vorhandene Datei überschreiben, umbenennen oder löschen. `save_preset` legt nur Neues an.
- Programme starten, ins Netz gehen.
- Token, MCP-Schalter, Bestätigungsmodus oder den Schalter „Ton an die KI senden“ ändern.
- Den Limiter ändern (entschieden O10). **Achtung:** `limiter` und `limiter_ceiling_db` sind normale Patch-Einstellungen, `SetSetting` und `SetPatch` würden beides annehmen. Der Server braucht eine eigene Sperre:
  - `set_setting` und `set_effect` lehnen beide mit `SQN-M011` ab.
  - `load_patch` und `load_preset` laden den Patch, behalten aber **Deine** Limiter-Einstellungen. Das Ergebnis enthält die Warnung `SQN-M014`.
- Deine Lautstärke ändern (**Entscheidung Maxx, 24.12.2026**). **Warum:** Zusammen mit dem Patch-Pegel konnte eine KI den Ton um etwa 45 dB anheben. Das kann Ohren und Boxen schaden.
  - Der **Master-Regler** (`master_gain_db`) ist gesperrt wie der Limiter, auf jedem Weg: `set_setting` lehnt ab (`SQN-M011`), `load_patch`, `load_preset`, Würfel und `undo` behalten Deinen Wert.
  - Der **Patch-Pegel** (`patch_gain_db`) darf beliebig nach unten. Nach oben darf die KI höchstens **6 dB** über den Wert, den Du zuletzt **selbst** eingestellt, geladen oder mit „Klang behalten“ behalten hast. Einen Vorschlag anzunehmen hebt diesen Ausgangswert nicht an, ebenso wenig Rückgängig, Wiederholen oder A/B zwischen Schritten der KI. Mehrere Schritte zählen zusammen, nicht einzeln. Dein Wert gehört zum Stand des Klangs: Nimmst Du eine eigene Änderung zurück oder wiederholst sie, geht er mit. **Entscheidung Maxx, 24.12.2026:** 6 dB sind bestätigt.
  - `set_setting` und `undo` lehnen darüber ab. `load_patch` senkt den Pegel aus der Datei auf diese Grenze und sagt das als Warnung.
  - `load_preset` und der Würfel behalten ihren Pegel: Presets und Würfe sind auf etwa -18 LUFS ausgeglichen, ein leiser Klang braucht dafür viel Pegel. **Warum:** Die Werks-Presets und Klänge liegen zwischen -8,8 und +21,8 dB, der Start-Patch bei -6,3 dB. 13 von 27 lägen über der Grenze und wären sonst zu leise. Ein Vorschlag, der den Pegel anhebt, sagt das.
  - Lauter geht es auch über Formel, Regler, Macro oder Effekt. Das verbietet SQN nicht, aber es **misst**, nicht auf dem Audio-Thread und nicht hörbar:
    - Verglichen wird mit dem **letzten Klang, den Du selbst gemacht hast**, nicht mit dem vorigen Schritt der KI, und mit Deinem eingestellten Master. **Warum:** Viele kleine Schritte würden sonst nie auffallen. Dein eigener Klang ändert sich nur, wenn Du selbst etwas änderst, etwas lädst oder „Klang behalten“ drückst. Rückgängig, Wiederholen, A/B und der Verlauf des Würfels zählen nicht, solange Änderungen der KI im Klang sind.
    - Gemessen wird mit der Abtastrate, mit der der Host gerade läuft (ohne Host 48 kHz). **Warum:** Eine Formel mit `sr` kann bei 44,1 kHz viel lauter sein als bei 48 kHz. Ändert sich die Rate, verfallen wartende Vorschläge.
    - Gespielt werden tiefe, mittlere und hohe Note, ein hart angeschlagener Akkord, eine lange Note (6 s) und einmal alle Regler und Macros ganz unten und ganz oben. Es zählen die lautesten 0,4 s. Wird die Zeit knapp (8 s), fallen lange Note und Regler weg.
    - Ab 3 dB mehr steht das im Vorschlag und als `louder_db` in der Antwort. Solange gemessen wird, kann man nicht übernehmen. Klappt die Messung nicht, sagt der Vorschlag das. Die Hinweistexte sagen der KI, dass `louder_db` gegen Deinen letzten eigenen Klang rechnet, also alle Schritte seither zusammen. Ein abgelehnter Vorschlag sagt ihr außerdem, dass sie dieselbe Änderung nicht ungefragt noch einmal schicken soll.
    - **„Klang behalten“ setzt den Vergleich neu** (Entscheidung Maxx, 24.12.2026): Der behaltene Klang ist ab dann Dein eigener. `louder_db`, die Warnungen und die 6 dB beim Patch-Pegel rechnen gegen ihn. Eine angezeigte Warnung verschwindet. Noch wartende Vorschläge verfallen (außer „Preset speichern“), denn sie wurden gegen den alten Klang gemessen; die KI kann sie neu vorschlagen. Gehst Du danach mit Rückgängig zu einem Schritt der KI zurück, den Du nie behalten hast, bleibt der behaltene Klang der Vergleich, und der Schutz ist wieder an. Ein gespeichertes und neu geladenes Projekt ist wieder Dein eigener Klang.
    - **Ohne Bestätigung** steht ein deutlicher Anstieg im Feld, in der Statuszeile und im Protokoll, bis Du „Verstanden“ drückst oder selbst etwas änderst (Rückgängig zwischen Schritten der KI zählt nicht).
    - **Grenze:** Ein Klang, der nur an einer nicht gespielten Stelle laut wird (andere Note, Modulationsrad, spätere Songposition), fällt nicht auf. Dafür gibt es den Schutz (nächster Punkt).
- **Schutz, solange Du Änderungen der KI nicht behalten hast** (Entscheidung Maxx, 24.12.2026):
  - **Was er tut:** Der Limiter ist an, auch wenn Du ihn abgeschaltet hast, und seine Obergrenze ist der kleinere Wert aus Deiner Obergrenze und **Master + 5 dB**. Sie folgt dem Master, während Du oder der Host ihn bewegen, und reicht dafür auch unter die −24 dB Deiner eigenen Einstellung. Sie gleitet: nach unten in wenigen Millisekunden, nach oben langsamer, damit nichts knackt. Deine gespeicherten Limiter-Werte werden nie überschrieben. Patches ohne Änderungen der KI klingen Bit für Bit wie ohne Schutz.
  - **Warum 5 dB:** Beim Master auf Werkstellung (−6 dB) kostet das nichts, weil Deine Obergrenze von −1 dB ohnehin darunter liegt. Bei leisem Master (−30 dB) wird der schlimmste gemessene Anstieg von 49,5 auf 25,8 LU gedeckelt. Von 46 Klängen (Werk, eingebaute, Entwürfe) ändert sich dabei keiner auf einer Note und 6 auf einem harten Akkord um mehr als 1 LU, höchstens um 2,5 LU.
  - **Grenze:** Er begrenzt Spitzen, nicht die Lautheit. Ein sehr leiser Klang kann trotzdem rund 25 LU lauter werden. Die Warnung bleibt deshalb nötig.
  - **Wann er an ist:** nach jeder Änderung der KI am Klang, auch nach einem angenommenen Vorschlag, `load_preset` oder `roll_dice` der KI. Reine Änderungen an Namen oder an der Lage im Canvas zählen nicht. Rückgängig, Wiederholen, A/B und der Verlauf des Würfels bringen ihn so zurück, wie er zu dem Stand gehörte.
  - **Was „Klang behalten“ freigibt:** genau den Klang, den Du in diesem Moment hörst, und was Du danach daraus machst. Kein anderer Stand der KI: Ein früherer, paralleler oder späterer Klang steht wieder unter dem Schutz. Kommt genau der behaltene Klang durch Deine Hand zurück (Rückgängig, Wiederholen, A/B, „Zurück zum Original“), ist er frei. Namen, Positionen auf dem Canvas, Würfel-Sperren, Master und Limiter zählen dabei nicht zum Klang. Wartet beim Klick ein Ladevorgang des Hosts, wird nur dieser ausgeführt und nichts behalten. **Warum:** Du hast nur das gehört, was Du behalten hast.
  - **Wann er endet:** durch Deinen Knopf **„Klang behalten“** (Statuszeile und Seite „Vorschläge“, auch bei ausgeschaltetem KI-Zugriff), oder wenn von den Änderungen der KI **nichts mehr im Klang ist**: Du lädst ein Preset, eine Vorlage, eine Datei oder ein Projekt, setzt auf „Init“, nimmst die Änderungen zurück oder würfelst neu, ohne dass Teile der KI stehen bleiben. Regler drehen und Speichern beenden ihn nicht. **Kein Werkzeug der KI** kann ihn beenden.
  - **Was ihn nicht beendet:** „Mutieren“. Ein neuer Wurf, bei dem ein **gesperrter** Teil der KI stehen bleibt (Slot, Regler, Morph, XY-Pad), oder bei dem etwas stehen bleibt, das jeder Wurf übernimmt und das die KI geändert hat (Effekte, Stimmen-Einstellungen, Macros, Positionen). Außerdem alles, was Teile nur verschiebt: Bausteine einfügen, Morph ändern, A nach B kopieren. **Warum:** Der Schutz gilt, solange nicht behaltene Änderungen der KI im Klang sind.
  - **Was Du beim Ende des Schutzes hörst** (außer bei „Klang behalten“): Was gerade klingt, war unter dem Schutz und soll nie ohne ihn zu hören sein. SQN übernimmt den neuen Patch, blendet alle Stimmen aus und leert die Effekte, und erst wenn nichts Altes mehr klingt, geht die Obergrenze wieder hoch (nach rund 0,1 s). Eine **gehaltene Taste** setzt kurz ab und schlägt mit dem neuen Klang neu an. Neue Noten klingen sofort, bis zum Ende des Ausblendens noch unter dem Schutz; sind Effekte an, gehen die ersten 30 ms im Ausblenden unter. Das gilt für jeden Weg: Rückgängig, Wiederholen, neuer Wurf, Preset, Programmwechsel des Hosts, Projekt laden, A/B.
  - **Was Du bei „Klang behalten“ hörst:** Lauter werden darf nur, was der behaltene Klang selbst spielt. **Warum:** Sonst könnte die KI erst laut und dann leise arbeiten, und ein Klick auf eine harmlos aussehende dB-Zahl würde die alten lauten Echos oder Töne hochziehen.
    - Eine **gehaltene Note**, die **nach der letzten Änderung** am Klang angeschlagen wurde, läuft ohne Lücke und ohne neuen Anschlag weiter.
    - Alle anderen Stimmen werden ausgeblendet, auch gehaltene. Eine noch gedrückte Taste schlägt sofort mit dem behaltenen Klang neu an. „Änderung“ ist alles, was den Klang ändern kann: Patch, Regler, Makros, Morph, XY-Pad, Effekte, Einstellungen. Auch Deine eigene und die Automation des Hosts zählen. **Warum:** Eine Stimme kann sich merken, was vorher war (zum Beispiel mit `integ`), auch wenn der Regler längst zurücksteht.
    - **Echos und Hall:** SQN blendet den Effektanteil in 30 ms aus und leert die Effekte. Das trockene Signal bleibt unberührt, danach bauen sich Echos und Hall neu auf. Bei 100 % Effektanteil gibt es kein trockenes Signal: Dann ist auch die gehaltene Note kurz weg.
    - Erst wenn das Alte still ist, geht die Obergrenze hoch.
  - **Wie SQN das weiß:** Bei jeder Änderung der KI merkt es sich, welche Teile sie geschrieben hat. Dazu zählen auch die Bindungen, die sie setzt (Macro an Regler, an Effekt oder an die Filter-Resonanz, Zahl an Regler). Was der Würfel selbst neu schreibt, gehört nicht dazu. **Nach dem erneuten Öffnen eines Projekts** ist diese Liste weg. Dann gilt alles als von der KI, was vom Init-Patch abweicht: lieber ein Knopfdruck zu viel.
  - **Vor dem ersten Klick:** SQN spielt den Klang mit und ohne Schutz. Wird er beim Behalten ab 3 dB lauter, steht die Zahl auf dem Knopf. Solange gemessen wird, ist der Knopf gesperrt, und eine halbe Sekunde danach noch wirkungslos.
  - **Speichern des Projekts:** Ob der Schutz an ist, steht im Zustand des Plugins und der App, **nicht** in der `.sqnpatch`-Datei. Ein Zustand ohne diese Angabe lädt ohne Schutz.
  - **Lücke der Messung:** Gemessen werden nur bestimmte Noten, Anschlagstärken und Zeiten. Ein Klang, der erst bei einer nicht gespielten Anschlagstärke laut wird oder später als die gemessene Zeit nach dem Anschlag, fällt nicht auf. Der Schutz selbst wirkt auch dann.
  - **Beim Einschalten** geht die Obergrenze für das, was schon klingt, in wenigen Millisekunden herunter. Eine Note, die dann beginnt, ist vom ersten Sample an begrenzt.
  - **Lücke:** Ein Preset, das die KI gespeichert hat und das Du später lädst, spielt ohne Schutz. Die Datei sagt nicht, dass sie von der KI stammt, und das Format wird dafür nicht geändert. Dasselbe gilt für ein Preset, das **Du** speicherst, solange der Schutz an ist.
- Den Ton der Live-Ausgabe bekommen.
- Das Rechenbudget sprengen oder Audio-Werte am NaN-Schutz vorbeischieben (gleicher Prüfer, gleiche Kostenregel).

### 3.5 Prompt-Injection

Texte aus Dateien landen beim KI-Client und können Anweisungen enthalten: Patch-Name, `meta` (Autor, Beschreibung, Lizenz, Tags), Slot-, Regler- und Macro-Namen und **Formeltexte**. Eine fehlerhafte Formel wird gespeichert, wie sie ist. Sie kann beliebigen Text enthalten. Auch Fehlermeldungen zitieren daraus. Dasselbe gilt für Namen aus Deinem Preset-Ordner, für Baustein-Dateien und für den Spurnamen vom Host.

- Diese Texte stehen nur in benannten Feldern unter `structuredContent`, unter `untrusted`. Nie in Werkzeugbeschreibungen, `instructions` oder Hinweistexten.
- Längen begrenzen, Steuerzeichen und unsichtbare Unicode-Zeichen entfernen oder maskieren.
- Das gilt auch in der Gegenrichtung: Text, den die KI schreibt (Namen, Beschreibung), wird begrenzt und gesäubert, bevor er in Patch oder Datei landet (5.3).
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
| Arbeit | Render, Trockenlauf, Würfel | Arbeitet nur auf Kopien |
| Preset-Bibliothek | liest und schreibt Preset-Dateien (`SPEC-presetverwaltung`, Abschnitt 9) | Fasst `Session` nie an |

**Auftrag:** Der Server-Thread stellt einen Auftrag in eine Warteschlange und wartet höchstens 2 s. Der Message-Thread holt ihn ab. Beide Seiten „beanspruchen“ den Auftrag atomar: Läuft die Zeit ab, wird er verworfen und **nie später ausgeführt** (`SQN-M007`). Hat die Ausführung schon begonnen, wartet der Server auf das Ergebnis. **Warum:** Sonst meldet er einen Fehler, und die Änderung passiert trotzdem. Ein modaler Dialog oder ein beschäftigter Host führt so zu einer klaren Meldung statt zu einem Hänger.

Beim Abbau wartet der Message-Thread nie auf einen Server-Thread, der auf ihn wartet (Verklemmung). Zuerst werden alle Aufträge abgesagt.

**Vorbild:** `src/plugin/DevMailbox.cpp` zeigt „nur der Message-Thread, aus dem Zeitgeber, atomar beansprucht“. Für Sicherheit ist es kein Vorbild (kein Token, keine Prüfungen, nur Entwickler-Build).

**Weg in die Session:**

- Änderungen laufen über `SqnProcessor::execute()`, damit der Host Gesten sieht. Mehrere Befehle einer Anfrage werden ein `Batch`: alles oder nichts, ein Undo-Schritt. *(Stand 29.12.2026: Der Server ruft `SqnProcessor::execute()` nicht auf. `McpLink::execute` schließt eine offene Mausrad-Geste und führt den Befehl direkt an der `Session` aus, damit ein wartender Ladevorgang des Hosts die schon geprüfte Anfrage nicht überholt.)*
- Zieht gerade jemand an einem Regler (`Session::inGesture()`), wird Schreiben mit `SQN-M009` abgelehnt. **Warum:** Sonst verschmilzt die KI-Änderung mit Deinem Undo-Schritt.
- Ein Patch wird mit `parsePatch` und `makeSetPatch` geladen, wie in `SqnEditor::loadFile`. **Nicht** mit `Session::loadFromBytes`: das löscht den Verlauf.

**Revisionsnummer:** Jedes Ändern nennt `revision`. Passt sie nicht: `SQN-M006` mit der aktuellen Nummer. Aber `Session::revision()` zählt auch Host-Automation (`executeFromHost`). Bei laufender Automation wäre jede Änderung ein Konflikt. Der Server bekommt deshalb eine eigene Nummer im Kern, die Host-Werte nicht zählt (entschieden O11). `SPEC-wuerfel` braucht denselben Zähler. Zusammen mit `instance_id` und Revision ist jede Anfrage in sich vollständig.

## 5. Werkzeuge

Werkzeuge, die eine Instanz betreffen, verlangen `instance_id`; wer etwas ändert oder speichert, zusätzlich `revision`. Ohne `instance_id` gehen `list_instances`, `get_reference`, `list_presets`, `get_preset`, `list_blocks` und `get_block`, außerdem `render_preview` mit `draft`, `draft_id` oder `preset_id` (5.2) und `save_preset` mit `draft` oder `draft_id` (5.3). Änderungen antworten mit `{revision, changed, problems[], warnings[]}`; `problems` kommt aus `Session::status()`. Regler heißen wie in Formeln (`k1`, `m1`), intern zählt der Befehl ab 0. Slots werden mit `SlotId` angesprochen, nie mit Position. Die Liste ist sortiert und immer gleich (Vorgabe der [Tools-Seite](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)). Lesende Werkzeuge tragen den Hinweis `readOnlyHint`; er ist nur ein Hinweis und kein Schutz.

| Name | Eingabe | Ergebnis | Vorhandener Befehl / Funktion | Fehler |
| --- | --- | --- | --- | --- |
| `list_instances` | – | Kennung, Anzeigename, Revision | neu (Instanzliste) | – |
| `get_patch` | `if_revision?` | Patch-JSON, Revision oder „unverändert“ | `serializePatch(Session::document())` | M005 |
| `get_status` | – | Fehler je Slot, Kosten, Stimmen | `Session::status()` | M005 |
| `validate_formula` | `slot`, `text` | Fehler mit Position, Warnungen; ändert nichts | Trockenlauf: `Session` ohne Exchange auf einer Kopie, `makeFormulaEdit`; `boundConstantWarnings` | P, C001, C013 |
| `set_formula` | `slot`, `text` | Änderung; eine fehlerhafte Formel wird abgelehnt (O12) | Trockenlauf, dann `makeFormulaEdit` (`SetFormula` + `RebindConstants`) | P, C001, C007, C013, C024 |
| `edit_slots` | Liste: hinzufügen, entfernen, verschieben, Rolle, Name, Option | Änderung | `AddSlot`, `RemoveSlot`, `MoveSlot`, `SetRole`, `SetSlotName`, `SetSlotOption` | C001–C009, C021, C027, P027–P031 |
| `set_knob` | Liste: `knob`, `value?`, `default?`, `range?`, `name?` | Änderung | `SetParam`, `SetParamDefault`, `SetParamRange`, `RenameParam` | C008–C012, C022 |
| `set_macro` | `macro`, `value?`, `name?`, `bind?`/`unbind?` (Ziel: Regler oder Filter-Resonanz) | Änderung | `SetParam`, `RenameParam`, `BindMacro`, `UnbindMacro`, `BindResonanceMacro`, `UnbindResonanceMacro` | C008–C012 |
| `set_constant_binding` | `slot`, `ordinal`, `knob` oder `id` | Änderung | `BindConstant`, `UnbindConstant` | C014–C017 |
| `number_to_knob` | `slot`, `ordinal` | Änderung, dazu Regler, Wert, Bereich | `planNumberKnob` („Zahl zum Regler“, ein Undo-Schritt) | C001, C015, C017, M019, M020 |
| `set_setting` | `name`, `value` (Namen aus `settingInfo`) | Änderung | `SetSetting`, `SetPatchName` | C010, C011, M011 |
| `set_effect` | Effekt-Regler, `value?`, Macro-Bindung | Änderung | `SetSetting`, `BindEffectMacro`, `UnbindEffectMacro` | C011, M011 |
| `set_morph` | Knoten oder XY-Pad, Position | Änderung | `SetMorph`, `SetXy`, `SetParam` | C025, C026, P036–P039 |
| `list_blocks` | `role?`, `category?` | Bausteine: `id`, Version, Namen, Tooltip, Rollen, Herkunft; dazu Ladefehler | `BlockLibrary`: `list`, `diagnostics` | B |
| `get_block` | `id` | die ganze geprüfte Definition | `BlockLibrary`: `get` | M016 |
| `insert_block` | `slot`, `id`, `update_versions?` | Änderung (ein Undo-Schritt) | `BlockLibrary`: `makeInsertCommand` | M016, M017, C, P |
| `roll_dice` | `mode` (`new` oder `mutate`), `type` (`kick`, `bass`, `arp`, `pad`, `stab`, `fx`), `strength` 0–100, `seed?` | Änderung, dazu Seed-Code und Zahl der Versuche | `Dice`: `roll`, dann `SetPatch` | D001–D005, M009 |
| `undo` | – | Änderung | `Session` Rückgängig, nur eigene Schritte (O16) | M015 |
| `list_presets` | `category?`, `text?`, `limit?`, `offset?` | Presets (Werk und Deine) sowie Vorlagen und ganze Klänge, je mit `id`, Name, Kategorie, Tags; was mitgeliefert ist, in einer eingegrenzten Liste auch mit Beschreibung | `PresetLibrary`, `builtinTemplates()` | R001, R008 |
| `get_preset` | `id` aus der Liste | der ganze Patch dieses Eintrags, ohne ihn zu laden (13.11) | `PresetLibrary`, `serializePatch` | M010 |
| `load_preset` | `id` aus der Liste | Änderung (rückgängig machbar) | `makeSetPatch` | M010, M014 |
| `load_patch` | Patch-JSON | Änderung (rückgängig machbar) | `parsePatch`, `makeSetPatch` | F001–F016, C, P, M014 |
| `save_preset` | `name`, `category?`, `tags?`, `description?`, `draft?`, `draft_id?`, `changes?` | gespeicherter Name und `clicks`, beim Entwurf auch Pegel und `draft_id` | `PresetLibrary`, `serializePatch`, `diceProbe` | R001–R004, R008, M004, M009, M011, M021, M022 |
| `get_proposal` | `proposal_id` | wartet, übernommen, abgelehnt oder verfallen | neu (Abschnitt 7) | M005, M008 |
| `render_preview` | `note?`, `velocity?`, `hold_seconds?`, `notes?`, `bpm?`, `macro_test?`, `include_picture?`, `include_audio?` (Standard `false`), `draft?`, `draft_id?`, `changes?`, `category?`, `preset_id?` | Messwerte immer, Bild und Ton nur auf Wunsch (5.2) | neu, aus `core/tools/render_lib.h` (`measure`) | M005, M009, M010, M011, M012, M018, M022 |
| `get_reference` | `name?` | Referenzeintrag oder Liste | `functions.json` | M013 |

**Messwerte (entschieden O14):** Spitze, True Peak, LUFS, RMS, DC, Zahl der NaN/Inf-Werte. Das gibt es in `render_lib.h` schon und kommt in Version 1. Helligkeit und Attack (Plan) kommen später. (Seit 26.12.2026 gibt es sie, mit weiteren Werten, siehe 5.2.) Gerendert wird mit eigenem `Synth` auf einer Kopie, außerhalb von Audio- und Message-Thread.

**Bausteine.** Der Server nutzt genau die vier Aufrufe aus `SPEC-bausteine`, Abschnitt 11, und nennt Bausteine nur über die `id`. Alles Weitere folgt Abschnitt 6 dort: freie Regler, Namen in der Sprache Deiner Oberfläche, alles als ein Schritt. Steckt im Patch eine andere Version desselben Bausteins, fragt die Oberfläche „Alle Aufrufe umstellen?“. Ohne `update_versions: true` lehnt der Server deshalb ab (`SQN-M017`).

**Würfel.** Der Server ruft dieselbe Funktion wie die Knöpfe (`SPEC-wuerfel`, Abschnitt 15). Sie läuft auf dem Arbeits-Thread und darf länger als die 2 s aus Abschnitt 4 dauern; erst das fertige Ergebnis geht als Auftrag an den Message-Thread. Sperren, Sicherheitsnetz, Verlauf und die Regeln zum Verwerfen gelten unverändert: Hast Du inzwischen etwas geändert, verfällt der Wurf (`SQN-M006`). Ein Klick von Dir hat Vorrang (`SQN-M009`). Sperren setzt oder löst der Server nicht.

**Presets laden.** `id` ist der Schlüssel aus der Liste (`factory:<id>`, `user:<Dateiname>`, dazu die Vorlagen und ganzen Klänge). Der Server vergleicht ihn mit den Dateinamen der Liste und baut daraus nie einen Pfad. Er liest dafür nur die Datei, die der `id` entspricht, für Mitgeliefertes gar keine (**warum:** ein voller Ordner mit großen Dateien braucht Sekunden zum Lesen). Namen, Tags, Beschreibungen und Schlüssel Deiner eigenen Presets stehen unter `untrusted`. Bei `load_preset` und `load_patch` bleibt der Master-Regler stehen (V16 in `SPEC-presetverwaltung`; für `load_patch` entschieden von Maxx am 23.12.2026, anders als bei „Patch-Datei laden“ von Hand). **Warum:** Sonst könnte es durch die KI plötzlich lauter werden. Beide lassen den Limiter, wie er ist (3.4). `load_patch` lehnt außerdem einen Patch mit fehlerhafter Formel ab (O12, die KI soll keinen kaputten Stand hinterlassen).

**Ganzer Patch wechselt.** Bei `load_patch`, `load_preset`, `roll_dice` und dem `undo` davon gilt die Regel für gehaltene Noten (`SPEC-presetverwaltung`, 9.1): Gehaltene Tasten starten mit dem neuen Klang neu.

**Rückgängig (entschieden O16).** `undo` nimmt genau den obersten Schritt im Verlauf zurück, und nur, wenn er „Von MCP“ ist. Sonst `SQN-M015`. **Warum:** Die KI nimmt nie Deine Arbeit zurück. Ein Wiederholen-Werkzeug gibt es nicht. Gespeicherte Presets bleiben, Rückgängig betrifft nie Dateien.

Knotenlagen (`SetNodePos`) bietet der Server nicht an, sie ändern den Klang nicht. `list_blocks`, `get_block`, `insert_block`, `roll_dice`, `list_presets` mit eigenen Presets und `save_preset` brauchen Teile aus Phase 3 (Baustein-Bibliothek, Würfel, Preset-Bibliothek). *(Stand 29.12.2026: alle gebaut.)*

`set_formula` nennt in der Antwort zusätzlich `slot` und `role`. **Warum:** Ein kleines Modell schrieb eine Hüllkurve in den Pitch-Slot und meldete Erfolg.

**Warnungen statt stiller Wirkungslosigkeit:** Ein gebundener Regler ignoriert seinen Wert; ein automatisierter Regler wird vom Host überschrieben. Das Ergebnis sagt es.

### 5.1 Fehler

Zwei Arten ([Tools, Error Handling](https://modelcontextprotocol.io/specification/2026-07-28/server/tools#error-handling)):

- **Protokollfehler** (JSON-RPC): kaputte Anfrage, unbekanntes Werkzeug.
- **Werkzeugfehler** (`isError: true`): alles, was das Modell beheben kann. Mit `{id, message, hint, position?}`, Text englisch.

`P`, `C`, `F`, `B`, `D`, `R` sind die Kennungen der anderen Kataloge (`SQN-…`). Neu ist `M` (in der Formelsprache reserviert), eigene Datei `core/errors/errors_mcp.json`, Zahlen ab 7000 (heute belegt oder verplant: 3000 Themes, 4000 Bausteine, 5000 Würfel, 6000 Presets; beim Bauen prüfen). Jede Kennung braucht Text (DE/EN) und Hilfeseite:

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
| M009 | gerade nicht möglich (Geste, Offline-Bounce, Render oder Wurf läuft) | 200 |
| M010 | Preset unbekannt | 200 |
| M011 | diese Einstellung darf MCP nicht ändern | 200 |
| M012 | Render-Grenze überschritten | 200 |
| M013 | Referenzeintrag unbekannt | 200 |
| M014 | Warnung: Limiter-Einstellungen des Patches nicht übernommen, Deine gelten | 200 |
| M015 | nichts zurückzunehmen: der oberste Schritt ist nicht von MCP | 200 |
| M016 | Baustein unbekannt | 200 |
| M017 | im Patch steckt eine andere Version dieses Bausteins | 200 |
| M018 | Warnung: Ton nicht mitgeschickt, „Ton an die KI senden“ ist aus | 200 |
| M019 | kein freier Regler für eine Zahl | 200 |
| M020 | aus dieser Zahl kann kein Regler werden (Grund steht im Hinweis) | 200 |
| M021 | Entwurf nicht gespeichert: Die Prüfung hat ihn abgelehnt (5.3) | 200 |
| M022 | Diesen Entwurf (`draft_id`) gibt es nicht mehr (5.2) | 200 |
| M023 | Werkzeug abgeschaltet: „Nur Grundwerkzeuge“ ist an (13.18) | 200 |

M001–M004 erscheinen im Aktivitätsprotokoll; die Antwort selbst bleibt knapp.

*(Stand 29.12.2026: Die Spalte „HTTP“ nennt den Fall, in dem die Anfrage schon am Server scheitert. M001, M003 und M004 kommen auch als Werkzeugfehler mit Status 200: nach dem Erneuern des Tokens (13.16), bei einer zu großen Antwort (13.17) und an den Grenzen von `save_preset`.)*

**Grenzen für einen Client, der allein arbeitet (26.12.2026):** Die Fehler der Grenzen sagen, ob und wann er es noch einmal versuchen kann: `retry` (ja/nein) und `retry_after_seconds` im Fehler, bei HTTP 429 der Kopf `Retry-After`. **Warum:** Ohne Person am Rechner muss der Client selbst wissen, ob Warten hilft.

### 5.2 `render_preview`: Messwerte und Ton (entschieden O13)

**Entschieden:** Die KI darf neben den Messwerten auch den Ton der Probe-Wiedergabe bekommen. Grund (Maxx): Neuere Modelle können hören.

**Entwurf (26.12.2026).** Mit `draft` (ein ganzer Patch wie bei `load_patch`, als Objekt oder Text) spielt `render_preview` diesen statt des Patches der Instanz. Er wird geprüft und kompiliert wie bei `load_patch`, samt Kostenregel; Master und Limiter bekommen die Standardwerte. Antwort und Messwerte sind dieselben, dazu `draft: true`. An der Instanz ändert sich nichts: keine Revision, kein Undo-Schritt, kein Vorschlag, nichts wird geschrieben. Wird die Instanz während des Renderns geschlossen, bricht es ab (`SQN-M005`).

**Preset (26.12.2026).** Mit `preset_id` (eine `id` aus `list_presets`, wie bei `get_preset`: eigenes oder Werks-Preset, Vorlage, ganzer Klang) spielt `render_preview` dieses Preset, ohne es zu laden. Geprüft wird wie beim Entwurf (kompiliert, Kostenregel), Master und Limiter bekommen die Standardwerte, die Antwort trägt `preset: true`. Die `id` wird nur mit der gelesenen Liste verglichen, nie als Pfad benutzt; unbekannt: `SQN-M010`. Nichts wird geschrieben. **Warum:** Zum Nachprüfen eines gespeicherten Klangs musste die KI vorher den ganzen Entwurf noch einmal schicken.

**Genau eine Quelle je Aufruf:** der Patch der Instanz, `draft`, `draft_id` oder `preset_id`. Zwei zusammen sind ein Fehler (`-32602`). `instance_id` braucht nur der Patch der Instanz; sonst darf sie fehlen. Wird trotzdem eine genannt, muss es sie geben (`SQN-M005`), und ihr Schließen bricht das Rendern ab. „Ton an die KI senden“ gilt für alle Instanzen gleich und damit auch ohne `instance_id`.

**Entwurf nur einmal schicken (26.12.2026).** Ein Entwurf, der die Prüfung besteht, bekommt eine `draft_id`. `render_preview` und `save_preset` nehmen sie statt `draft`, auf Wunsch mit `changes`: bis zu 32 Änderungen, je eine aus `{slot, formula}`, `{knob oder macro, value, min, max}` (`value` ist auch der neue Standardwert) oder `{setting, value}`. Die Änderungen laufen durch dieselben Befehle wie die Änderungs-Werkzeuge, mit denselben Fehlern; Master und Limiter bleiben gesperrt (`SQN-M011`). Danach wird alles wieder wie ein neuer Entwurf geprüft und unter einer neuen `draft_id` gemerkt. **Warum:** Die KI schickte für jede geänderte Zahl den ganzen Patch noch einmal; das kostet Text und bringt Abschreibfehler.

- Gemerkt wird nur, was der Client selbst als Entwurf geschickt hat, nie Dein Patch oder ein Preset. Es kommt nichts Neues zum Lesen dazu.
- Nur im Arbeitsspeicher, je Programm, höchstens 16 Entwürfe zu je höchstens 128 KiB (größere bekommen keine `draft_id`). Der am längsten unbenutzte fällt heraus.
- Die ids sind zufällig (8 Byte). Nach dem Erneuern des Tokens gilt keine mehr. Unbekannt: `SQN-M022`.

**Knackser (26.12.2026).** Jede Antwort hat `clicks`: Sprünge im Pegel, die man als Knacken hört. Dafür wird eine Kopie gespielt, in der jeder Oszillator statt seiner Welle eine feste Zahl ausgibt, Shaper sie durchreichen, Filter und Effekte aus sind (Note 44, 2,6 s gehalten, 3 s lang). Übrig bleibt der Verlauf des Pegels aus Amp und Gate. Den Gleichspannungsfilter am Ausgang rechnet SQN dabei zurück. Ein Sprung ist eine Stelle, an der sich die Steigung plötzlich um mehr als 0,7 % der Spitze je Sample ändert. **Warum so:** Ein Sprung kann sich so nicht im Nulldurchgang einer Welle verstecken, und eine Welle kann keinen vortäuschen. Die ersten 0,1 s zählen nicht (ein harter Anschlag ist erlaubt).

| Feld | Bedeutung |
| --- | --- |
| `count` | Zahl der Sprünge (Stellen näher als 20 ms zählen als eine) |
| `seconds` | die ersten 8 Zeitpunkte seit dem Tastendruck (bei 0 beginnt auch Beat 0) |
| `strength` | wie weit sich der Pegel an der stärksten Stelle innerhalb von 2 ms bewegt, 1 = ganz |

`clicks` ist `null` bei der Marke `arp` (ein Arpeggio schlägt absichtlich neu an) oder wenn die Zeit nicht reichte. Kein Werks-Preset wird gemeldet (Test). **Grenze:** Die Vorlage „arpeggio“ und die ganzen Klänge „golden-melody“ und „euclid-perc“ werden gemeldet, weil sie in jedem Schritt wirklich neu ansetzen.

**Klickende Schrittuhr (27.12.2026).** Manche Patches nehmen einen Pitch-Slot als Uhr (z. B. `frac(beat*4)/4`) und rechnen in einer Osc- oder Shaper-Formel daraus eine Hüllkurve. Ein Pitch-Slot wird nur alle 32 Samples gerechnet und dazwischen gerade verbunden: Beim Sprung läuft die Uhr in 0,67 ms rückwärts durch die ganze Hüllkurve, man hört einen Knacks. `clicks` sieht das nicht (und ist bei Arpeggios `null`). Findet SQN so etwas, haben `render_preview` und `save_preset` zusätzlich `clock_clicks`: `{"slots":[n],"hint":"…"}`; der Satz nennt die Abhilfe (Rolle `osc` für den Uhr-Slot: je Sample gerechnet, nur von anderen gelesen). Gespeichert wird trotzdem, sonst fehlt das Feld.

So wird geprüft: Kandidaten sind Pitch-Slots, die springen, von Osc oder Shaper gelesen werden, kein Gedächtnis haben (`integ`, `smooth`, `phasor` …) und keine `pitch_source` sind. Dann wird eine Kopie zweimal gespielt, wie sie ist und mit den Kandidaten je Sample (Note 48, 174 BPM, höchstens 3 s; bei einem Fund endet es dort). Alle Oszillatoren stehen dabei fest an drei Stellen ihrer Welle. Gemeldet wird, wenn die normale Kopie nahe einem Sprung mehr als 0,2 % der Spitze außerhalb dessen liegt, was die je Sample gerechnete in ±1 ms tut. **Warum so:** Eine harte Stufe je Sample ist gewollt; falsch ist nur, was zwischen zwei Takten an Werten dazukommt. Stehende Oszillatoren machen beide Läufe vergleichbar. **Gemessen** an KI-Presets: 40 von 43 bekannten Knacksern gefunden, 2 Meldungen unter 64 korrigierten Kopien, unter den Werks-Presets nur `clay-circle` (echt). **Grenzen:** Schritte, die erst nach 3 s bei 174 BPM kommen, und Knackser, bei denen die falschen Werte im Bereich der richtigen bleiben, werden nicht gefunden. An der Engine und am Klang ändert die Prüfung nichts.

**Vorab sagen, was beim Speichern abgelehnt würde (26.12.2026).** Bei `draft` und `draft_id` läuft die Prüfung von `save_preset` (5.3) schon in der Vorschau und steht unter `save_check`: `{would_save: true, lufs, patch_gain_db}` oder `{would_save: false, refusal: {…}}` mit denselben Worten wie die Ablehnung. Mit `category` wird die Phrase dieser Kategorie benutzt. Die Prüfung hat höchstens 6 s von den 10 s; reicht das nicht, steht `save_check: null`. **Warum:** „Klingt nie aus“ zeigte sich sonst erst beim Speichern.

**Tonhöhe je Note (26.12.2026).** Jeder Eintrag von `notes` in der Antwort hat `pitch_hz` und `pitch_cents_from_note`, gemessen dort, wo er gehalten wird und keine andere Note gehalten ist (mindestens 0,15 s), sonst `null`.

**Was gerendert wird.** Der Patch der Instanz, der Entwurf oder das Preset, offline, auf einer Kopie, nie die Live-Ausgabe. Eine Note oder die Liste `notes`, danach der Ausklang, zusammen immer 4 s; 48 kHz; 120 BPM (oder `bpm`) ab Beat 0; Regler und Macros wie im Patch, Effekte und Limiter wie eingestellt, Master fest auf Standard (−6 dB), damit Deine Abhörlautstärke das Ergebnis nicht ändert. **Warum:** Gleicher Patch und gleiche Angaben geben gleichen Ton (auch beim Rauschen, `SPEC-formelsprache-v2.0`, 2.2), zwei Proben sind so vergleichbar. Ohne `draft` und `preset_id` wird der Stand im Plugin gerendert, nie ein noch wartender Vorschlag.

**Parameter,** alle freiwillig (Standardwerte sind Startwerte):

| Name | Bereich | Standard |
| --- | --- | --- |
| `note` | MIDI 0 bis 127 | 48 (C3) |
| `velocity` | 1 bis 127 | 100 |
| `hold_seconds` | 0,05 bis 4 | 3 |
| `include_audio` | Ja oder Nein | Nein |
| `preset_id` | `id` aus `list_presets`, statt `draft` | – |
| `notes` | 1 bis 16 Einträge `{note, start_seconds?, hold_seconds?, velocity?}`, statt `note` | – |
| `bpm` | 20 bis 300 | 120 |
| `macro_test` | Ja oder Nein | Nein |
| `include_picture` | Ja oder Nein | Nein |

**Warum die Note wählbar ist:** Ein Kick gehört eine Oktave tiefer geprüft als ein Lead, und ein kurzer Schlag klingt anders als eine gehaltene Fläche. In Deiner DAW erklingt dabei nichts. Das Ergebnis nennt die benutzten Werte. Die Messwerte kommen **immer** und sind für sich vollständig.

**Mehrere Noten (26.12.2026).** `notes` ist ein Akkord (gleicher Start) oder eine kurze Folge. `velocity` und `hold_seconds` der Anfrage sind der Standard für jeden Eintrag; ohne eigene Dauer endet ein Eintrag spätestens bei 4 s. Start plus Dauer über 4 s: `SQN-M012`. `note` und `notes` zusammen sind ein Fehler. Die Antwort nennt dann `notes` statt `note`, `velocity` und `hold_seconds`. Ein Aufruf ohne die neuen Angaben gibt dieselben bisherigen Werte wie vorher.

**Wie der Klang ist (26.12.2026).** Zusätzlich zu den Pegeln unter `measurements` steht unter `sound`, was eine KI wissen muss, die nicht hören kann. Gerechnet wird nur mit den Grundrechenarten, der Wurzel und der eigenen Mathematik-Bibliothek. **Warum:** Gleicher Ton gibt auf jedem Rechner gleiche Werte. Was keinen Sinn hat (Stille, mehrere Tonhöhen), ist `null`.

| Feld | Bedeutung |
| --- | --- |
| `silent` | Spitze unter −100 dBFS; dann ist alles andere `null` |
| `brightness_hz` | Schwerpunkt des Spektrums (nach Amplitude gewichtet) |
| `energy_share` | Anteile der Energie in fünf Bändern: unter 80, 80–300, 300–2000, 2000–8000, über 8000 Hz; zusammen 1 |
| `noise_share` | 0 = nur Töne, 1 = nur Rauschen. Gezählt wird, wie gleichmäßig die Energie je Oktave verteilt ist; schnell gleitende Tonhöhe (Kick) zählt teils mit |
| `attack_ms` | vom Start der ersten Note (oder des ersten Akkords) bis 70 % (−3 dB) der lautesten Stelle, bevor sie losgelassen wird oder die nächste beginnt |
| `decay_ms` | bis der Pegel 20 dB unter die lauteste Stelle gefallen ist, noch während gehalten; `null`: er fällt nicht so weit |
| `level_at_release_db` | Pegel beim Loslassen gegen die lauteste Stelle (0 = hält, unter −40 = schon ausgeklungen) |
| `release_ms` | vom letzten Loslassen bis 40 dB unter die Spitze |
| `still_sounding_at_end` | klingt nach 4 s noch; dann ist `release_ms` `null` |
| `pitch_hz`, `pitch_cents_from_note` | gefundener Grundton und Abstand zur gespielten Note (−1200 = eine Oktave tiefer); `null` ohne klare Tonhöhe oder bei verschiedenen Noten |
| `stereo_width` | Anteil der Seite: 0 = Mono, 0,5 = unabhängige Kanäle oder nur einer, 1 = gegenphasig |
| `mono_loss_db` | Pegelverlust, wenn links und rechts addiert werden (0 = keiner, −3 = unabhängig) |
| `left_minus_right_db` | Schieflage zwischen den Kanälen |

`decay_ms` und `level_at_release_db` gibt es nur, wenn alle Noten gleichzeitig beginnen. Die Orientierung („ab hier dunkel“) steht in der Anleitung für die KI (`preset_guide`) und ist an den Werks-Presets gemessen.

**Warum nur die erste Note (26.12.2026):** Ein KI-Client maß bei einer Tonfolge 844 ms, weil eine lautere spätere Note den Wert nach hinten zog. Die Werte aller 34 Werks-Presets sind unverändert.

**Macro-Test (26.12.2026).** Mit `macro_test: true` wird jedes Macro, das etwas treibt (eine Formel liest es, oder es ist an Regler, Effekt oder Resonanz gebunden), mit denselben Noten auf 0 und auf 1 gerendert; alles andere bleibt. Je Macro: `level_change_db` (LUFS), `brightness_change_octaves`, `spectrum_change_db` (mittlerer Unterschied der Halboktav-Bänder über die Zeit, ohne den Pegelunterschied), `width_change`, `attack_change_ms` und `release_change_ms` (Änderung von Einschwingen und Ausklang; `null`, wenn eines davon nicht messbar ist) und ein `verdict` (`no_audible_effect`, `changes_the_sound`, `much_louder_at_1` und `much_quieter_at_1` ab 6 dB, `silent_at_0`, `silent_at_1`, `silent`). Die 10 s Rechenzeit gelten für alles zusammen; was nicht mehr passt, steht unter `not_tested`. **Warum:** Lieber ein ehrlicher Teil als ein Fehler. Welche Macros das trifft, hängt vom Rechner ab, die Werte selbst nicht.

**Bild (26.12.2026).** Mit `include_picture: true` kommt ein PNG (760 × 490) als weiterer Eintrag in `content` (`type` `image`, `mimeType` `image/png`, [Schema](https://modelcontextprotocol.io/specification/2026-07-28/schema), `ImageContent`): oben der Pegel über der Zeit (Spitze hell, Mittel dunkel, dBFS), in der Mitte die gespielten Noten, unten ein Spektrogramm mit logarithmischer Frequenzachse (30 Hz bis 20 kHz, Farbskala 0 bis −80 dB). Das letzte Loslassen ist als „release“ markiert. Den PNG-Schreiber und die kleine Schrift hat SQN selbst, es gibt keine neue Abhängigkeit. Ein Bild ist je nach Klang etwa 10 bis 130 KiB groß (gemessen an den Werks-Presets), mit Ton zusammen bleibt die Antwort unter 1,5 MiB.
**Das Bild ist immer erlaubt, wie die Messwerte, auch wenn „Ton an die KI senden“ aus ist** (entschieden, 26.12.2026). **Warum:** Es zeigt nur eine Probe-Wiedergabe des Patches, nie Dein Spiel, und sagt dasselbe wie die Messwerte, nur als Bild. Der Schalter gilt weiter für die WAV.

**So kommt der Ton zurück** ([Tools-Seite, Tool Result und Audio Content](https://modelcontextprotocol.io/specification/2026-07-28/server/tools#audio-content), Typ `AudioContent` im [Schema](https://modelcontextprotocol.io/specification/2026-07-28/schema)):

```json
{
  "resultType": "complete",
  "content": [
    {"type": "text", "text": "{\"measurements\": {…}, \"audio\": {…}}"},
    {"type": "audio", "data": "<base64>", "mimeType": "audio/wav", "annotations": {"audience": ["assistant"]}}
  ],
  "structuredContent": {"measurements": {…}, "note": 48, "velocity": 100, "hold_seconds": 3.0, "audio": {"requested": true, "included": true, "channels": 2, "seconds": 4.0}}
}
```

- Der Ton ist ein Eintrag in `content`: `type` `audio`, `data` base64, `mimeType` `audio/wav`. `annotations` sind freiwillig.
- Die Messwerte stehen in `structuredContent`. Die Seite sagt, ein Werkzeug **sollte** dasselbe JSON zusätzlich als Text liefern; das tun wir. Mit `outputSchema` **muss** das Ergebnis dazu passen.
- Der Ton steht **nicht** auch in `structuredContent`. Er wäre sonst doppelt so groß.

**Format: WAV, PCM 16 Bit, 48 kHz.**

| Wahl | Grund |
| --- | --- |
| WAV | verlustfrei, braucht keine fremde Kodier-Bibliothek. `audio/wav` ist das Beispiel der Spezifikation |
| 16 Bit | reicht zum Beurteilen; ein Drittel kleiner als 24 Bit. Werte über Vollaussteuerung werden abgeschnitten (nur möglich, wenn Dein Limiter aus ist), die Messwerte zeigen die echte Spitze |
| 48 kHz | die Rate der Probe-Wiedergabe, kein Umrechnen |
| Stereo, wenn nötig | Breite durch Unison und Effekte gehört zum Klang. Sind beide Kanäle Sample für Sample gleich, wird Mono geschickt: halbe Größe, nichts geht verloren |

**Größe bei 4 s:**

| Fall | WAV-Datei | als base64 (mal 4/3) |
| --- | --- | --- |
| Stereo | 48 000 × 4 s × 2 Kanäle × 2 Byte + 44 = 768 044 Byte | 1 024 060 Zeichen, knapp 1 MiB |
| Mono | 384 044 Byte | 512 060 Zeichen, etwa 500 KiB |

Das passt in die 4-s-Grenze aus 3.3 und in die Antwort-Grenze von 1,5 MiB. Die 2 MiB für den Körper gelten für Anfragen und sind nicht berührt.

**Clients und Modelle ohne Hören.** Die Revision 2026-07-28 hat keine Angabe, mit der ein Client sagt, dass er Ton versteht (`ClientCapabilities` im [Schema](https://modelcontextprotocol.io/specification/2026-07-28/schema) kennt keine), und das Schema sagt: Anbieter können unterschiedliche Audio-Typen unterstützen. Der Server kann es also nicht wissen. Deshalb ist der Ton aus, bis die Anfrage ihn verlangt, und alles Wichtige steht auch ohne ihn im Ergebnis. Die Werkzeugbeschreibung sagt: groß, nur anfordern, wenn Du hören kannst.

**Keine Datei.** Die WAV entsteht nur im Speicher und wird nach der Antwort verworfen. Der Server schreibt nichts auf die Platte, nennt keinen Pfad und hebt nichts auf. Was der Client mit der Antwort macht, bestimmt er selbst.

**Datenschutz und Schalter.** Mit Ton geht der Klang Deines Patches an den Anbieter Deines KI-Programms.

**(entschieden, Maxx, 23.12.2026)** Ein eigener Schalter **„Ton an die KI senden“**, neben „KI-Zugriff“, Standard **aus**, gleiche Geltung (je Installation), mit dem Hinweis: „Die KI bekommt eine 4-Sekunden-Probe Deines Klangs. Dein KI-Programm schickt sie an seinen Anbieter.“ Verlangt eine Anfrage Ton, während der Schalter aus ist, kommt **kein Fehler**, sondern die Messwerte plus `audio.included: false`, `reason` und die Warnung `SQN-M018`. **Warum:** O13 erlaubt Ton grundsätzlich; ob er an den Anbieter geht, ist eine eigene Wahl zum Datenschutz.

### 5.3 `save_preset` (entschieden O15)

Die KI darf den aktuellen Patch oder einen eigenen Entwurf als **neues** Preset in Deiner Bibliothek speichern. Sie überschreibt, benennt und löscht nie etwas und nennt nie einen Pfad. Es gelten die Regeln aus `SPEC-presetverwaltung-v0.1.md`, Abschnitte 3, 4, 7 und 9.

| Punkt | Regel |
| --- | --- |
| Ziel | immer Dein Ordner `Presets/`, der Dateiname ist der Name plus `.sqnpatch` |
| Name | 1 bis 64 Zeichen; keine `/ \ :`, keine Steuerzeichen oder unsichtbaren Zeichen, nicht mit `_` oder `.` am Anfang. Sonst `SQN-R003`; der Name wird nie still verändert |
| Name vergeben | Über Werk und Eigene, ohne Groß/Klein und Unicode-Schreibweise (V12). **Es wird nichts gespeichert**: `SQN-R004` mit dem nächsten freien Vorschlag („Bass 2“). Die KI ruft mit einem neuen Namen erneut auf |
| Kategorie | eine der acht Kennungen. Sie ersetzt vorhandene Kategorie-Tags. Ohne Angabe bleiben die Tags, wie sie sind |
| Tags | nur Kennungen aus der festen Liste, höchstens 16; das Schema nennt sie, die Ablehnung auch. Die Marke `ai` setzt SQN selbst (13.11) |
| Beschreibung | Englisch, höchstens 1024 Zeichen; Steuerzeichen (außer Zeilenumbruch) und unsichtbare Zeichen werden entfernt. Ohne Angabe bleibt die vorhandene |
| Autor und Lizenz | nicht setzbar; sie kommen aus dem geladenen Patch (V14) |
| Schreiben | atomar über eine versteckte Zwischendatei; der letzte Schritt ersetzt nie eine vorhandene Datei, auch wenn sie gerade erst entstanden ist |
| Grenzen | Datei höchstens 1 MiB; liegen schon 2000 Dateien im Ordner, lehnt MCP ab (`SQN-R008`), weil die neue Datei sonst unsichtbar bliebe. Schreibfehler: `SQN-R001`, `SQN-R002`. *(Stand 29.12.2026: MCP hört schon 100 Dateien früher auf, ab 1900, und meldet dann `SQN-M004`; 13.6.)* |
| Instanz | bleibt unverändert: kein neuer Name im Patch, kein Undo-Schritt, keine neue Revision |

**Mit Bestätigungsmodus** wird auch das Speichern ein Vorschlag: Du siehst Name, Kategorie, Tags und Beschreibung, erst „Übernehmen“ schreibt die Datei. Der Name wird dann noch einmal geprüft. Hat sich der Patch inzwischen geändert, verfällt der Vorschlag. **Warum:** Eine Datei nimmt Rückgängig nicht zurück, das Löschen bleibt Deine Sache. Ohne Bestätigungsmodus wird sofort gespeichert und im Aktivitätsprotokoll vermerkt. Während eines Offline-Bounce gilt `save_preset` als Schreiben (`SQN-M009`).

### Entwurf speichern (26.12.2026)

**Ziel:** Du sagst „bau mir fünf dunkle Bässe“, bestätigst jeden mit einem Klick (oder gar nicht, wenn die Bestätigung aus ist) und hörst sie danach im Preset-Browser. Dein Klang bleibt, wie er ist.

Mit `draft` (oder `draft_id`, 5.2) speichert `save_preset` den **Entwurf**, ohne ihn in die Instanz zu laden. Ohne beides bleibt alles wie oben. `revision` und `instance_id` braucht es beim Entwurf nicht, und eine laufende Geste stört nicht. **Warum:** Der Entwurf hängt nicht an Deinem Patch.

| Punkt | Regel |
| --- | --- |
| Prüfung | wie `load_patch`: Format, Grenzen, alle Formeln und Knoten kompilieren, Kostenregel |
| Was der Client nicht setzen kann | Master, Limiter und Obergrenze bekommen die Standardwerte; Autor und Lizenz sind leer; Würfel-Herkunft, Sperren und Knotenlagen fallen weg; `name` kommt aus dem Argument |
| Texte | Namen, Beschreibung und Tags werden gesäubert wie in 3.5; aus Formeln fallen unsichtbare Zeichen weg. Tags nur aus der festen Liste |
| Sicherheitsnetz | das des Würfels (`SPEC-wuerfel`, Abschnitt 8): keine extremen Spitzen, nicht stumm (unter −50 LUFS), still spätestens 4 s nach dem Loslassen. Die Geschmacksregeln des Würfels (Rauschen, Bass-Anteil, sofortiger Einsatz, Anteil lauter Stellen) gelten **nicht**: Sie beurteilen Zufallswürfe, keinen absichtlich geschriebenen Klang |
| Pegel | `patch_gain_db` wird auf −18 LUFS gesetzt, gemessen auf der Phrase der Kategorie (Schlagzeug: Kick-Phrase, Lead, Arp und ohne Kategorie: gehaltener Akkord), mit den Effekten des Entwurfs, Spitze höchstens −1,5 dB. Mehr als 3 dB darunter: abgelehnt |
| Ablehnung | `SQN-M021` mit `reason` (`silent`, `never_ends`, `level`, `invalid_audio`) und den Messwerten; Formel- oder Formatfehler mit ihren Kennungen. Nichts wird geschrieben |
| Rechenzeit | höchstens 30 s wie ein Wurf, nur eine Prüfung oder Probe gleichzeitig; schließt die Instanz, bricht sie ab |
| Gespeichert wird | genau das geprüfte, ausgepegelte Dokument; die Daten des Clients werden nicht noch einmal gelesen |

**Mit Bestätigungsmodus** wird daraus ein Vorschlag. Er sagt, dass es ein **neuer** Klang ist und nicht der, den Du gerade spielst, und zeigt Name, Kategorie, Tags, Beschreibung, die Slots mit ihren Formeln und alle Werte, die vom Standard abweichen. Weil er nicht an Deinem Patch hängt, **verfällt er nicht**, wenn Du einen anderen Vorschlag annimmst oder selbst etwas änderst. Je Instanz warten höchstens 20 neue Klänge, jeder 60 Minuten (13.14).

**Ohne `instance_id`** (26.12.2026). Ein Entwurf hängt an keiner Instanz. Die Bestätigung und der Export gelten aber für das ganze Programm, deshalb zählt die strengste Instanz: Exportiert eine, wird nicht gespeichert (`SQN-M009`). Verlangt eine die Bestätigung, wird es ein Vorschlag im Fenster der ersten Instanz, die ihn zeigen kann; die Antwort nennt ihre `instance_id` für `get_proposal`. Kann keine ihn zeigen: `SQN-M009`. Gibt es gar keine Instanz: `SQN-M005`. Die Grenze von 20 wartenden Klängen gilt für dieses eine Fenster; ist es voll, weicht SQN nicht auf ein anderes aus. **Warum:** Ohne Namen darf nichts lockerer sein als mit Namen.

**Knackser** (5.2): Die Antwort von `save_preset` enthält `clicks`, mit und ohne Entwurf. Gespeichert wird trotzdem.

**Ohne Bestätigungsmodus** läuft es ganz allein: kein Vorschlag, das Fenster muss nie offen gewesen sein, kein „Klang behalten“. Für die Grenzen gilt 5.1.

**Anleitung für die KI.** `get_reference` mit dem Namen `preset_guide` (und die Ressource `sqn://preset-guide`) erklärt den Aufbau eines Patches, was ein gutes Preset ausmacht und wie die KI ohne Nachfragen arbeitet, mit einem kleinen Beispiel-Patch. Ein Test lädt das Beispiel.

## 6. Ressourcen

| URI | Inhalt | Quelle |
| --- | --- | --- |
| `sqn://reference` | Index aller Funktionen, Eingänge, Konstanten | `core/reference/functions.json` |
| `sqn://reference/{name}` | ein Eintrag mit Signatur, Rollen, Einheit, Bereich, Beispiel | ebd. |
| `sqn://roles` | was die Zahl je Rolle bedeutet | `role_outputs` |
| `sqn://errors/{id}` | Bedeutung und Abhilfe | `core/errors/*.json` |
| `sqn://preset-guide` | Anleitung für neue Presets mit Beispiel-Patch (auch `get_reference`, Name `preset_guide`) | Text im Code, Rollen, Tags und Einstellungen aus den Metadaten |

Ressourcen wählt die Anwendung aus, Werkzeuge das Modell. Deshalb gibt es `get_reference` zusätzlich. Unbekannte URI: `-32602`. Die URIs sind feste Namen, kein Dateizugriff. Patches und Presets sind keine Ressourcen (sie enthalten fremde Texte und ändern sich). Auch der Ton aus `render_preview` ist keine: Er steht nur in der einen Antwort, ohne URI.

## 7. Was Du als Nutzer siehst

- **Schalter „KI-Zugriff“** in den Einstellungen, Standard aus, mit Datenschutzhinweis (der KI-Client sendet Patch-Inhalte an seinen Anbieter). Er gilt global, je Installation (entschieden O17), und steht nie im Patch oder Projekt. **Warum:** Ein fremdes Projekt darf den Server nicht einschalten.
- **Schalter „Ton an die KI senden“** daneben, Standard aus (entschieden, Maxx, 23.12.2026), siehe 5.2.
- **Schalter „Nur Grundwerkzeuge“** darunter, Standard aus (E13), siehe 13.18. Er gilt wie die beiden anderen global je Installation und steht nie im Patch oder Projekt.
- **„Verbindung einrichten“:** Schritt für Schritt, Adresse und Token zum Kopieren.
- **Anzeige** in der Kopfzeile: aus = nichts, an = klein, leuchtet bei Aktivität. Geänderte Knoten und Regler blinken kurz. *(Stand 29.12.2026: Der Knopf sitzt in der Statuszeile, Knoten und Regler blinken nicht; 13.6.)*
- **Aktivitätsprotokoll:** Zeit, Client-Name, Werkzeug, Ergebnis. Auch abgelehnte Anfragen, gespeicherte Presets und ob Ton mitgeschickt wurde. Nur im Speicher, ohne Token.
- **Anzeigename der Instanz** (entschieden O19): Spurname vom Host, sonst Patch-Name.
- **Bestätigungsmodus** (entschieden O18): **Standard an.** Ausschalten kannst nur Du, und nur im Plugin. Eine Änderung wird ein **Vorschlag**. Das Werkzeug antwortet sofort mit `proposal_id` und „wartet“; der Client fragt mit `get_proposal` nach. **Warum:** Die Anfrage darf nicht minutenlang offen bleiben. Übernehmen geht nur im Plugin. Hat sich die Revision inzwischen geändert, verfällt der Vorschlag. Der Master zählt nicht mit (Entscheidung von Maxx, 27.12.2026): Drehst Du nur am Master, bleibt der Vorschlag liegen, und Übernehmen lässt den Master, wie er dann steht. **Warum:** Er ist Deine Abhörlautstärke, die KI kann ihn nicht ändern. Nur ein Vorschlag für `undo` verfällt auch dann, denn er gilt nur, solange der Schritt der KI der letzte ist. Das gilt für alles, was ändert oder speichert, auch `undo`, `roll_dice` (der fertige Wurf wartet) und `save_preset` ohne Entwurf. Ein Vorschlag, einen Entwurf zu speichern, verfällt nur durch die Zeit (5.3).
- **Undo:** Jede Anfrage ist ein Schritt „Von MCP“. Der Verlauf merkt sich das je Schritt (`Session::Entry::mcp`). Eine KI-Änderung leert wie jede Änderung den Wiederholen-Stapel.

Alle Texte der Oberfläche kommen aus der Texttabelle, deutsch und englisch.

## 8. Texte aus einer Quelle

| Text | Quelle | Erzeugung |
| --- | --- | --- |
| Referenz, `get_reference` | `functions.json` | `core/tools/gen_reference.py`; der erzeugte Katalog enthält auch `what` und `range` |
| Fehlertexte, `hint` | `core/errors/*.json` plus neue Datei `errors_mcp.json` | `gen_errors.py` |
| Einstellungen: Bereich, Standard | `settingInfo()` | zur Laufzeit ins `inputSchema` |
| Werkzeugbeschreibungen (englisch, kurz: Einheiten und Bereiche, ohne Beispiel und Fehler-IDs, siehe 13.15) | neu: eine Datei `core/reference/mcp_tools.json` | derselbe Generatorweg |

CI prüft: jedes Werkzeug hat Beschreibung, Schema, Beispiel; jede genannte ID existiert; jedes Beispiel besteht die eigene Prüfung. Beispiel und Fehler-IDs stehen nur in der Quelldatei, `tools/list` schickt sie nicht mit. Schemas sind JSON Schema 2020-12 ohne externe `$ref`.

## 9. Tests

**Gate Phase 4 (Plan):** Protokolltest mit dem offiziellen Inspector (Ära `modern`); falsches Token; falscher `Origin`; zu große Anfrage; Zugriff auf geschlossene Instanz; zwei Instanzen ohne Vermischung.

**Dazu:**

- Falscher `Host`, fehlendes Token, abweichende Header, fremde Version, kaputtes und tief verschachteltes JSON, langsame Anfrage, fünfte Verbindung, Rate-Limit.
- Instanz während eines Auftrags löschen; Projekt während eines Renders schließen; letzte Instanz entladen.
- Blockierter Message-Thread: Fehler nach Ablauf, **keine** späte Ausführung.
- Zwei Clients, gleiche Revision: der zweite bekommt M006. Laufende Automation oder nur der Master bewegt: **kein** M006.
- Master: `load_patch` und `load_preset` ändern ihn nicht.
- Limiter: `set_setting` abgelehnt; `load_patch` und `load_preset` laden, Deine Limiter-Einstellungen bleiben, M014 steht im Ergebnis.
- `render_preview`: ohne `include_audio` kein Ton; mit Ton bei Schalter aus nur Messwerte und M018; bei Schalter an gültige WAV (16 Bit, 48 kHz, 4 s), Mono bei gleichen Kanälen, Antwort unter 1,5 MiB, keine neue Datei auf der Platte; gleicher Patch mit gleichen Angaben zweimal gibt gleiche Bytes; Note, Anschlag und Dauer außerhalb des Bereichs werden abgelehnt; Regler-Drehen und Spielen während des Renders ändern nichts am Ton.
- `render_preview` (26.12.2026): Messwerte an Klängen mit bekannter Antwort (Sinus 440 Hz, Rauschen, Anschlag, Abfall, Ausklang, Verstimmung, nur ein Kanal, Stille, Formeln ohne Zahl); Macro-Test mit einem wirkungslosen und einem starken Macro; Noten, Tempo und Grenzen; PNG mit gültiger Struktur, gleiche Anfrage gleiche Bytes, Bild auch ohne den Ton-Schalter.
- `save_preset`: vergebener Name (auch nur anders groß geschrieben) speichert nichts; keine Aktion ändert eine vorhandene Datei; Pfadzeichen abgelehnt; Datei entsteht gleichzeitig von außen; voller Ordner; Vorschlag abgelehnt schreibt nichts.
- `undo`: nur bei einem MCP-Schritt oben; nach Deiner Änderung M015.
- Würfel und Bausteine: gleiche Ergebnisse wie über die Oberfläche; abweichende Baustein-Version ohne `update_versions` abgelehnt.
- Fehlerhafte Formel über `set_formula` und `load_patch`: abgelehnt, nichts ändert sich.
- Kein Werkzeug nimmt Pfade an. Token steht in keinem Protokoll.
- Injection-Texte in Namen und Formeln kommen nur unter `untrusted` an.
- Schalter aus und Plugin-Scan: kein offener Port.
- Belegter Port; zwei Prozesse gleichzeitig.
- RealtimeSanitizer: Audio-Thread bleibt frei von Locks und Allokationen unter Anfragelast.
- Fuzzing von HTTP- und JSON-RPC-Schicht; OWASP-Checkliste vor dem Release ([`mcp-sicherheits-checkliste.md`](mcp-sicherheits-checkliste.md)).

Tests laufen ohne DAW gegen den Server mit einer `Session`; dazu Handprüfung in Live, am Phasenende in Logic.

## 10. Schnittstelle zu den anderen Specs

Alle genannten Specs sind freigegeben. MCP nutzt sie und legt dort nichts Neues fest.

| Spec | Was MCP nutzt |
| --- | --- |
| `SPEC-bausteine-v0.1.md` | die vier Aufrufe `list`, `get`, `makeInsertCommand`, `diagnostics` (Abschnitt 11 dort); Bausteine nur über die `id`; Texte aus eigenen Dateien unvertraut |
| `SPEC-wuerfel-v0.1.md` | die Würfel-Funktion (Abschnitt 15 dort), Sperren, Sicherheitsnetz, Verlauf, Fehler `SQN-D` |
| `SPEC-presetverwaltung-v0.1.md` | Preset-Bibliothek, Namen, Kategorien und Tags, Grenzen, atomares Schreiben, Fehler `SQN-R`, Regel für gehaltene Noten (9.1), Master bleibt (V16) |
| `SPEC-formelsprache-v2.0.md` | neue Funktionen kommen über `functions.json` von selbst in Referenz und Werkzeugtexte; Rauschen ist je Note reproduzierbar |

## 11. Entscheidungen (Maxx, 23.12.2026)

Maxx hat alle 20 Fragen am 23.12.2026 entschieden. Wo nichts anderes steht, gilt die Empfehlung des Entwurfs. Die Spalte „Möglichkeiten“ zeigt, was zur Wahl stand.

| Nr. | Frage | Möglichkeiten | Entschieden | Grund |
| --- | --- | --- | --- | --- |
| O1 | Wie nennen wir es? | Versionsnummer im Namen / „MCP (2026-07-28)“ | **abweichend:** einfach „MCP“ | Kurz; die Revision steht dort, wo sie technisch zählt |
| O2 | `subscriptions/listen` | 404 / leere Bestätigung und schließen | zu Beginn mit Inspector und Clients prüfen | Die Basis-Seite verlangt die Nachrichtenmuster, wir wollen keinen Strom |
| O3 | Ältere Revisionen | nur 2026-07-28 / zusätzlich 2025-11-25 | nur neu; alt erst, wenn ein Ziel-Client es braucht (seit 27.12.2026: LM Studio) | Zweiter Protokollweg heißt doppelte Tests |
| O4 | stdio-Clients | keine / eigene Brücke / fremde Brücke nennen | Bedarf zu Beginn prüfen, fremde nur nennen | Eigene Brücke ist ein zweites Programm zum Pflegen |
| O5 | `::1` | nur IPv4 / beide | nur `127.0.0.1` | Weniger Fläche; wir schreiben die Adresse selbst vor |
| O6 | Port | dynamisch / fest mit Ausweichen | fest mit Ausweichen (47800) | Client-Konfiguration bleibt gültig |
| O7 | Mehrere Prozesse | je eigener Server / ein Hauptserver leitet weiter / Brücke liest Instanzliste | je eigener Server | Einfach; Weiterleiten ist neue Angriffsfläche |
| O8 | Schreiben beim Offline-Bounce | ablehnen / erlauben | ablehnen | Bounce bleibt reproduzierbar |
| O9 | Grenzwerte | Tabelle 3.3 / andere | Tabelle, dann messen | Ungemessene Startwerte |
| O10 | Darf die KI den Limiter verändern? | ganze Anfrage ablehnen / still anheben / Deine Werte behalten | Deine Werte behalten und warnen | Preset-Laden bleibt möglich, Schutz bleibt |
| O11 | Konflikt-Nummer | `revision()` / eigene Nummer ohne Host-Werte | eigene Nummer im Kern | Sonst unbenutzbar bei Automation |
| O12 | Formel mit Fehler | speichern wie im Editor / ablehnen | ablehnen (vorher Trockenlauf) | Die KI soll keinen kaputten Stand und keinen freien Text hinterlassen |
| O13 | Bekommt die KI den Ton selbst? | nur Messwerte / auch WAV | **abweichend:** auch Ton, auf Wunsch der Anfrage (5.2) | Neuere Modelle können hören |
| O14 | Messung in Version 1 | vorhandene Werte / auch Helligkeit und Attack / erst später | vorhandene Werte | Der Code existiert |
| O15 | Preset speichern | weglassen / in die Nutzer-Bibliothek | **abweichend:** ja, nur unter neuem Namen (5.3) | Die Preset-Verwaltung ist entschieden; nichts Vorhandenes kann verloren gehen |
| O16 | Undo-Werkzeug | keines / nur eigene Schritte | nur, wenn der oberste Schritt von MCP ist | Nie Deine Arbeit zurücknehmen |
| O17 | Geltung des Schalters „KI-Zugriff“ | global / je Instanz / global mit Ausschluss je Instanz | global, je Installation | Der Server ist pro Prozess; einfach zu verstehen |
| O18 | Jede Änderung bestätigen? | an / aus | an; nur Du kannst es im Plugin abschalten | Du siehst jede Änderung vorher |
| O19 | Anzeigename der Instanz | Patch-Name / Spurname vom Host / Nummer | Spurname, sonst Patch-Name | So findest Du „Kick“ |
| O20 | C++-Bibliothek | fremde / eigene HTTP-Schicht | eigene, Lizenzprüfung bleibt | Eine kurze Suche fand keine C++-Bibliothek, die 2026-07-28 nennt |

## 12. Widersprüche im Plan und Ungeprüftes

**Widersprüche und Lücken:**

- „Nur 127.0.0.1“ (MCP-Abschnitt) gegen „127.0.0.1 und ::1“ (Security-Review). **Erledigt** (O5): nur IPv4, in `PLAN.md` vermerkt.
- „Port wird dynamisch vergeben“ (Host-Review) gegen „Ports ab 47800“ (Probe). **Erledigt** (O6), in `PLAN.md` vermerkt.
- Messwert-Analyse war „spätere Ausbaustufe“. **Erledigt** (O14): die vorhandenen Werte in Version 1, Helligkeit und Attack später. In `PLAN.md` vermerkt.
- „Preset speichern“ und „würfeln“ hatten keine Grundlage. **Erledigt** (O15, Specs der Preset-Verwaltung und des Würfels), in `PLAN.md` vermerkt.
- Bestätigungsmodus stand als „Zu entscheiden“. **Erledigt** (O18), in `PLAN.md` vermerkt.
- „Die KI kann den Limiter nicht aushebeln“ stimmt für die Befehlsschicht allein nicht. **Geregelt** (O10, 3.4): Der Server braucht eine eigene Sperre.
- „Seit Revision n geändert“: Die Session führt kein Änderungsprotokoll. Es bleibt bei `if_revision` („hat sich etwas geändert?“).
- „Von MCP“ im Verlauf: Beschriftungen fehlten in `Session`. *(Stand 29.12.2026: ergänzt, `Session::Entry::mcp`.)*

**Bei der Freigabe entschieden (Maxx, 23.12.2026):** eigener Schalter „Ton an die KI senden“, Standard aus (5.2); der Master-Regler bleibt auch bei `load_patch` stehen (5).

**Ungeprüft:**

- Ob einzelne KI-Programme Audio aus einem Werkzeugergebnis an ihr Modell weitergeben, ignorieren oder als sehr langen Text zählen (dann könnte eine Probe ihre Grenze für Antworten sprengen).
- Verhalten einzelner Clients bei 401 ohne OAuth-Angaben und bei statischem Token (außer Claude Code, das laut Doku eigene Header erlaubt).
- Ob Claude Desktop lokale HTTP-Server direkt anbindet; Fundstellen Dritter sagen nein. *(Stand 29.12.2026: laut Doku nein, 13.1.)*
- Ob der Inspector einen `Origin`-Header an unseren Server schickt. *(Stand 29.12.2026: die Kommandozeile nicht, 13.2; die Web-Oberfläche ist nicht probiert.)*
- Ob Logic das AU in einem eigenen Prozess lädt und was das für „ein Server pro Prozess“ heißt.
- Trockenlauf und Render außerhalb des Message-Threads: ob der Kern dafür frei von gemeinsamem Zustand ist.
- Windows: Dateirechte für das Token, Firewall (Windows ist zurückgestellt).

## 13. Ergebnisse zu Beginn von Phase 4 (24.12.2026)

Gelesen in der öffentlichen Doku, Revision 2026-07-28. Der freigegebene Text darüber ist unverändert. Wo ein Ergebnis ihm widerspricht, steht **Widerspruch** davor. Diese Punkte entscheidest Du.

### 13.1 Die offenen Fragen

**O2, `subscriptions/listen`.** Gebaut ist: 404 mit `-32601` (unbekannte Methode). Der Server sagt in `server/discover` keine Änderungsmeldungen zu, ein Client hat also keinen Grund zu fragen. Die Transport-Seite verlangt 404 für jede Methode, die ein Server nicht kennt ([Streamable HTTP](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)).
**Widerspruch in der MCP-Spezifikation selbst:** Die [Übersicht](https://modelcontextprotocol.io/specification/2026-07-28/basic) sagt, alle Implementierungen **müssen** die Nachrichtenmuster unterstützen, und eines davon ist „abonnieren und melden“ ([Patterns](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns)). Streng gelesen hieße das: einen Datenstrom öffnen, eine leere Bestätigung schicken und schließen ([Subscriptions](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns/subscriptions)). Das wäre der einzige Datenstrom des Servers und widerspräche „immer ein einzelnes JSON-Objekt“ (2.1). Der Inspector (Kommandozeile) hat nicht danach gefragt. Empfehlung: bei 404 bleiben, bis ein Ziel-Client sich daran stört.

**O4, stdio-Clients.** Bedarf hängt vom Programm ab:

| Programm | Direkt an unseren Server? | Quelle |
| --- | --- | --- |
| Claude Code | Ja, HTTP mit eigenem Kopf `Authorization: Bearer …` | [Doku](https://code.claude.com/docs/en/mcp) |
| Gemini CLI | Laut Doku ja, HTTP mit eigenen Köpfen (nicht probiert) | [Doku](https://github.com/google-gemini/gemini-cli/blob/main/docs/tools/mcp-server.md) |
| Claude Desktop, Claude im Browser | Nein. Ein Connector mit Adresse wird aus Anthropics Rechenzentrum aufgerufen und erreicht `127.0.0.1` nie. Lokal geht nur eine Desktop-Erweiterung, die als Programm über stdio läuft | [Connector-Doku](https://claude.com/docs/connectors/custom/add-unlisted), [Lokale Server](https://modelcontextprotocol.io/docs/develop/connect-local-servers) |

Für Claude Desktop bräuchte es also eine Brücke. Wir bauen keine (entschieden). Eine fremde Brücke haben wir nicht geprüft und nennen noch keine.

**O20, fertige C++-Bibliothek.** Die [Liste der offiziellen SDKs](https://modelcontextprotocol.io/docs/sdk) enthält kein C++. Eine Websuche fand mehrere private C++-Bibliotheken; keine nennt 2026-07-28 (nur Suchtreffer gelesen, nicht den Code). Die eigene Schicht bleibt; fremder Code ist keiner darin.

**Kommt der Ton beim Modell an?** Die Spezifikation erlaubt Audio im Werkzeugergebnis ([Tools](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)). Was das Programm damit macht, bestimmt es selbst.

**Widerspruch zu O13 und 5.2:** Die Claude-Schnittstelle nimmt in einem Werkzeugergebnis nur Text, Bild, Dokument und Suchtreffer an, **keinen Ton** ([Doku](https://platform.claude.com/docs/en/agents-and-tools/tool-use/handle-tool-calls)). Ein Programm mit Claude-Modellen kann ihnen die Probe also nach dieser Doku nicht als Ton geben. Claude Code beschreibt, was mit Bildern passiert, zu Ton steht dort nichts; lange Textergebnisse (über 50 000 Zeichen) legt es in eine Datei ([Doku](https://code.claude.com/docs/en/mcp)). Unsere Probe wäre als Text rund 1 Million Zeichen lang. Gemini CLI nennt Audio als unterstützt, sagt aber nicht, wie es beim Modell ankommt. Empfehlung: `render_preview` zuerst nur mit Messwerten bauen und den Ton erst, wenn ein Ziel-Client ihn nachweislich hörbar weitergibt. Nichts davon ist mit einem Modell ausprobiert.

### 13.2 Inspector (Version 2.20.0, Kommandozeile)

- Ära `modern`: `tools/list` und beide Werkzeuge laufen. `legacy` (Standard des Inspectors) bekommt `-32022` mit der Liste unserer Versionen.
- Er schickt keinen `Origin`-Kopf. Die Web-Oberfläche des Inspectors ist nicht probiert.
- Ohne Token beginnt er eine OAuth-Anmeldung und bricht ab. Mit dem Kopf `Authorization` passiert das nicht.

### 13.3 Beim Bauen des Grundgerüsts

Gebaut (Zweig `mcp/base`, noch nicht in `main`): Server, Prüfungen, Token, Instanzliste, `list_instances`, `get_status`. Noch ohne Oberfläche: Einschalten geht nur über die Einstellung `mcp_enabled` in `settings.xml`.

Wo der Bau vom Text abweicht oder ihn ergänzt:

- **Widerspruch in 3.5:** Fremde Texte sollen nur unter `structuredContent` stehen. Das MCP will dasselbe JSON zusätzlich als Text im Ergebnis, und 5.2 sagt „das tun wir“. Sie stehen deshalb in beiden, immer im Feld `untrusted`.
- **Ressourcen** (Tabelle 2.1) kamen erst mit dem zweiten Teil (13.5).
- **Instanzliste** (2.3): eine Datei je Server unter `mcp/instances/`, damit sich zwei Prozesse nicht gegenseitig überschreiben.
- **401** hat keinen Inhalt, trägt aber den Kopf `WWW-Authenticate: Bearer` (HTTP verlangt ihn).
- Zusätzlich strenger: nur `Content-Type: application/json` (sonst 415), keine gestückelten Anfragen (`Transfer-Encoding`), eine Anfrage je Verbindung.
- Die Rate-Grenze zählt erst nach der Token-Prüfung. **Warum:** Sonst könnte ein Fremder Deinem KI-Programm das Kontingent wegnehmen.
- Ohne gültigen Kopf samt Token gibt es keinen Verbindungs-Thread. Solche Verbindungen haben 1 s Zeit, höchstens 16 zugleich, die älteste weicht. **Warum:** Fremde sollen Dein KI-Programm nicht aussperren.
- Die Portsuche läuft nicht auf dem Oberflächen-Thread und hat 3 s Zeit. Schlägt der Start fehl, versucht SQN es nach 10 s wieder.
- Die eigene Nummer aus O11 ist `Session::contentRevision()`. Schritte, die nur den Master bewegen, zählt sie seit dem 27.12.2026 auch nicht.

### 13.4 Sicherheitsprüfung des Grundgerüsts

Eine unabhängige Prüfung fand keinen Weg für eine Webseite, die Anfragen-Zerlegung oder die Grenzen. Die gefundenen Schwächen sind behoben, bis auf diesen Rest:

**Wer den Wunschport zuerst belegt, bekommt das Token.** Ein anderes Programm auf Deinem Rechner lauscht auf 47800, SQN weicht auf 47801 aus, Dein KI-Programm ist noch auf 47800 eingestellt und schickt sein Token an das fremde Programm. Damit kann es SQN steuern. SQN warnt Dich dann in den Einstellungen und bietet ein neues Token an; die Warnung kommt aber erst, wenn SQN läuft. Ganz verhindern lässt sich das nicht, solange das Token mit der Anfrage mitgeschickt wird (entschieden in 3.1). SQN zeigt und nennt als Adresse nur `127.0.0.1`.

**Entschieden (Maxx, 24.12.2026):** `localhost:<Port>` ist aus den erlaubten `Host`-Werten gestrichen (3.2).

### 13.5 Beim Bauen der Werkzeuge

Gebaut (Zweig `mcp/tools`): alle Werkzeuge aus Abschnitt 5, 5.1 bis 5.3, die Ressourcen und die Texte aus einer Quelle (`core/reference/mcp_tools.json`). Die Oberfläche (Abschnitt 7) ist auf dem Zweig `mcp/ui` gebaut (13.6).

Wo der Bau vom Text abweicht:

- Die Warnung „ein automatisierter Regler wird vom Host überschrieben“ (5) fehlt. Der Kern weiß nicht, was automatisiert ist. Die Warnung für Regler an einem Macro gibt es.
- Ein Wurf der KI steht nicht im Verlauf des Würfel-Fensters. Rückgängig geht.
- `get_patch` entfernt Steuerzeichen aus Texten, auch Tabulatoren in Formeln.
- Eine abgelehnte Anfrage an `save_preset` zählt nicht für „höchstens einmal je Sekunde“.

Für Dich zu entscheiden:

- **Entschieden (Maxx, 24.12.2026):** Der Master-Regler ist für die KI gesperrt, der Patch-Pegel nach oben begrenzt (3.4).
- **Ton (O13):** Er ist gebaut, wie entschieden. Nach der Doku in 13.1 kommt er bei Claude-Modellen nicht als Ton an.

### 13.6 Oberfläche und zweite Sicherheitsprüfung (Zweig `mcp/ui`)

**Aussehen und Bedienung freigegeben (Maxx, 25.12.2026, Bilderseite):** Verbindung, Vorschläge, Schutz vor lauten Klängen, Protokoll und die Knöpfe in der Statuszeile. Bei Platzmangel weicht dort zuerst die CPU-Anzeige, dann die MIDI-Lampe.

**Was Du siehst.** Ein Feld rechts über dem Instrument mit drei Seiten: Vorschläge, Verbindung einrichten, Protokoll. Es öffnet sich nie von selbst und nimmt Dir nicht den Fokus; Esc schließt es. Unten in der Statuszeile zeigt ein Knopf, dass ein Client verbunden ist oder ein Vorschlag wartet. Du erreichst das Feld auch über das Einstellungen-Menü.

Lücken in Abschnitt 7, so gelöst (bitte prüfen):

- Der Knopf sitzt in der Statuszeile, weil die Kopfzeile bei 800 Pixel Breite voll ist.
- Geänderte Knoten und Regler blinken nicht. Es gibt auch keinen Hinweistext „Änderung der KI“ am Rückgängig-Knopf.
- Vorschläge gehen erst, wenn das Fenster der Instanz einmal offen war. Vorher wird die Änderung abgelehnt (`SQN-M009`).
- Die Bestätigung abschalten braucht einen zweiten Klick. Die Schalter „Ton senden“ und „Bestätigung“ gelten für alle Instanzen.

Aus der Prüfung geändert:

- **Zusammenfassung eines Vorschlags:** SQN berechnet sie aus dem Unterschied zwischen dem Patch jetzt und dem Probelauf, nicht aus den Angaben des Clients. Lautstärke steht oben. Ein Vorschlag ohne vollständige Zusammenfassung lässt sich nicht annehmen.
- **Warten:** Ein Vorschlag verfällt nach 10 Minuten, ein neuer Klang nach 60. Je Instanz warten höchstens 4 Änderungen und 20 neue Klänge (Entscheidung von Maxx, 26.12.2026: neue Klänge verfallen nicht gegenseitig und dürfen sich deshalb sammeln); der Name, den sich ein Client gibt, zählt dafür nicht. *Beides sind Startwerte.*
- **Rückgängig durch die KI** behält Deinen Master und Limiter. Hast Du seit dem Schritt selbst etwas daran geändert (auch über den Host), wird abgelehnt.
- **Verlauf:** Schritte der KI verdrängen nie Deine eigenen. Aufeinanderfolgende Schritte der KI werden ab 50 zusammengefasst; wechseln sie sich mit Deinen ab, bleiben sie einzeln. Auch Dein eigenes Rückgängig lässt bei Schritten der KI Master und Limiter, wie sie gerade sind.
- **Übernehmen:** Erst wenn alles angezeigt wurde und die Lautstärke gemessen ist. Eine halbe Sekunde nach jeder Entscheidung oder Änderung der Liste wirkt „Übernehmen“ nicht (Doppelklick). Erledigte Vorschläge behalten ihren Platz.
- **Protokoll:** Änderungen und Speichern stehen in einer eigenen Liste, harmlose Aufrufe können sie nicht hinausschieben. Fallen alte Änderungen heraus, steht da, wie viele. Die Anfragen haben lesbare Namen.
- **`save_preset`:** höchstens 500 je Programmlauf (bis 26.12.2026: 100), und nie in die letzten 100 freien Plätze des Ordners.
- **Schutz für nicht behaltene Änderungen** (Entscheidung Maxx, 24.12.2026): siehe 3.4. Gebaut in Engine (`Synth::setGuard`) und Session (`guarded`, `release`, `saveState`). Geprüft in `sqn_guard_tests`, den Werkzeug-Tests, den Oberflächen-Tests und im Host-Test mit dem gebauten VST3 und AU.
- **Verbindungen:** Braucht der Server Platz, gehen zuerst die, die noch nichts geschickt haben.
- **Preset-Namen:** Windows-Gerätenamen (`CON`, `NUL`, `COM1` usw.) werden beim Speichern, Umbenennen und Importieren abgelehnt, auch auf dem Mac. Vorhandene Dateien laden weiter.
- Ein angenommenes Speichern schreibt die Datei im Hintergrund. Ein fehlgeschlagener Start steht als Problem im Feld.

### 13.7 Dritte Sicherheitsprüfung (25.12.2026)

- **Zusammenfassung eines Vorschlags:** Ein Patch kann eigene Baustein-Kopien mitbringen, also Formeln, die ein Slot nur beim Namen ruft. Bisher stand im Vorschlag nur „Bausteine geändert“. Jetzt zeigt er die Formel jeder neuen oder geänderten Kopie, die nicht genau der mitgelieferte Baustein ihres Namens ist. **Warum:** Du sollst den Code sehen, den Du übernimmst. Mitgelieferte Bausteine sehen aus wie zuvor. *Bitte prüfen.*
- **Texte aus `load_patch`:** Namen, Autor, Lizenz, Beschreibung und Tags werden jetzt wie alle Texte der KI gesäubert (3.5).
- **Würfel-Sperren:** `load_patch` behält Deine Sperren, auch wenn die Datei andere nennt (5: „Sperren setzt oder löst der Server nicht“).

- **„Klang behalten“:** Der Knopf (Statuszeile und Panel) gehört zu genau der Messung, deren Zahl auf ihm steht. Hat sich seither der Klang, der Master-Pegel (in ganzen dB) oder die Samplerate geändert, gibt ein Klick nichts frei; es wird neu gemessen und der Knopf zeigt das an. **Warum:** Die Anzeige läuft etwas hinterher, und ohne Bestätigung ändert die KI den Klang direkt. Wortlaut und Aussehen bleiben. *Bitte prüfen.*
- **Instanz schließen während eines Speicherns:** Wird eine Instanz entfernt, während ihr angenommenes Speichern noch schreibt, wartet der Message-Thread nicht mehr darauf (bisher bis zum Zeitlimit von 2 s, wenn gleichzeitig ein zweites `save_preset` lief). Die Datei wird trotzdem fertig geschrieben.
- **Beschreibung im Speichern-Vorschlag:** Auch jede umgebrochene Fortsetzungszeile im Kasten beginnt mit „|“, ebenso die eines langen Namens oder langer Tags. **Warum:** Text der KI kann so nie wie ein Satz von SQN aussehen. **Seit 27.12.2026** gilt das für jeden Vorschlag, nicht nur fürs Speichern (zum Beispiel `load_patch` mit langer Beschreibung); eigene Sätze von SQN bleiben ohne „|“.

### 13.8 Zwei Fähigkeiten mehr (Maxx, 26.12.2026)

- **Macro an die Filter-Resonanz:** `set_macro` nimmt als Ziel neben Reglern auch die Resonanz: `bind: [{"setting": "filter_resonance", "lo": 0.2, "hi": 0.8}]`, lösen mit `unbind: ["filter_resonance"]`. `lo` und `hi` liegen zwischen 0 und 1. Ohne Filter-Slot wird gebunden, die Antwort warnt, dass es noch nichts bewirkt.
- **Zahl zum Regler:** neues Werkzeug `number_to_knob` mit `slot` und `ordinal` (Zahl ab 0, von links, wie bei `set_constant_binding`). Es nutzt dieselbe Funktion wie die Oberfläche: nächster freier Regler, Klang Bit für Bit gleich, ein Undo-Schritt.
- **Vorschlag:** Ein Regler, den eine Formel neu liest, steht immer mit Wert, Bereich und Name in der Zusammenfassung. **Warum:** Ein Regler mit den Vorgabewerten unterscheidet sich im Patch sonst durch nichts.
- **Lautheit:** Die Messung dreht auch den neuen Regler ganz auf und zu. Sie kann deshalb `louder_db` melden, obwohl der Klang im Moment gleich ist.

### 13.9 Neue Presets durch die KI (26.12.2026)

Von Maxx freigegeben: Probe eines Entwurfs, Speichern eines Entwurfs, Anleitung für die KI (5.2, 5.3, 6). Ohne Bestätigungsmodus soll eine KI eine ganze Reihe Presets allein bauen können. Startwerte, noch nicht nach Gehör geprüft: die 4 s für den Ausklang, die Phrasen je Kategorie, die 3 dB Spielraum beim Pegel. Die Prüfung spielt nur diese Phrase: Ein Klang, der erst bei einer anderen Note oder Anschlagstärke entgleist, fällt nicht auf.

### 13.10 Die KI sieht und misst den Klang (26.12.2026)

Von Maxx freigegeben: mehr Messwerte, ein Bild auf Wunsch, mehrere Noten mit Tempo und ein Macro-Test (alles 5.2). Die Anleitung nutzt im Beispiel jetzt `blsaw` statt `2 * ph - 1`, weil die einfache Welle bei hohen Noten aliast. Die Schwellen (70 % für den Anschlag, 20 dB für den Abfall, 40 dB für den Ausklang, die Urteile des Macro-Tests) sind Startwerte, nicht nach Gehör geprüft. Ob einzelne KI-Programme das Bild an ihr Modell weitergeben, ist nicht ausprobiert.

### 13.11 Presets lesen, Tags nennen, Marke „von KI“ (26.12.2026)

Von Maxx freigegeben; das Aussehen im Browser ist noch abzunehmen.

- **`get_preset`:** liefert den ganzen Patch eines Eintrags aus `list_presets`, ohne ihn zu laden. Die `id` wird nur mit der Liste verglichen, nie zu einem Pfad. Antwort: `{id, category, name, tags, patch}`. Bei Deinen eigenen Presets steht alles außer `category` unter `untrusted` und ist gesäubert (3.5). Unbekannte `id`: `SQN-M010`. Braucht keine Instanz. **Warum:** Die KI kann von den freigegebenen Werks-Presets lernen, Dein Klang bleibt unberührt.
- **Beschreibungen in `list_presets`:** nur für Werks-Presets, Vorlagen und ganze Klänge. **Warum nicht Deine:** bis zu 2000 Dateien mit je 1024 Zeichen; die stehen in `get_preset`. **Seit 28.12.2026 nur in einer eingegrenzten Liste** (`category` oder `text`): Mit 99 Werks-Presets wäre die ganze Liste sonst über 40 KB lang.
- **Seiten in `list_presets` (27.12.2026):** Deine Presets kommen höchstens zu 50 auf einmal (`limit` bis 500), mit `user_total` und `next_offset`; `text` sucht in Name und Tags. **Warum:** 585 Presets waren 100 KB in einer Antwort. Ein lokales Modell braucht dafür Minuten, und sein Gedächtnis ist danach voll.
- **Tags:** Das Schema von `save_preset` nennt die erlaubten Kennungen (erzeugt aus `core/include/sqn/tags.h`), jede Ablehnung eines Werts aus einer Auswahl-Liste nennt die Liste.
- **Marke „von KI“:** die Tag-Kennung `ai` (Regeln in `SPEC-presetverwaltung`, 3b). Jedes `save_preset` setzt sie, mit und ohne `draft`. Als `tags` kann ein Client sie nicht übergeben (`-32602`); steht sie im `meta` eines Entwurfs, wird sie überlesen und neu gesetzt. `load_patch` übernimmt sie nicht aus der Datei des Clients, sondern lässt sie so, wie sie im laufenden Patch steht. **Warum:** Sonst könnte ein Client sie über den Umweg „laden, Du speicherst“ setzen oder entfernen.
- **Grenze:** Die Marke sagt, wer **gespeichert** hat. Speichert die KI einen unveränderten Werks-Klang, trägt auch der sie. Ein Klang, den die KI nur geändert oder mit `load_patch` geladen hat und den Du selbst speicherst, trägt sie nicht.

### 13.12 Prüfung des Test-Gates (26.12.2026, Zweig `mcp/protocol-tests`)

Geprüft auf einem Mac mit Apple Silicon (macOS), ohne DAW und ohne KI-Programm, auf dem Stand von `mcp/ui` `3c409e3` (mit 13.7 bis 13.11), wo nichts anderes steht. **Ein Test mit einem echten KI-Client ist nicht gemacht.**

**Inspector 2.20.0** (Kommandozeile, Node 26.14.0, Ära `modern`) gegen einen lokal gestarteten Server (`sqn_mcp_tests <Ordner> --serve <Sekunden>`, zwei Instanzen):

- `tools/list`: 26 Werkzeuge, 11 davon mit `readOnlyHint`. Alle 26 sind mindestens einmal mit gültiger Eingabe erfolgreich aufgerufen.
- `resources/list`, `resources/templates/list` und `resources/read` passen zu Abschnitt 6. Unbekannte URIs: `-32602`.
- `server/discover` kann man in der Kommandozeile nicht einzeln aufrufen; in den Ären `modern` und `auto` verbindet er sich trotzdem, `legacy` bekommt `-32022`.
- Typische Fehler (unbekannte Instanz M005, alte Revision M006, Formel mit Fehler, Limiter und Master M011, Preset M010, Name vergeben R004, Name mit Pfad R003, Baustein M016, Referenz M013, Render-Grenze M012, `undo` ohne KI-Schritt M015, fehlendes oder falsches Argument, unbekanntes Werkzeug) kommen wie beschrieben an.
- Entwürfe (13.9): `render_preview` und `save_preset` mit `draft` sowie `get_reference` `preset_guide` laufen.
- Messen und Sehen (13.10): `render_preview` mit `notes`, `bpm`, `macro_test` und `include_picture`. Das Bild kommt als `image/png` an (760 × 490, rund 25 KB, gültige Prüfsummen). Falsche Argumente werden abgelehnt (`-32602` oder M012). Die Kommandozeile wandelt Texte wie `"90"` vor dem Senden in Zahlen um; direkt gesendet lehnt SQN sie ab.
- Probe mit Ton: WAV, 4 s, mono, Antwort rund 0,5 MiB. Bei ausgeschaltetem Schalter nur Messwerte und M018.
- Ohne oder mit falschem Token beginnt der Inspector eine OAuth-Anmeldung (wie in 13.2), mit `Origin`-Kopf meldet er 403.
- Mit `--strict` zwei **Hinweise** zur Übertragbarkeit: `load_patch.patch` und `set_setting.value` nennen im Schema keinen Typ. Gültig nach JSON Schema 2020-12; ob ein Ziel-Client sich daran stört, ist offen.

**Automatische Tests** (laufen in `ctest`, ohne Netz außer `127.0.0.1`): neu sind zwei Instanzen in einem Prozess und zwei Prozesse mit gleichzeitigen Clients (Änderungen, Rückgängig, Vorschläge, Speichern unter demselben Namen), Schließen während Anfragen, Vorschau, Wurf, Messung, Macro-Test und Speichern eines Entwurfs, Last mit kaputten und langsamen Verbindungen, An/Aus und Instanzen, die kommen und gehen, sowie die bisher fehlenden Punkte aus Abschnitt 9.

**Gefunden und behoben:**

- Schloss die letzte Instanz, während eine Anfrage wartete oder rechnete, bekam der Client gar keine Antwort. Jetzt kommt M005 (oder das fertige Ergebnis). Vorschau und Würfel meldeten dabei außerdem „dauert zu lange“ statt M005.
- Den Stillstand beim Schließen während eines Speicherns (13.7) hat diese Prüfung unabhängig auch gefunden; die Korrektur aus 13.7 gilt.

**Last und Speicher** (Stand `8d90028` mit den Korrekturen oben): 90 s mit 8 Client-Threads (1230 Runden, 410 Mal aus und wieder an, gut 210 000 beantwortete Anfragen, keine falsche Antwort): Speicher bleibt bei rund 7 MB stehen, offene Dateien und Threads sind danach wie vorher. Die Server-Tests liefen mit AddressSanitizer und UndefinedBehaviorSanitizer ohne Befund, mit ThreadSanitizer ebenfalls. Apples AddressSanitizer findet keine Speicherlecks.

**Nicht geprüft:** ein echter KI-Client, die Web-Oberfläche des Inspectors, RealtimeSanitizer (fehlt im Apple-Compiler, läuft in CI), Windows, Live und Logic.

### 13.13 Vierte Sicherheitsprüfung (26.12.2026)

Geprüft wurde, was nach 13.7 dazukam (13.9 bis 13.11). Behoben:

- **Vorschlag „neuer Klang“:** Tonhöhenquelle, Oversampling und ADAA eines Slots fehlten in der Zusammenfassung. Jetzt stehen sie wie bei anderen Vorschlägen unter den Werten, die vom Standard abweichen. **Warum:** 5.3 verlangt alle.
- **Vorschlag „neuer Klang“ mit langen Formeln:** Das Öffnen hielt das Fenster rund 2 Sekunden an (8 Slots mit je 4096 Zeichen), weil der Umbruch immer die ganze Restzeile vermaß. Jetzt misst er nur etwa eine Zeile voraus (rund 0,2 s). Der Umbruch selbst ist gleich.
- **Marke „von KI“:** Bestand die Tag-Liste eines Entwurfs aus 16 Kategorien, entstanden 17 Tags, und das Speichern scheiterte mit „Name nicht möglich“. Jetzt weicht dann der letzte Tag.

### 13.14 Entscheidungen von Maxx (26.12.2026)

- Kennzeichen und Filter „von KI“ sind so freigegeben, auch die Regel beim Speichern unter neuem Namen (13.11).
- **Würfel-Sperren:** Sie bleiben, wenn die KI mit `load_preset` ein Preset lädt, wie schon bei `load_patch`. Lädt die Person selbst, ändert sich nichts.
- **Token erneuern:** Wartende Vorschläge verfallen (3.1).
- **Wartende Vorschläge:** 4 Änderungen und dazu 20 neue Klänge je Instanz (13.7). Neue Klänge warten 60 Minuten statt 10. **Warum:** So bleibt Zeit, sie in Ruhe durchzusehen.
- **Viele Presets ohne Aufsicht:** `save_preset` darf 500 Mal je Programmlauf speichern statt 100. **Warum:** Mit ausgeschaltetem Nachfragen soll die KI 100 bis 200 Presets am Stück bauen können. Die letzten 100 Plätze des Ordners bleiben weiter frei.

### 13.15 Lokale Modelle: kürzere Texte (27.12.2026, Zweig `feat/mcp-local-models`)

Du hast LM Studio angebunden, und es war sehr langsam. Gemessen auf Deinem Mac (36 GB) mit `tools/local-models/agent_loop.py`, gegen eine eigene SQN-Instanz.

**Warum langsam:** Ein Modell liest vor seiner ersten Antwort die ganze Werkzeugliste. Qwen 3.8 27B und Muse Glimmer lesen dabei rund 100 Token pro Sekunde, das waren **111 Sekunden**, bevor das erste Wort kam. Folgefragen im selben Chat sind schneller, weil LM Studio sich das Gelesene merkt.

| Erste Nachricht | vorher | nachher |
| --- | --- | --- |
| `tools/list` (Zeichen) | 33.500 | 23.700 |
| Qwen 3.8 27B, alle 26 Werkzeuge | 111 s | 75 s |
| Qwen 3.8 27B, 10 Werkzeuge | 39 s | 27 s |
| Muse Glimmer, alle / 10 | 111 s / – | 81 s / 30 s |
| Gemma 4 E4B, alle / 10 | 10,2 s / 3,5 s | 6,5 s / 2,2 s |

**Was geändert ist:**

- Kurze Beschreibungen. Beispiel und Fehler-IDs werden nicht mehr mitgeschickt (sie bleiben in `mcp_tools.json` und werden weiter geprüft). **Warum auch die Beispiele:** Gemma übernahm die erfundene `instance_id` aus einem Beispiel wörtlich in einen Aufruf.
- Der Satz zum Bestätigungsmodus steht nur noch in den `instructions` und bei `get_proposal`, nicht bei jedem Werkzeug. Die Antwort `{proposal_id, state: "waiting"}` sagt es selbst.
- `instructions` und Fehlertexte sagen, dass `instance_id` und `revision` aus `list_instances` kommen und nicht beim Menschen erfragt werden. **Warum:** Gemma fragte Dich danach.
- `set_formula` nennt Slot und Rolle in der Antwort; die Beschreibung sagt, wie man eine Hüllkurve schreibt. Ein unbekanntes Feld wird mit der Liste der erlaubten beantwortet.
- Die Anleitung (`preset_guide`) sagt jetzt, dass ein springender Pitch-Slot, den ein Osc oder Shaper liest, die Rolle `osc` braucht (sonst Klicks, `clock_clicks`).
- Kein Werkzeug entfernt oder umbenannt; Rechte, Bestätigung und Grenzen unverändert.

**Ergebnis doppelt (Text und `structuredContent`):** bleibt. Das MCP sagt, ein Werkzeug sollte das JSON auch als Text liefern, und Clients, die nur den Text lesen, bekämen sonst nichts. Doppelt ist es nur auf der Leitung.

**Offen:** Ob LM Studio die `instructions` an das Modell weitergibt, ließ sich nicht prüfen (die Messung gibt sie als System-Text mit). Deshalb steht das Wichtigste auch in Beschreibungen und Fehlertexten.


### 13.16 Abschlussprüfung des Servers (27.12.2026, Zweig `review/mcp-final`)

Geprüft wurde der Server als Ganzes, vor allem das seit 13.13 Dazugekommene: ältere Protokollversionen, Seiten in `list_presets`, `clock_clicks`, Speichern ohne Aufsicht, `retry`-Angaben, die späten Prüfungen der Schalter und das Warten auf einen freien Platz. Kein Weg zu Deinen Dateien, zu fremdem Code oder zu einem Absturz der DAW gefunden. Behoben:

- **Warten auf einen freien Platz:** Eine wartende Anfrage wurde alle 50 ms neu geprüft. Sie verbrauchte so das Kontingent „20 pro Sekunde“ und konnte sich selbst mit „zu viele Anfragen“ abweisen. Und was der Client während des Wartens nachschickte, sammelte SQN ohne Grenze im Speicher der DAW (im Test 64 MiB in 0,3 s; nur mit gültigem Token). Jetzt wird sie einmal geprüft und bis zum freien Platz nicht weiter gelesen.
- **Token erneuern:** Eine Änderung oder ein Speichern, das schon angekommen war (ein Wurf oder die Prüfung eines Entwurfs rechnet bis zu 30 s), wurde nach dem Erneuern noch ausgeführt. Jetzt kommt `SQN-M001`, und nichts wird geändert. **Warum:** 3.1 sagt, das alte Token gilt sofort nicht mehr. Lesende Anfragen, die schon laufen, werden noch beantwortet.

**Geprüft** auf einem Mac mit Apple Silicon: MCP-, Werkzeug- und Schutz-Tests mit AddressSanitizer und UndefinedBehaviorSanitizer ohne Befund, mit ThreadSanitizer ohne Befund (dort schlägt nur eine Zeitprüfung im Test „200 Presets ohne Aufsicht“ fehl, weil der Lauf so langsam ist, dass er nie auf die Sekunde zwischen zwei Speichern warten muss), Fuzzer mit drei neuen Startwerten zu je 127 830 Eingaben, dazu alle 121 Tests des Produkt-Builds. **Nicht geprüft:** ein echter KI-Client, Windows, Linux, Live und Logic, ein Scanner für bekannte Schwachstellen in den Abhängigkeiten.

### 13.17 Abschluss vor der Beta (27.12.2026, Zweig `fix/mcp-closing`)

**Inspector 2.20.0** wiederholt (Kommandozeile, Node 26.14.0, Ären `modern`, `legacy` und `auto`) gegen den Testserver mit eigenem Ordner und freiem Port: 26 Werkzeuge (11 nur lesend), alle mit gültiger Eingabe erfolgreich aufgerufen, außer `set_constant_binding`: dort kam nur die richtige Ablehnung `SQN-C015` an (den gültigen Fall decken die automatischen Tests ab). `resources/list`, `resources/templates/list`, `resources/read` und die Fehlerfälle wie in 13.12. Neu gegenüber 13.12: `legacy` verbindet sich jetzt. Mit `--strict` sind es vier **Hinweise** zu Feldern ohne Typ (`load_patch.patch`, `render_preview.draft`, `save_preset.draft`, `set_setting.value`), keine Fehler.

**Bekannte Lücken in fremden Teilen** (JUCE 9.0.7 und was darin mitkommt; NVD, OSV, GitHub-Hinweise; hingeschickt wurden nur Namen und Versionen). Nichts wurde aktualisiert. Keine Lücke liegt in Code, der bei SQN fremde Daten bekommt:

| Teil | Meldung | Bei SQN |
| --- | --- | --- |
| libpng 1.6.58 | CVE-2026-46675 (GHSA-qvg3-h654-xq3j), Absturz bei manipulierter PNG | eingebaut; gelesen werden nur die mitgelieferten Bilder. Mit dem nächsten JUCE erledigen |
| libvorbis 1.3.7 | CVE-2026-137078, -137079 (Lesen von Ogg-Dateien) | eingebaut, aber SQN öffnet keine Audiodateien |
| libFLAC 1.5.0 | CVE-2026-137081 (Speicherleck beim Schreiben), OSV-2024-678 (Lautheitsangleich) | SQN schreibt und liest kein FLAC |
| zlib 1.3.2 | CVE-2026-85091 (`gzwrite`) | nicht eingebaut |
| stb_image_write 1.16 | CVE-2026-102805 (Überlauf bei riesigen Bildern) | eingebaut, wird mit fremden Daten nicht aufgerufen |

Zu HarfBuzz und SheenBidi (sie setzen auch Texte aus fremden Presets) ist für diese Versionen nichts bekannt. **Warum kein Update:** Die Teile kommen mit JUCE; einzeln getauscht wären sie ein eigener, ungetesteter Stand. Die Prüfung gehört vor jedes Release. Am 28.12.2026 vor der Beta in NVD wiederholt: seit dem 20.12. keine neuen Einträge zu diesen Teilen.

**Vier kleine Punkte:**

- **Schließen während `save_preset`:** Las SQN gerade den Preset-Ordner, wartete das Schließen der letzten Instanz auf das Ende. Jetzt hört es nach der laufenden Datei auf, antwortet `SQN-M005` und schreibt nichts. Ein Speichern, das Du schon bestätigt hast, wird wie bisher fertig geschrieben (13.7).
- **Antwort über 2 MiB:** Der größte Patch, der sich laden lässt, passt (knapp 2,0 MB). Eine lange Seite von `list_presets` mit sehr langen Namen und Tags passte nicht und kam als „Internal error“ an. Jetzt kommt `SQN-M003` mit dem Rat, weniger auf einmal zu verlangen. Ändernde Werkzeuge sind ausgenommen.
- **Spurname:** Der AU-Wrapper von JUCE gibt ihn auf dem Thread weiter, auf dem der Host ihn setzt (VST3: immer auf dem Message-Thread). Der Name ist jetzt geschützt. **Warum:** Sonst kann er sich ändern, während die Instanzliste ihn liest.
- **Test „200 Presets ohne Aufsicht“:** hängt nicht mehr davon ab, wie schnell der Rechner ist.
- **Weitere Tests mit festen Wartezeiten:** Der Plug-in-Test wartete 200 ms darauf, dass ein fremder Thread seinen Stand abgegeben hat, ein Werkzeug-Test 2 s auf eine geschriebene Datei. Beide warten jetzt auf das Ereignis selbst. **Warum:** Mit künstlich gebremstem Thread oder Schreiben schlugen sie fehl.

### 13.18 Schalter „Nur Grundwerkzeuge“ (28.12.2026, E13)

Für kleine lokale Modelle (13.15). **Standard aus**, dann ändert sich nichts. Gespeichert wie die anderen Schalter des KI-Zugriffs in den Einstellungen (`mcp_basic`), sichtbar auf der Seite „Verbindung“.

**Ist er an:**

- `tools/list` nennt nur zehn Werkzeuge, in der gewohnten Reihenfolge: `get_patch`, `get_reference`, `list_instances`, `list_presets`, `load_preset`, `save_preset`, `set_formula`, `set_knob`, `set_macro`, `undo`. Welche das sind, steht in `mcp_tools.json` (`basic`).
- `tools/call` für ein anderes Werkzeug wird mit `SQN-M023` abgelehnt, noch vor der Prüfung der Argumente. **Warum ablehnen und nicht nur verstecken:** Ein Client kann die alte Liste noch kennen. Ein unbekannter Name bleibt wie bisher `-32602`.
- **Texte, die auf fehlende Werkzeuge zeigen würden,** gibt es in einer zweiten Fassung: die `instructions`, die Beschreibung von `list_presets` und die Anleitung (`preset_guide`, auch als Ressource). Die Anleitung lässt das Probehören weg und schreibt Entwürfe direkt mit `save_preset`, das sie wie immer prüft und auf den Pegel bringt. Die anderen neun Beschreibungen sind unverändert.
- **Bestätigungsmodus:** Ohne `get_proposal` kann der Client nicht nachfragen. Die Antwort „wartet“ trägt deshalb zusätzlich `note`: Du entscheidest im SQN-Fenster, die KI soll es Dir sagen, auf Deine Antwort warten und dann in `get_patch` oder `list_presets` nachsehen. **Folge:** Ob Du abgelehnt hast oder der Vorschlag verfallen ist, erfährt die KI nicht, und mehrere Änderungen gehen nur nacheinander mit Deiner Antwort dazwischen. Ein elftes Werkzeug gibt es dafür nicht.

**Umschalten bei verbundenem Client:** SQN meldet Listenänderungen nicht (2.1: kein `subscriptions/listen`, kein offener Datenstrom, auch bei den älteren Revisionen). Die Listen tragen `ttlMs: 0`, ein Client darf also jederzeit neu fragen, muss aber nicht. Der Server folgt sofort: Abgelehnt wird ab der nächsten Anfrage. Die kurze oder lange Liste und die `instructions` sieht der Client oft erst nach neuem Verbinden. Das sagt der Hinweis am Schalter. Ein zweiter SQN-Prozess übernimmt den Schalter innerhalb etwa einer Sekunde.

**Nicht gemessen:** Wie schnell ein lokales Modell mit diesem Stand antwortet. Die Zahlen in 13.15 stammen von einer Messung mit denselben zehn Werkzeugen vor dem Schalter.
