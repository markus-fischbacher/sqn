# MCP-Sicherheits-Checkliste

**Datum:** 27.12.2026
**Stand des Codes:** Zweig `docs/mcp-owasp`, Commit `60a6816` (auf `mcp/ui` `d7f5f7d`)
**Quellen**, beide gelesen am 27.12.2026:

- [OWASP MCP Security Cheat Sheet](https://cheatsheetseries.owasp.org/cheatsheets/MCP_Security_Cheat_Sheet.html) (Wortlaut aus der [Quelldatei im OWASP-Repository](https://github.com/OWASP/CheatSheetSeries/blob/master/cheatsheets/MCP_Security_Cheat_Sheet.md))
- [MCP Security Best Practices, Revision 2026-07-28](https://modelcontextprotocol.io/specification/2026-07-28/basic/security_best_practices)

## Ergebnis

Von 146 Zeilen sind 47 erfüllt, 30 teilweise, 2 offen und 67 nicht zutreffend. Darin steckt der Abschnitt „Do und Don’t“, der die Punkte davor wiederholt; ohne ihn sind es 41 erfüllt, 20 teilweise, 1 offen und 58 nicht zutreffend. Der Kern hält: nur `127.0.0.1`, Token bei jeder Anfrage, `Host`- und `Origin`-Prüfung, feste und kleine Werkzeugliste ohne Dateien, Programme oder Netz, Bestätigung ab Werk. Offen ist ein Lauf mit einem Werkzeug-Scanner. Die Abhängigkeiten sind am 27.12. einmal von Hand auf bekannte Lücken geprüft (Spec 13.17), automatisch prüft noch nichts. Die meisten Teilpunkte liegen an der Bauart (Plugin im DAW-Prozess, ein festes Token) oder beim KI-Programm. Das ist eine Selbstprüfung am Quelltext und mit Tests auf einem Mac, keine unabhängige Prüfung; Windows, Live und Logic waren nicht dabei.

**Nachtrag 29.12.2026** (gegen den Code auf `main`, Commit `eea514b`; die Testläufe wurden nicht wiederholt): Neu bewertet ist M19. Seit der Abschlussprüfung vom 27.12. (Spec 13.16) wird nach „Token erneuern“ auch eine schon angekommene Änderung oder ein Speichern mit `SQN-M001` abgelehnt (`testRenewWhileWaiting`); laufende Leseanfragen werden noch beantwortet. Die Zählung oben ist angepasst (vorher 46 erfüllt und 31 teilweise, ohne „Do und Don’t“ 40 und 21). Der Schalter „Nur Grundwerkzeuge“ (seit 28.12., Spec 13.18) ist bei R4, 1.1, 1.5 und M35 berücksichtigt und ändert dort keine Bewertung. Die übrigen Zeilen sind nicht neu bewertet; die genannten Testnamen gibt es alle im Code.

## Was zu tun bleibt (Empfehlungen)

| Punkte | Sache | Empfehlung |
| --- | --- | --- |
| 9.4, D12 | Von Hand geprüft (27.12., Spec 13.17), aber nicht automatisch, obwohl der Plan eine Prüfung verlangt | Vor jedem Release wiederholen und als Schritt in die Release-Liste aufnehmen; bei einem neuen JUCE besonders libpng ansehen; Dependabot-Warnungen im Repository einschalten (Einstellung: entscheidet Maxx) |
| 2.4, D10 | Kein Scanner-Lauf | Einmal vor dem Release, nur wenn er ohne Versand der Texte läuft; sonst weglassen (die Texte sind fest und öffentlich) |
| 1.4 | Token läuft nie ab | So lassen: ein Ablauf zwänge zum Neu-Eintragen, ohne gegen Programme auf demselben Rechner viel zu helfen |
| 2.5 | Kein `pattern`, vier Felder ohne Typ | So lassen: der Code prüft danach; bei Problemen mit einem Ziel-Client Typen ergänzen |
| 4.2, N1 | Sehr lange Werte im Vorschlag gekürzt | Kurz: im Vorschlag bei „bytes not shown“ die ganze Formel aufklappbar machen (Änderung an freigegebener Oberfläche, entscheidet Maxx) |
| 4.3, D4 | Nachfragen abschaltbar | So lassen (O18); Schutz und Hinweis bleiben |
| 6.4 | Sitzungs-ID der alten Revisionen nicht zufällig | So lassen: sie gibt kein Recht |
| 6.6 | Anderes Programm auf dem Wunschport bekommt das Token | So lassen (Spec 13.4), Warnung bleibt |
| 6.8, 6.9, N8 | Token im Klartext (bei uns 0600, beim KI-Programm je nach Programm); Windows ohne eigene Dateirechte | Kein Schlüsselbund (Rückfragen im Host); Windows-Rechte setzen, wenn Windows wieder getestet wird |
| 9.3 | Ad-hoc bzw. unsigniert | Wie entschieden: Apple-Konto vor Phase 5, SignPath nach dem ersten Release |
| 10.1, D11 | Protokoll ohne Parameter und nur im Speicher | So lassen: keine Patch-Inhalte auf der Platte; für die Person zählt „was hat sich geändert“, das zeigen Vorschlag und Rückgängig |
| 10.3 | Keine Mustererkennung | So lassen |
| 3.1, D3, N4, R9, M22 | Keine Sandbox | Nicht machbar für ein Plugin; Fuzzing und Sanitizer beibehalten |
| R2, R3, R5, R7, 13.1, D8, N7, N9 | Aufgabe des KI-Programms | Hilfeseite „KI-Zugriff“ (Absatz „Worauf Du in Deinem KI-Programm achten solltest“, neu; Wortlaut bitte prüfen) |

## Belege

Die Tests liegen in `core/tests/mcp_tests.cpp` (`testServer`, `testSources` …), `core/tests/mcp_tool_tests.cpp` (`testInjection`, `testConfirm` …), `core/fuzz/fuzz_mcp.cpp` (`sqn_mcp_fuzz_run`), `src/plugin/mcp_plugin_tests.cpp` (`sqn_mcp_plugin_tests`) und `src/plugin/ui_tests.cpp` (`sqn_ui_tests_*_mcp`). „Siehe 3.1“ verweist auf eine Zeile dieser Liste; „Spec“ ist `SPEC-mcp-v0.1.md`.

## A1. OWASP: Hauptrisiken

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| R1 | Vergiftete Werkzeug-Texte (Anweisungen in Beschreibung, Schema, Antwort) | ja | Beschreibungen und Schemas sind fest eingebaut und enthalten nichts aus Dateien. Fremde Texte in Antworten stehen gesäubert unter `untrusted` (`core/src/mcp/text.cpp`). Tests: `testInjection`, `testBlockTexts`, `testGetPreset`, `testLoadPatchTexts`. Ob das Modell sich daran hält, ist Sache des KI-Programms; die Hilfeseite „KI-Zugriff“ sagt das. | erfüllt |
| R2 | Nachträglich geänderte Werkzeuge („Rug Pull“) | ja | Werkzeugtexte sind Teil des Programms und ändern sich nur mit einem Update (CI: `sqn_mcp_tools_generated`). Ein erneutes Nachfragen nach einem Update ist Sache des KI-Programms; die Hilfeseite weist darauf hin. | teilweise |
| R3 | Ein fremder Server steuert die Nutzung unserer Werkzeuge | ja | Das entsteht im KI-Programm. SQN kann es nicht verhindern, begrenzt aber den Schaden (Vorschläge, gesperrter Limiter und Master; `testConfirm`, `testPresetKeeps`). Hilfeseite: Absatz „Andere MCP-Server“. | teilweise |
| R4 | „Confused Deputy“: Server handelt mit eigenen, breiten Rechten | ja | Der Server läuft im DAW-Prozess mit Deinen Rechten. Er bietet nur 26 feste Werkzeuge: keine Dateien, Programme oder Netzziele (`testSources`, `testResources`, `testHostile`, `testList`). Mit dem Schalter „Nur Grundwerkzeuge“ (ab Werk aus) sind es zehn, die anderen werden mit `SQN-M023` abgelehnt (`testBasicTools`). | erfüllt |
| R5 | Datenabfluss über harmlos wirkende Aufrufe | ja | SQN sendet selbst nichts (`testSources`: keine ausgehende Verbindung). Was die KI gelesen hat, kann sie über andere Server weitergeben: Sache des KI-Programms, Hilfeseite „Andere MCP-Server“ und „Was zum Anbieter geht“. | teilweise |
| R6 | Zu weite Rechte oder OAuth-Scopes | nein: kein OAuth, keine fremden Dienste | Ein Token für SQN, sonst nichts. | nicht zutreffend |
| R7 | Lieferkette: unbekannte Server-Pakete | ja, für uns als Herausgeber | Siehe 9.1 bis 9.7. | teilweise |
| R8 | Nachrichten nach dem TLS-Ende verändert oder wiederholt | nein: kein TLS-Ende, kein Proxy, nur `127.0.0.1` | Gegen doppelte Änderungen hilft die Revisionsnummer (`testTwoClients`, `testConfirm`). | nicht zutreffend |
| R9 | Ausbruch aus der Sandbox: Server mit vollem Rechnerzugriff | ja | Ein Plugin kann sich nicht selbst einsperren. Siehe 3.1. | teilweise |

## A2. OWASP: Bewährte Vorgehensweisen

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| 1.1 | Jeder Server bekommt nur, was er braucht | ja | Keine Werkzeuge zum Löschen, Überschreiben, für Dateien oder Transport; Limiter und Master gesperrt (`testList`, `testSaveNeverChanges`, `testPresetKeeps`, `testHostile`). Du kannst die Liste auf zehn Werkzeuge verkleinern (`testBasicTools`, `sqn_mcp_plugin_tests`). | erfüllt |
| 1.2 | Eigene, begrenzte Zugangsdaten je Server, nie geteilt | ja | SQN hat ein eigenes Token nur für sich (`testToken`). Alle KI-Programme auf dem Rechner teilen es; getrennte Rechte je Programm gibt es nicht (Entscheidung Spec 3.1). | erfüllt |
| 1.3 | Enge OAuth-Scopes | nein: kein OAuth | – | nicht zutreffend |
| 1.4 | Kurzlebige Token statt dauerhafter | ja | Festes Token ohne Ablauf; „Token erneuern“ ersetzt es (`testToken`, `testServer`). | teilweise |
| 1.5 | Nur-Lesen dort erzwingen, wo die Daten liegen, und nachprüfen | nein: es gibt keinen Nur-Lesen-Modus | Am nächsten kommt der Bestätigungsmodus (`testConfirm`). „Nur Grundwerkzeuge“ verkleinert die Liste, ändern und speichern geht damit weiter. Dass als lesend markierte Werkzeuge nichts ändern, prüft `testToolDefinitions`. | nicht zutreffend |
| 2.1 | Beschreibungen und Schemas vor der Freigabe ansehen | ja (Aufgabe des KI-Programms) | `tools/list` liefert alles; Quelle `core/reference/mcp_tools.json`, öffentlich. | nicht zutreffend |
| 2.2 | Das ganze Schema ist Angriffsfläche, nicht nur die Beschreibung | ja | Schemas sind fest eingebaut; einsetzt werden nur Namen und Bereiche aus eigenen Tabellen (`core/src/mcp/tools.cpp`). `testInjection` prüft die Beschreibungen, `testToolDefinitions` die erlaubten Schema-Wörter. | erfüllt |
| 2.3 | Definitionen per Hash festnageln, Änderungen prüfen | ja (im KI-Programm) | Auf unserer Seite: Liste sortiert und zur Laufzeit unveränderlich, erzeugte Datei wird in CI geprüft (`sqn_mcp_tools_generated`). Kein veröffentlichter Hash. | nicht zutreffend |
| 2.4 | Prüfwerkzeug wie `mcp-scan` laufen lassen | ja, vor einem Release sinnvoll | Nicht gemacht. Ungeprüft ist auch, ob ein solches Werkzeug die Texte an einen Dienst schickt. | offen |
| 2.5 | Strenges Schema: keine Zusatzfelder, Muster für Texte | ja | Jedes Objekt ist geschlossen, jeder Text hat Höchstlänge oder Auswahlliste (`testToolDefinitions`, `testHostile`). Kein `pattern`; Namen prüft der Code (`testPresets`). Vier Felder ohne Typ (`set_setting.value`, `load_patch.patch`, `draft` bei zwei Werkzeugen) werden danach geprüft. | teilweise |
| 3.1 | Server in einer Sandbox mit minimalen Rechten | ja | Nicht möglich für ein Plugin im DAW-Prozess. Ersatz: kleine Werkzeugliste, strenge Prüfung, Fuzzing (`sqn_mcp_fuzz_run`), Sanitizer in CI. | teilweise |
| 3.2 | Dateizugriff auf nötige Ordner beschränken | ja | Kein Werkzeug nimmt Pfade; geschrieben wird nur Token, Instanzliste und neue Presets im Preset-Ordner (`testHostile`, `testGetPreset`, `testResources`). Vom Betriebssystem erzwungen ist das nicht. | erfüllt |
| 3.3 | Netzwerk abschalten, wenn nicht nötig | ja | Nur Lauschen auf `127.0.0.1`, keine ausgehende Verbindung (`testLoopbackOnly`, `testSources`). Schalter aus: kein Port (`testServer`, `sqn_mcp_plugin_tests`). | erfüllt |
| 3.4 | Lokal lieber stdio als ein offener Port | nein: der Server steckt im laufenden DAW-Prozess, ein KI-Programm kann ihn nicht als Prozess starten (Spec 2.1, O4) | Stattdessen HTTP auf `127.0.0.1` mit Token. | nicht zutreffend |
| 3.5 | Heikle Server von anderen trennen | nein: SQN verwaltet keine Zahlungen, Anmeldedaten oder Personendaten | – | nicht zutreffend |
| 4.1 | Bestätigung für zerstörende oder datenteilende Aktionen | ja | Bestätigungsmodus ab Werk an; Ton geht nur mit eigenem Schalter an die KI (`testConfirm`, `testRender`, `sqn_mcp_plugin_tests`). | erfüllt |
| 4.2 | Alle Parameter eines Aufrufs zeigen | ja | Der Vorschlag zeigt den berechneten Unterschied alt/neu (`testSummary`). Sehr lange Werte werden sichtbar gekürzt („bytes not shown“, `core/src/mcp/changes.cpp`), dann ist nicht alles zu sehen. | teilweise |
| 4.3 | Nie automatisch zustimmen | ja | Ab Werk wartet jede Änderung (`testConfirm`). Du kannst das Nachfragen abschalten (Entscheidung O18). | teilweise |
| 4.4 | Die Bestätigung darf nicht durch Texte der KI umgangen werden | ja | Übernehmen geht nur per Klick im Plugin, kein Werkzeug kann es (`testList`, `testGuard`). Texte der KI sind in der Zusammenfassung gekennzeichnet; Sperrzeit gegen Doppelklick (`sqn_ui_tests_*_mcp`). | erfüllt |
| 4.5 | Ein vorhandenes Werkzeug ist keine Zustimmung zum Aufruf | ja (KI-Programm und SQN) | Im Programm: dessen Rückfragen (Hilfeseite). In SQN: Vorschläge (`testConfirm`). | erfüllt |
| 4.6 | Zusätzliche Freigabe je nach Wirkung, nicht nur nach Lesen/Schreiben | ja | Ton (Datenweitergabe) hat einen eigenen Schalter, Limiter/Master sind ganz gesperrt, Lautstärke wird gemessen (`testRender`, `testLouder`, `testGuard`). Lesen braucht keine Freigabe. | erfüllt |
| 4.7 | Freigabe an genau die Aktion binden, nicht wiederverwendbar | ja | Ein Vorschlag läuft höchstens einmal, verfällt bei anderer Revision, nach Zeit und nach Token-Erneuerung (`testConfirm`, `testQueue`). | erfüllt |
| 4.8 | Prüfung im KI-Programm vor jedem Aufruf (Hook) | ja (Aufgabe des KI-Programms) | SQN prüft unabhängig davon selbst. | nicht zutreffend |
| 4.9 | Zahlungsbedingungen eines Werkzeugs prüfen | nein: nichts kostet Geld | – | nicht zutreffend |
| 4.10 | Ausgabenlimits | nein: keine Zahlungen | Die Token- und Rechenkosten der KI begrenzt ihr Programm. SQN begrenzt Anfragen und Rechenzeit (6.7). | nicht zutreffend |
| 5.1 | Alle Eingaben als unvertraut prüfen | ja | Eigener strenger JSON-Leser, Schema, derselbe Prüfer wie die Oberfläche (`testHostile`, `testHttpParser`, `testManyKeys`, `sqn_mcp_fuzz_run`). | erfüllt |
| 5.2 | Gegen Einschleusung (SQL, Kommandos, Pfade) säubern | ja | Kein SQL, keine Kommandos, keine Pfade (`testSources`, `testPresets`, `testHostile`). | erfüllt |
| 5.3 | Ausgaben säubern, bevor sie zur KI gehen | ja | Steuer- und unsichtbare Zeichen entfernt, Längen begrenzt (`testHttpParser`, `testInjection`, `testGetPreset`). | erfüllt |
| 5.4 | Nie rohe Shell-Befehle oder Pfade weiterreichen | ja | `testSources`, `testResources`, `testGetPreset`. | erfüllt |
| 5.5 | SSRF: keine beliebigen Adressen abrufen | nein: kein Werkzeug ruft Adressen ab | `testSources`. | nicht zutreffend |
| 5.6 | SSRF-Prüfung auf jedem Sprung einer Weiterleitung | nein: keine Abrufe | – | nicht zutreffend |
| 6.1 | Anmeldung für alles Nicht-Öffentliche | ja | Jede Anfrage braucht das Token, auch `server/discover` (`testServer`, `testRateLimit`). | erfüllt |
| 6.2 | OAuth nach MCP-Profil, `resource`-Parameter | nein: festes Token statt OAuth, laut Spezifikation erlaubt (Spec 3.1) | – | nicht zutreffend |
| 6.3 | Nur für diesen Server ausgestellte Token annehmen, nie weiterreichen | ja | SQN kennt nur sein eigenes Token und ruft nichts auf (`testServer`, `testSources`). | erfüllt |
| 6.4 | Anmeldung bei jeder Anfrage; Sitzungs-IDs nie als Anmeldung, zufällig und gebunden | ja | Token bei jeder Anfrage, auch in den alten Revisionen (`testServer`). Die `Mcp-Session-Id` dort ist **nicht** zufällig: sie trägt nur den Client-Namen und gibt kein Recht; SQN führt keine Sitzungen. | teilweise |
| 6.5 | TLS für entfernte Verbindungen | nein: nur `127.0.0.1` | `testLoopbackOnly`. | nicht zutreffend |
| 6.6 | Identität des Servers prüfen (Zertifikat) | nein für entfernte Server; lokal dieselbe Frage | Bekannter Rest (Spec 13.4): Belegt ein anderes Programm zuerst den Wunschport, schickt ein KI-Programm ihm das Token. SQN warnt und bietet ein neues Token an (`testPorts`). | teilweise |
| 6.7 | Grenzen gegen Überlast: Rate, Mengen, Zeit | ja | 20 Anfragen/s, 5 Änderungen/s, 4 Verbindungen, Zeitlimits, Render- und Speichergrenzen (`testRateLimit`, `testBusyAndSlow`, `testStrangers`, `testRenderLimits`). | erfüllt |
| 6.8 | Geheimnisse im Schlüsselbund des Betriebssystems | ja | Datei im Nutzerordner, nur für Dich lesbar (0600, `testToken`, `testOpenToken`), kein Schlüsselbund. Windows: nur die Rechte des Profilordners (`core/src/mcp/token.cpp`), **ohne Test**. | teilweise |
| 6.9 | Token nie im Klartext in Einstellungen der Programme | ja (KI-Programm) | Die meisten Programme speichern die Kopfzeile im Klartext. Hilfeseite: Absatz „Token“. | teilweise |
| 6.10 | Nur an localhost binden | ja | Nur `127.0.0.1`, kein `::1` (`testLoopbackOnly`; auf Windows nicht gebaut). | erfüllt |
| 6.11 | Falschen `Origin` mit 403 ablehnen | ja | Jeder `Origin` wird abgelehnt, keine CORS-Kopfzeilen (`testServer`). | erfüllt |
| 6.12 | `Host` prüfen | ja | Genau `127.0.0.1:<Port>`, auch `localhost` wird abgelehnt (`testServer`). | erfüllt |
| 7.1 | Nachrichten zusätzlich signieren, wenn das Bedrohungsmodell es verlangt | nein: kein Weg zwischen den Enden, auf dem jemand ohne volle Rechte ändern könnte | – | nicht zutreffend |
| 8.1 | Jeden Server als eigene Vertrauenszone behandeln | ja (KI-Programm) | Hilfeseite „Andere MCP-Server“. | nicht zutreffend |
| 8.2 | Beschreibungen eines Servers dürfen andere nicht beeinflussen | ja | Unsere Texte reden nur über SQN (`core/reference/mcp_tools.json`, gelesen; **kein Test**). Fremde Beschreibungen abwehren muss das KI-Programm. | erfüllt |
| 8.3 | Datenflüsse zwischen Servern überwachen | ja (KI-Programm) | SQN sieht andere Server nicht. | nicht zutreffend |
| 8.4 | Proxy oder Gateway zur Trennung | ja (KI-Programm) | Nicht Teil von SQN. | nicht zutreffend |
| 9.1 | Nur Server aus vertrauenswürdiger Quelle installieren | ja, für uns als Quelle | Öffentliches Repository; Server ist Teil des Plugins. Die Hilfe empfiehlt keine fremde Brücke (**kein Test**). | erfüllt |
| 9.2 | Quelltext und Werkzeuge vor der Installation prüfbar | ja | AGPL, öffentlich; SBOM je Paket (`tools/make_sbom.py`, `tools/tests`). | erfüllt |
| 9.3 | Unversehrtheit per Prüfsumme oder Signatur | ja | SHA-256 je Paket (`tools/package_files.py`). Mac nur ad-hoc signiert, Windows unsigniert (Entscheidungen in CLAUDE.md). | teilweise |
| 9.4 | Abhängigkeiten auf bekannte Lücken prüfen | ja | Der Server hat keine fremden Bibliotheken; das Produkt nutzt JUCE (Tag `9.0.7`). Am 27.12. von Hand in NVD, OSV und den GitHub-Hinweisen geprüft: kein Treffer in Code, der fremde Daten verarbeitet (Spec 13.17). Automatisch geprüft wird nichts: Dependabot nur für GitHub Actions. | teilweise |
| 9.5 | Änderungen der Werkzeuge nach der Installation bemerken | ja (KI-Programm) | Siehe 2.3 und R2. | nicht zutreffend |
| 9.6 | Paketnamen gegen Tippfehler-Kopien prüfen | nein: SQN wird in keiner Paketquelle für MCP-Server angeboten | – | nicht zutreffend |
| 9.7 | Installierte Server laufend scannen | ja (KI-Programm) | – | nicht zutreffend |
| 10.1 | Jeden Aufruf mit vollen Parametern, Nutzer und Zeit protokollieren | ja | Protokoll mit Zeit, Programm, Werkzeug, Ergebnis, auch Ablehnungen; **ohne Parameter**, nur im Speicher, 200 Zeilen je Liste (`testServer`, `testLogKeepsChanges`, `testLogSaysDropped`, `testLogFlood`). | teilweise |
| 10.2 | Protokolle an ein SIEM | nein: Einzelplatz-Instrument ohne Netz | – | nicht zutreffend |
| 10.3 | Alarm bei ungewöhnlichen Mustern | nur teilweise sinnvoll | Keine Mustererkennung. Lauterwerden wird gemeldet (`testLouder`), Ablehnungen stehen gezählt im Protokoll (`testLogFlood`). | teilweise |
| 10.4 | Geheimnisse und Personendaten aus Protokollen halten | ja | Nie Token, nie Anfrage-Inhalt (`testServer`). Programmname und Preset-Name stehen darin. | erfüllt |
| 10.5 | Regelmäßige Sicherheitsprüfungen und Angriffssimulation | ja | Vier Prüfungen (Spec 13.4, 13.6, 13.7, 13.13); Negativtests, Fuzzing, Last (`testHostile`, `testServer`, `sqn_mcp_fuzz_run`). Vor dem Release erneut. | erfüllt |
| 10.6 | Protokolle fremder Komponenten bewerten | nein: eigene Komponente | – | nicht zutreffend |
| 11.1 | Deutliche Zustimmung vor einem neuen Server | ja | Ab Werk aus; einschalten, Adresse und Token selbst eintragen, mit Datenschutzsatz (`sqn_mcp_plugin_tests`, `sqn_ui_tests_*_mcp`). Den Dialog im KI-Programm stellt dieses. | erfüllt |
| 11.2 | Genauen Startbefehl zeigen | nein: kein Befehl, nur Adresse und Kopfzeile | – | nicht zutreffend |
| 11.3 | Quelle und Herausgeber erkennbar | ja | `serverInfo` „Sine Qua Non“ mit Version (`testServer`); Über-Dialog mit Quelltext-Link. Kryptografisch belegt ist das nicht (siehe 6.6). | erfüllt |
| 11.4 | Erneut fragen, wenn sich Werkzeuge ändern | ja (KI-Programm) | Hilfeseite „Nach einem Update“. | nicht zutreffend |
| 11.5 | Webinhalte dürfen nie eine Installation auslösen | ja | SQN installiert nichts und hat keinen Ein-Klick-Weg; Anfragen aus Browsern werden abgelehnt (`testServer`). | erfüllt |
| 12.1 | Jede Werkzeug-Antwort als unvertraut behandeln | ja (KI-Programm) | Wir kennzeichnen (`testInjection`). | nicht zutreffend |
| 12.2 | Daten klar abtrennen und das Modell anweisen | ja | Feld `untrusted` und Satz in den Server-Anweisungen (`core/reference/mcp_tools.json`, `testInjection`, `testList`). | erfüllt |
| 12.3 | Filtern nur als Zusatz, nicht als Schutz | ja | Kein Mustererkennen; Schutz sind wenige, geprüfte, rücknehmbare Aktionen (Spec 3.5). Eigenschaft der Bauart, **kein eigener Test**. | erfüllt |
| 12.4 | Folgeaufrufe im Code prüfen, unabhängig vom Modell | ja | Revision, Prüfer, Sperren, Vorschläge (`testTwoClients`, `testConfirm`, `testPresetKeeps`). | erfüllt |
| 12.5 | Aus Webseiten nur Struktur weitergeben | nein: keine Web-Werkzeuge | – | nicht zutreffend |
| 13.1 | Antworten im KI-Programm auf erlaubte Felder kürzen | ja (KI-Programm) | SQN selbst liefert den ganzen Patch samt Autor, Spur- und Preset-Namen. Die Hilfeseite sagt das. | teilweise |
| 13.2 | Personenangaben durch Platzhalter ersetzen | ja (KI-Programm) | Nicht in SQN; es kennt kaum solche Angaben (Autor, Spurname). | nicht zutreffend |
| 13.3 | Platzhalter nur gezielt wieder auflösen | nein: keine Platzhalter | – | nicht zutreffend |
| 13.4 | Grenzen dieser Verfahren beachten | ja | Freitext in Namen und Beschreibungen kann Personenangaben enthalten; Hilfeseite „Was zum Anbieter geht“. | nicht zutreffend |

## A3. OWASP: Do und Don’t

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| D1 | Minimale Rechte je Server und Werkzeug | ja | Siehe 1.1. | erfüllt |
| D2 | Beschreibungen prüfen und festnageln | ja (KI-Programm) | Siehe 2.1, 2.3. | nicht zutreffend |
| D3 | Lokale Server einsperren | ja | Siehe 3.1. | teilweise |
| D4 | Zustimmung für heikle Aufrufe | ja | Siehe 4.1, 4.3. | teilweise |
| D5 | Freigabe nach Risiko und bei Ausführung durchsetzen | ja | Siehe 4.6, 4.7. | erfüllt |
| D6 | Prüfung im Hook, im Fehlerfall sperren | ja (KI-Programm) | Siehe 4.8. | nicht zutreffend |
| D7 | Ein- und Ausgaben im Server prüfen | ja | Siehe 5.1, 5.3. | erfüllt |
| D8 | Antworten auf nötige Felder kürzen | ja (KI-Programm) | Siehe 13.1. | teilweise |
| D9 | Platzhalter für Personenangaben | ja (KI-Programm) | Siehe 13.2. | nicht zutreffend |
| D10 | Vergiftete Werkzeuge mit Scanner suchen | ja | Siehe 2.4. | offen |
| D11 | Alle Aufrufe zentral protokollieren | ja | Siehe 10.1. | teilweise |
| D12 | Quellen prüfen, Abhängigkeiten scannen | ja | Siehe 9.4. | teilweise |
| D13 | `Origin` und Token-Empfänger prüfen | ja | Siehe 6.3, 6.11. | erfüllt |
| D14 | Definitionen vor jeder Ausführung per Hash prüfen | ja (KI-Programm) | Siehe 2.3. | nicht zutreffend |
| N1 | Nicht ohne sichtbare Parameter zustimmen | ja | Siehe 4.2, 4.3. | teilweise |
| N2 | Beschreibungen nicht blind vertrauen | ja (KI-Programm) | Siehe 2.1. | nicht zutreffend |
| N3 | Token nicht zwischen Servern teilen | ja | Siehe 1.2. | erfüllt |
| N4 | Kein Vollzugriff auf den Rechner | ja | Siehe 3.1. | teilweise |
| N5 | Nichts Ungeprüftes aus öffentlichen Quellen installieren | ja (Nutzer) | Siehe 9.1. | nicht zutreffend |
| N6 | Nicht annehmen, gestern Freigegebenes sei unverändert | ja (KI-Programm) | Siehe R2. | nicht zutreffend |
| N7 | Wechselwirkungen zwischen Servern nicht übersehen | ja | Hilfeseite; siehe R3. | teilweise |
| N8 | Keine Geheimnisse in Quelltext, Klartext-Dateien, Protokollen | ja | Nicht im Quelltext und Protokoll (`testServer`); die Token-Datei ist Klartext, nur für Dich lesbar (6.8). | teilweise |
| N9 | Heikle Ergebnisse nicht ungekürzt an den Anbieter | ja (KI-Programm) | Siehe 13.1. | teilweise |
| N10 | Signaturen nicht als Pflicht ausgeben | ja | Wir behaupten keine; siehe 7.1 (**kein Test**). | erfüllt |
| N11 | Schlüssel nicht beim ersten Kontakt ungeprüft annehmen | nein: keine Server-Schlüssel | – | nicht zutreffend |
| N12 | Nicht nur die erste Adresse prüfen | nein: keine Abrufe | Siehe 5.6. | nicht zutreffend |

## B1. MCP-Sicherheitshinweise: Confused Deputy und Token

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| M1 | Zustimmung je Client, bevor zum fremden Dienst weitergeleitet wird | nein: SQN ist kein OAuth-Proxy, es gibt keinen fremden Dienst dahinter | – | nicht zutreffend |
| M2 | Liste freigegebener Clients je Person, sicher gespeichert | nein: SQN ist kein OAuth-Proxy, es gibt keinen fremden Dienst dahinter | – | nicht zutreffend |
| M3 | Zustimmungsseite: Client, Rechte, Rücksprungadresse; CSRF- und Rahmen-Schutz | nein: SQN ist kein OAuth-Proxy, es gibt keinen fremden Dienst dahinter | – | nicht zutreffend |
| M4 | Sichere Zustimmungs-Cookies | nein: SQN ist kein OAuth-Proxy, es gibt keinen fremden Dienst dahinter | – | nicht zutreffend |
| M5 | Rücksprungadresse exakt vergleichen | nein: SQN ist kein OAuth-Proxy, es gibt keinen fremden Dienst dahinter | – | nicht zutreffend |
| M6 | Zufälliger, einmaliger, kurzlebiger `state`, erst nach Zustimmung | nein: SQN ist kein OAuth-Proxy, es gibt keinen fremden Dienst dahinter | – | nicht zutreffend |
| M7 | Token nie durchreichen | nein: SQN ruft nichts auf | `testSources`. | nicht zutreffend |
| M8 | Keine Token annehmen, die nicht für diesen Server ausgestellt sind | ja | Nur das eigene, Vergleich in konstanter Zeit (`sameToken`; `testToken`, `testServer`). Die konstante Zeit ist **ohne Test**. | erfüllt |

## B2. SSRF (betrifft Clients und Anmeldeserver)

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| M9 | HTTPS für alle OAuth-Adressen | nein: SQN ist weder MCP-Client noch Anmeldeserver und ruft keine Adressen ab | – | nicht zutreffend |
| M10 | Private und reservierte Netze sperren | nein: SQN ist weder MCP-Client noch Anmeldeserver und ruft keine Adressen ab | – | nicht zutreffend |
| M11 | Weiterleitungsziele ebenso prüfen | nein: SQN ist weder MCP-Client noch Anmeldeserver und ruft keine Adressen ab | – | nicht zutreffend |
| M12 | Ausgangs-Proxy | nein: SQN ist weder MCP-Client noch Anmeldeserver und ruft keine Adressen ab | – | nicht zutreffend |
| M13 | DNS-Antwort zwischen Prüfung und Abruf festhalten | nein: SQN ist weder MCP-Client noch Anmeldeserver und ruft keine Adressen ab | – | nicht zutreffend |
| M14 | Anmeldeserver: Abruf von Client-Metadaten absichern | nein: SQN ist weder MCP-Client noch Anmeldeserver und ruft keine Adressen ab | – | nicht zutreffend |

## B3. Handles (Kennungen für Zustand)

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| M15 | Jede eingehende Anfrage prüfen | ja | `testServer`. | erfüllt |
| M16 | Besitz einer Kennung ist keine Anmeldung | ja | `instance_id`, `proposal_id`, `draft_id` und Sitzungs-ID wirken nur mit Token (`testServer`). | erfüllt |
| M17 | Kennungen zufällig und nicht erratbar | ja | Aus dem Zufall des Betriebssystems: Instanz 16 Byte, Vorschlag und Entwurf 8 Byte (`hub.cpp`, `proposals.cpp`, `tools_draft.cpp`). `testServer` prüft Länge und Verschiedenheit, die Zufälligkeit **ohne Test**. Die alte Sitzungs-ID ist keine Kennung für Zustand (6.4). | erfüllt |
| M18 | Kennungen verfallen lassen | ja | Vorschläge nach 10 bzw. 60 Minuten, Entwürfe höchstens 16, Instanzen mit dem Schließen (`testQueue`, `testDraftIds`, `testServer`). | erfüllt |
| M19 | Kennungen serverseitig an die Person binden | ja, eingeschränkt: es gibt eine Person und ein Token | Vorschläge und Entwürfe hängen am Token und verfallen mit ihm (`testQueue`, `testDraftIds`). Eine schon angekommene Änderung oder ein Speichern wird nach dem Erneuern mit `SQN-M001` abgelehnt (`tokenGate` in `core/src/mcp/tools_common.cpp`; `testRenewWhileWaiting`, für den Würfel **ohne eigenen Test**). Eine schon laufende Leseanfrage wird noch beantwortet. | erfüllt |

## B4. Lokaler Server

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| M20 | Client: vor Ein-Klick-Einrichtung Befehl zeigen und zustimmen lassen | nein: keine Ein-Klick-Einrichtung, kein Befehl | – | nicht zutreffend |
| M21 | Client: gefährliche Befehle hervorheben, warnen | nein: wir sind kein Client und liefern keinen Befehl | – | nicht zutreffend |
| M22 | Server mit minimalen Rechten in einer Sandbox, Rechte ausdrücklich erweitern | ja | Siehe 3.1. | teilweise |
| M23 | Server-Entwickler: stdio benutzen | nein: siehe 3.4 | – | nicht zutreffend |
| M24 | Bei HTTP ein Token verlangen (oder ein abgeschottetes IPC) | ja | Token bei jeder Anfrage (`testServer`, `testStrangers`). | erfüllt |
| M25 | DNS-Rebinding auf localhost abwehren | ja | `Host` und `Origin` (`testServer`). | erfüllt |

## B5. OAuth-Adressen, stdio-Proxy, Mix-up, Weiterleitung, CIMD, Scopes

| Nr | Punkt | Gilt für uns? | Was SQN tut, Beleg | Stand |
| --- | --- | --- | --- | --- |
| M26 | Client: nur http/https als Anmelde-Adresse | nein: kein OAuth | – | nicht zutreffend |
| M27 | Client: Adressen ohne Shell öffnen | nein: kein OAuth | SQN öffnet keine Adresse, die ein Client nennt (`testSources` für den Server). | nicht zutreffend |
| M28 | Web-Client: Content-Security-Policy | nein: kein Web-Client | – | nicht zutreffend |
| M29 | Client: Adressen streng prüfen | nein: kein OAuth | – | nicht zutreffend |
| M30 | Proxy: stdio-Prozesse einsperren und protokollieren | nein: kein Proxy, SQN startet nichts | `testSources`. | nicht zutreffend |
| M31 | Client: Proxy abschotten | nein: kein Proxy | – | nicht zutreffend |
| M32 | Mix-up: Antwort an den richtigen Anmeldeserver binden | nein: kein OAuth | – | nicht zutreffend |
| M33 | Nachgeahmte localhost-Rücksprungadressen | nein: kein OAuth | – | nicht zutreffend |
| M34 | Vertrauensregeln für Client-Metadaten | nein: kein OAuth | – | nicht zutreffend |
| M35 | Kleine Anfangsrechte, Erweiterung auf Nachfrage | nein: kein OAuth | Das eine Token erlaubt alles, was SQN anbietet. Mit „Nur Grundwerkzeuge“ bietet SQN weniger an; das gilt für alle Programme, nicht je Token. | nicht zutreffend |
| M36 | Keine Sammelrechte; behauptete Rechte serverseitig prüfen | nein: kein OAuth | – | nicht zutreffend |
