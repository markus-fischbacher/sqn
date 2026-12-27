# SQN – Plan für Phase 5 „Release“

**Status: ENTWURF, nicht freigegeben.** Nichts hiervon ist begonnen. Stand 27.12.2026 früh, `main` bei `d074226`, MCP-Zweig `mcp/ui` bei `e3eb864`.

Dieser Plan konkretisiert Phase 5 aus [PLAN.md](PLAN.md). Er trifft keine neuen Produktentscheidungen. Was nur Du entscheiden kannst, steht am Ende. Gilt für Apple Silicon.

## 1. Zwei Haltepunkte

Laut `PLAN.md` enthält die erste öffentliche Version den MCP-Server, und Phase 5 endet mit dem Release (M4). Die Beta M3 ist noch nicht verschickt: Es gibt keinen Mac-Download und kein Ergebnis der Namensprüfung ([Checkliste](m3/checkliste.md)). Deshalb hat dieser Plan zwei Haltepunkte:

- **Haltepunkt A, erste öffentliche Beta für den Mac** (Pakete 1 bis 8): mit MCP, als Vorabversion, Link nur an Tester.
- **Haltepunkt B, Release 1.0** (Pakete 9 bis 14): das Gate aus `PLAN.md`.

**Warum zwei:** Die Rückmeldungen der Tester sollen ankommen, bevor Installer, Videos und die volle Preset-Bank fertig sind.

## 2. Bestand: was da ist und was fehlt

**fertig** = im Repository belegt. **teilweise** = etwas davon fehlt. **fehlt** = nichts gefunden. Pfade ohne Zweigangabe gelten für `main`.

| Thema | Stand | Beleg und Lücke |
| --- | --- | --- |
| Mac-Paket (ZIP, Lizenztexte, Stückliste, SHA-256) | fertig | `tools/package-mac.sh` prüft Signatur, arm64, Kennungen, Lizenztexte. Laut Checkliste am 25.12. probeweise gebaut, nicht installiert |
| Ad-hoc-Signatur, nicht notarisiert | fertig | ebd.; ob notarisiert wird, ist offen (E1) |
| Installationshinweis Mac | teilweise | `packaging/mac/README.txt`, [installation.md](m3/installation.md) als Entwurf; nie mit dem echten Paket durchgegangen |
| Installer `.pkg`, Deinstallation | fehlt | Nur die Probe mit dem Prototyp (`prototypes/host-test/package-mac.sh`) |
| Windows-Paket (unsigniert) | fertig | Seit 27.12. mit Lizenztexten, Stückliste, `SOURCE.txt`, SHA-256 und Prüfungen (`tools/package_files.py`, PR #217). Auf einem echten Windows-Rechner nicht ausprobiert. Die ZIPs der **veröffentlichten** Vorschauen haben das alles noch nicht (E6) |
| Über-Dialog | gebaut, wartet auf Dich | PR #218 gegen `mcp/ui`: Icon, „Klirrwerk“, Lizenzen, Datenschutz zum KI-Zugriff, Markenhinweis. Bilder: `build/bilder-about/index.html` |
| Lizenzliste | fertig | `THIRD_PARTY_LICENSES.md`, `tools/make_sbom.py`, `tools/tests/test_make_sbom.py` |
| Version an einer Stelle | fertig | `cmake/SqnVersion.cmake` (0.2.0) |
| Release-Ablauf bei Versions-Tag | fehlt | `release-probe.yml` reagiert nur auf `probe-v*` und baut den Prototyp |
| Schutz des Releases | teilweise | Vorhanden: drei Pflicht-Prüfungen auf `main`, Secret-Scanning. Fehlt (`PLAN.md`, Release-Review): Umgebung mit Deiner Freigabe, geschützte Tags, Aktionen auf festem Commit, festes Xcode, Herkunftsnachweis, Aufbewahren der Debug-Symbole |
| Änderungsliste | fertig mit PR #218 | `CHANGELOG.md`, dort mit KI-Zugriff |
| Hilfe im Plugin (de, en) | teilweise | `docs/help/`, `HelpPanel.cpp`, `sqn_help_tests`. Der Knopf „im Browser öffnen“ aus `PLAN.md` fehlt. Dass Du die Seiten gelesen hast, ist nicht belegt |
| Schnellstart (eine Seite, fünf Schritte) | teilweise | `guide/erste-schritte.md` hat weder Voraussetzungen noch Installation |
| Erste-Start-Tour | fehlt | Für Phase 5 entschieden ([PLAN-phase3.md](PLAN-phase3.md), Frage 10). Es gibt nur die Vorlagen-Auswahl beim ersten Öffnen |
| Videos, Demo-Track | fehlt | |
| Fehlerhilfe | fertig | Katalog mit Kennungen, Hilfeseite je Kennung, `sqn_error_catalog_tests`; MCP-Kennungen auf `mcp/ui` |
| Fehler melden | teilweise | „Diagnose speichern“, `.github/ISSUE_TEMPLATE/`, private Sicherheitsmeldung eingeschaltet. `SECURITY.md` nennt noch „Phase 3“ und „keine Netzwerkverbindung“; ein Zeitraum für Sicherheitsupdates steht nirgends (`PLAN.md`, Rechts-Review 6) |
| Plugin-Validierung | fertig für `main` | `auval`, pluginval Stufe 5 (VST3 und AU), VST3-Validator in `build.yml`. Auf dem heutigen MCP-Stand nicht gelaufen (siehe Abschnitt 4) |
| Stabilität | gemessen | 60 Minuten Dauerlauf (41,8 Stunden Ton) ohne Absturz und ohne Speicherleck; 59 mitgelieferte Klänge bei fünf Sampleraten und elf Blockgrößen ohne Fehler (`docs/messwerte-phase5.md` auf `mcp/ui`). Nächtlicher Lauf: PR #222. Offen: zwei Grenzfälle (E10, E11). Der Sanitizer-Job ist keine Pflicht-Prüfung |
| Leistung | gemessen | 139 Klänge, 48 kHz, 128 Samples, 32 Stimmen: Mittel höchstens 15,4 % eines Kerns, Budget 25 %. Nicht in Live oder Logic gemessen |
| Hosts Live und Logic | teilweise | Live automatisch geprüft (25.12.). Handtests Phase 3 nicht gespielt, Logic seit Phase 2 nicht getestet, MCP in keiner DAW |
| Installation auf sauberem Rechner | fehlt | Mit SQN nie ausgeführt, auch kein Lauf in der CI |
| Einsteiger-Test (fünf Personen) | fehlt | Skript als Entwurf ([einsteiger-test.md](m3/einsteiger-test.md)); auch die Testperson aus Phase 2 hat kein Ergebnis geliefert |
| Fehlerklassen A und B | fehlt als Liste | Keine Issues und keine Labels, die eine Klasse tragen. „Keine offenen Fehler“ ist so nicht messbar |
| Preset-Bank | teilweise | 34 Werks-Presets laut `CHANGELOG.md`, Ziel 100 bis zum Release |
| Englische Fassung der Specs | fehlt | `PLAN.md`: spätestens vor dem ersten öffentlichen Release |
| Name und Marke, AU-Codes, Markenrichtlinie | fehlt | Checkliste: nicht geprüft |
| Beratung Anwalt und Steuerberater | nicht belegt | `PLAN.md`: vor M3 empfohlen |
| Webseite, KVR-Eintrag | fehlt | `PLAN.md`, Markt-Review |
| MCP in `main` | fehlt | Drei Entwürfe übereinander (PR #154, #161, #163), 125 Commits vor `main` |
| Abschließende Sicherheitsprüfung MCP, OWASP-Liste | teilweise | Fünfte interne Prüfung am 27.12., drei begrenzte Fehler behoben (PR #216). OWASP-Liste abgearbeitet (`docs/mcp-sicherheits-checkliste.md` auf `mcp/ui`): offen sind eine Schwachstellenprüfung der Fremdteile und ein Lauf mit einem Werkzeug-Scanner. Neuer Code danach braucht vor der Beta noch einen Blick |

## 3. Arbeitspakete in Reihenfolge

Größe: klein, mittel, groß. „Ohne Dich“ heißt: Ich kann es allein fertig bauen und prüfen.

### Haltepunkt A: Beta

**1. MCP abschließen und nach `main`** (mittel)
- **Ziel:** Ein Stand, der den KI-Zugriff enthält. **Warum:** Jede spätere Prüfung muss an dem Code laufen, der ausgeliefert wird.
- **Ohne Dich:** Ein PR von `mcp/ui` gegen `main`, als „bereit“ markiert, damit die macOS-Prüfungen laufen; Texte anpassen, die „kein Netzwerk“ sagen oder MCP als nicht gebaut führen (`SECURITY.md`, `README.md`, `CHANGELOG.md`, beide Paket-`README.txt`, `docs/m3/`); Inspector wiederholen.
- **Braucht Dich:** Ja zum Gate von Phase 4 (E2), erst dann merge ich.
- **Beweis:** Alle CI-Jobs grün, Abschnitt 4 ohne offene Zeile.

**2. Abschließende Sicherheitsprüfung MCP** (mittel)
- **Ziel:** Der Server ist vor dem ersten fremden Nutzer als Ganzes geprüft. **Warum:** Er läuft mit Deinen Rechten in der DAW.
- **Ohne Dich:** Unabhängige Prüfung des Stands aus `main`, vor allem die älteren Revisionen; OWASP-Checkliste Punkt für Punkt in der Spec; längeres Fuzzing.
- **Braucht Dich:** Nur, wenn ein Befund eine Deiner Entscheidungen ändern würde.
- **Beweis:** Kein offener Befund der Klasse A oder B, jeder behobene hat einen Test.

**3. Stabilität und Leistung** (mittel)
- **Ziel:** Gemessene Zahlen statt Vermutungen. **Warum:** Aussetzer und Abstürze sind Klasse A.
- **Ohne Dich:** Dauerlauf mit `sqn_endurance`; CPU-Messung aller Werks-Presets mit 128 Samples gegen das Budget aus `PLAN.md`; Blockgrößen, Sampleraten, Bounce gegen Echtzeit; nächtlicher Lauf für Fuzzing und Messtests.
- **Braucht Dich:** nichts.
- **Beweis:** Messprotokoll im Repository; Dauerlauf ohne Fund.

**4. Hosts** (mittel)
- **Ziel:** Live (VST3, AU) und Logic (AU) mit dem MCP-Stand. **Warum:** Beides ist Pflicht-DAW, und Logic wurde zweimal ausgelassen.
- **Ohne Dich:** Automatischer Live-Lauf, dazu MCP in Live.
- **Braucht Dich:** Logic von Hand (nicht fernsteuerbar); Live-Klickliste aus Phase 3; ein Gespräch mit Deinem KI-Programm, in dem Du einen Vorschlag annimmst.
- **Beweis:** Testprotokoll mit Host-Testliste aus `PLAN.md`.

**5. Über-Dialog und Pflichttexte** (klein)
- **Ziel:** Version, Rechteinhaber „Klirrwerk“, Quellcode, Lizenzen Dritter, Datenschutz, Markenhinweis. **Warum:** `PLAN.md` nennt sie Pflicht.
- **Ohne Dich:** Texte de/en schreiben, Galerie-Bilder, Test.
- **Braucht Dich:** Aussehen und Wortlaut abnehmen.
- **Beweis:** UI-Test; „Kein Netzwerkzugriff“ kommt nirgends mehr vor.

**6. Release-Ablauf, Versionen, Tags** (mittel)
- **Ziel:** Ein Tag erzeugt die Vorabversion. **Warum:** Von Hand geht ein Schritt vergessen.
- **Regeln:** Nummer nur in `cmake/SqnVersion.cmake`, sie geht nie zurück. Tag `vX.Y.Z-beta.N` für Betas, `vX.Y.Z` für Releases, immer auf einem grünen Commit von `main`. Gespeicherte Dateien behalten ihre eigene Formatnummer. Jedes Release hat einen Eintrag in `CHANGELOG.md`.
- **Ohne Dich:** Workflow für `v*`, der `tools/package-mac.sh` aufruft; Aktionen und Xcode festlegen; Prüfsummen, Stückliste, Herkunftsnachweis, Debug-Symbole; Probelauf ohne Veröffentlichung.
- **Braucht Dich:** Freigabe-Umgebung und Tag-Schutz (Einstellungen im Repository), E3.
- **Beweis:** Probelauf liefert dieselben Dateien wie das Skript auf Deinem Mac.

**7. Mac-Paket und Installationshinweis** (klein)
- **Ziel:** Ein Tester kommt allein zum ersten Ton. **Warum:** Ohne Notarisierung blockiert macOS den Download.
- **Ohne Dich:** Paket bauen, Anleitung de/en daran angleichen.
- **Braucht Dich:** Installation aus dem Browser-Download auf einem sauberen Benutzerkonto, samt Update über eine ältere Version und Deinstallation.
- **Beweis:** Protokoll der Installation; kein Schritt fehlt in der Anleitung.

**8. Namen, Meldeweg, Beta veröffentlichen** (klein für mich)
- **Ziel:** Vorabversion bei den Testern. **Warum der Name vorher:** Ein Wechsel nach der Beta bricht Projekte und Links.
- **Ohne Dich:** Recherche vorbereiten, Markenrichtlinie entwerfen, Release-Text, Fehlerklassen als Labels.
- **Braucht Dich:** Bewertung der Ergebnisse (E4), Tester, Freigabe der Veröffentlichung.
- **Beweis:** Release mit ZIP, SHA-256 und Stückliste.

### Haltepunkt B: Release 1.0

**9. Rückmeldungen und Einsteiger-Test** (mittel)
- **Ziel:** Fremde kommen ohne Hilfe zurecht. **Warum:** Du und ich kennen den Synth zu gut.
- **Ohne Dich:** Fehler beheben, je Fehler ein Test; unklare Texte ändern.
- **Braucht Dich:** Fünf Einsteiger finden und beobachten.
- **Beweis:** Jede Aufgabe: vier von fünf allein in fünf Minuten.

**10. Schnellstart, Tour, Videos** (groß)
- **Ziel:** Die erste Minute. **Warum:** `PLAN.md`, Doku-Aufgaben Phase 5.
- **Ohne Dich:** Schnellstart, Tour mit vier bis fünf Schritten, Hilfe im Browser öffnen, Release-Notizen.
- **Braucht Dich:** Texte lesen, Videos und Demo-Track aufnehmen.
- **Beweis:** UI-Test der Tour; `sqn_help_tests`; Einsteiger-Aufgabe nur mit dem Schnellstart.

**11. Preset-Bank auf 100** (groß)
- **Ziel und Warum:** Entschieden; die Bank prägt den ersten Eindruck.
- **Ohne Dich:** Entwürfe bauen und messen, Hörmappen.
- **Braucht Dich:** Jedes Preset hören und abnehmen.
- **Beweis:** `sqn_bank_*`, `sqn_factory_levels`, Referenz-Wiedergaben.

**12. Installer** (mittel)
- **Ziel:** Ein `.pkg` für Plugin und App. **Warum:** Entschieden für Phase 5; das ZIP verlangt Handarbeit.
- **Ohne Dich:** Skript, Intel-Meldung, Deinstallation (fragt nach Benutzerdaten), Installationstest auf frischem Runner mit pluginval und `auval`.
- **Braucht Dich:** Einmal auf einem sauberen Konto installieren.
- **Beweis:** CI-Installationstest grün.

**13. Webseite, KVR, englische Specs** (mittel)
- **Ziel:** Ein Ort für Download, Hörbeispiele, Voraussetzungen, Sicherheitshinweise. **Warum:** Ohne Update-Prüfung erfährt man Neues nur dort.
- **Ohne Dich:** Seite ohne Tracking, Übersetzung der Specs.
- **Braucht Dich:** Domain, Impressum und Datenschutzerklärung, Veröffentlichung.
- **Beweis:** Links geprüft, Seite erreichbar.

**14. Windows** (groß, hängt an E5)
- **Ziel und Warum:** Windows bleibt Zielplattform, ist aber zurückgestellt.
- **Ohne Dich:** Paket, Installer, CI-Tests (heute ohne Host- und Pflicht-UI-Tests), Rechte der Token-Datei.
- **Braucht Dich:** Das Notebook: Ton, Leistung, Live.
- **Beweis:** Installation und Deinstallation auf sauberem Rechner.

**Über Nacht geeignet:** Pakete 1 (ohne Merge), 2, 3 und 6 (ohne Einstellungen).

## 4. Stand Phase 4

Quellen: `PLAN.md`, Abnahmekriterien, und [SPEC-mcp-v0.1.md](SPEC-mcp-v0.1.md), Abschnitt 9 (Ergebnisse 13.12 nur auf `mcp/ui`). Am 27.12. habe ich auf `16bce3e` lokal (Apple Silicon, Release, ohne Sanitizer) `sqn_mcp_tests`, `sqn_mcp_tool_tests`, `sqn_guard_tests`, `sqn_mcp_fuzz_run`, `sqn_mcp_rtsan` und `sqn_mcp_tools_generated` gebaut und ausgeführt: alle sechs bestanden.

| Gate-Kriterium | Stand | Beweis (`core/tests/mcp_tests.cpp`, Zweig `mcp/ui`) |
| --- | --- | --- |
| Offizieller Inspector, Ära `modern` | **auf älterem Stand belegt** | Von Hand am 26.12. auf `3c409e3` (Spec 13.12). Seither: ältere Revisionen und Seiten in `list_presets`. Wiederholen, siehe unten |
| Falsches Token | belegt | `testServer` (401, auch bei `discover`), `testToken` |
| Falscher `Origin` | belegt | `testServer`; der `Origin` wird vor dem Token geprüft |
| Zu große Anfrage | belegt | `testHttpParser` und `testServer` (413 für Körper und Kopfzeilen) |
| Zugriff auf geschlossene Instanz | belegt | `testServer` (`SQN-M005`, auch beim Löschen während des Wartens), `testCloseDuringWork` |
| Zwei Instanzen ohne Vermischung | belegt | `testTwoInstances`, `testTwoProcesses` |

**Offen, außerhalb der fünf Kriterien:**

- **CI:** Der Sanitizer-Job war auf `16bce3e` rot, weil ein Test höchstens 2,5 s wartete. Behoben, auf `eabc472` sind alle Jobs grün.
- **macOS-Produkttests** (`sqn_mcp_plugin_tests`, UI-, Host-Tests, Validatoren): Der letzte Lauf auf `mcp/ui` (24.12., `46b523e`) ist fehlgeschlagen. Seither sind die PRs Entwürfe, und dafür läuft der macOS-Job nicht.
- **Nicht geprüft:** Live und Logic mit KI-Zugriff, Web-Oberfläche des Inspectors. Laut Deiner Rückmeldung verbindet sich LM Studio; ein protokollierter Test mit einem KI-Programm fehlt.

**Inspector wiederholen** (Befehle aus dem Testprogramm und den Optionen von Version 2.20.0 abgeleitet, so von mir nicht ausgeführt):

```sh
cmake -S core -B build-mcp -DCMAKE_BUILD_TYPE=Release
cmake --build build-mcp --target sqn_mcp_tests
build-mcp/sqn_mcp_tests <leerer Ordner> --serve 600 &
cat <Ordner>/serve-ready      # Port, Instanz 1, Instanz 2
cat <Ordner>/mcp/token        # Test-Token, nicht Dein echtes
npx @modelcontextprotocol/inspector@2.20.0 --cli --server-url http://127.0.0.1:<Port>/mcp --transport http \
  --protocol-era modern --header "Authorization: Bearer <Token>" --strict --method tools/list
```

Danach `resources/list`, `resources/read` und je Werkzeug `--method tools/call --tool-name … --tool-args-json …`. Erwartet wird, was Spec 13.12 beschreibt. `<Ordner>/serve-stop` anlegen beendet den Server.

## 5. Gate

**Haltepunkt A (Beta):**

1. Alle fünf Kriterien von Phase 4 auf dem Commit belegt, der getaggt wird.
2. Auf diesem Commit sind alle CI-Jobs grün, auch Sanitizer und Fuzzing, dazu `auval`, pluginval und VST3-Validator.
3. Das Paket aus dem Browser-Download lässt sich auf einem sauberen Benutzerkonto nach Anleitung installieren; Live (VST3, AU), Logic (AU) und die App spielen Ton.
4. Kein offener Fehler der Klasse A.
5. Über-Dialog, `README.md`, `SECURITY.md`, `CHANGELOG.md` und Installationshinweis beschreiben diesen Stand.
6. Namensprüfung ohne Befund oder von Dir bewertet.

**Haltepunkt B (Release, aus `PLAN.md` und den dort verlangten Punkten):**

1. Installation und Deinstallation auf sauberen Rechnern mit macOS und Windows (Windows: siehe E5).
2. Linux-Build läuft in der CI durch.
3. Mac-Build notarisiert (mit Konto) oder ad-hoc signiert mit Installationshinweis.
4. Windows-Build signiert (siehe E5).
5. Keine offenen Fehler der Klasse A oder B.
6. Lizenzliste vollständig.
7. Einsteiger-Test mit fünf Personen bestanden.
8. 100 Presets abgenommen.
9. Host-Testliste in Live und Logic ohne Fehler.

## 6. Deine Entscheidungen

| Nr. | Frage | Empfehlung | Warum |
| --- | --- | --- | --- |
| E1 | Apple-Developer-Konto (laut `PLAN.md` spätestens jetzt fällig; dort 99 US-Dollar im Jahr)? | Beta ohne, vor Release 1.0 kaufen | Tester kommen mit der Anleitung zurecht. Einsteiger scheitern eher an Terminal und Sicherheitseinstellungen |
| E2 | Wann ist Phase 4 geschlossen und MCP darf nach `main`? | Wenn Abschnitt 4 keine offene Zeile hat und Du einen Vorschlag in Live angenommen hast | Logic kann in Paket 4 folgen, der eine echte Durchlauf nicht später |
| E3 | Nummer und Tag der Beta? | Version 0.3.0, Tag `v0.3.0-beta.1` | MCP ist eine große Neuerung. Und `0.2.0-beta.1` würde nach SemVer **vor** die schon veröffentlichte `0.2.0-preview.4` sortiert |
| E4 | Name und Marke recherchieren | **Erledigt:** Du hast der öffentlichen Suche am 26.12.2026 zugestimmt; eine erste Websuche ist gemacht, die Markenregister stehen noch aus | `PLAN.md` verlangt es vor M3 |
| E5 | Windows zum Release 1.0? Das Gate verlangt saubere Windows-Rechner und eine Signatur, Windows ist aber zurückgestellt, und entschieden ist „Beta unsigniert, SignPath nach dem ersten Release“ | 1.0 nur für den Mac, Windows als gekennzeichnete Vorschau; Windows-Teile der Kriterien 1 und 4 gelten ab dem ersten Windows-Release | So wie geschrieben ist das Gate nicht erfüllbar. SignPath setzt laut `PLAN.md` womöglich ein Release voraus |
| E6 | Die vier Windows-Vorschauen ohne Lizenztexte? | Nach Paket 6 durch eine vollständige ersetzen und die alten entfernen | `PLAN.md` verlangt Lizenz und Quellcode-Verweis. Löschen ist nach außen sichtbar, darum Deine Sache |
| E7 | Beratung Anwalt und Steuerberater vor der Beta? | Wie in `PLAN.md`: ja | Dort stehen Fragen, die ich nicht beantworten kann |
| E8 | Meldeweg für Tester? | Nur GitHub, Sicherheitslücken privat wie heute | Entschieden ist „ein Ort für Fragen und Fehler“; ein zweiter Weg heißt doppelte Pflege |
| E9 | Was heißt „gut genug“ und „erfolgreich“ (offen seit Phase 0)? | „Gut genug“ = dieses Gate; für „erfolgreich“ nennst Du eine Zahl, zum Beispiel Tester, die nach einem Monat noch damit arbeiten | Ohne Ziel lässt sich die Beta nicht auswerten |
| E10 | Sehr viele Anschläge im selben Augenblick (32 Töne in einem Block von 64 Samples) können beim teuersten Klang kurz mehr Rechenzeit brauchen, als da ist. Stimmen-Vorrat von 272 auf 64 begrenzen und bei Überlauf die älteste ausblendende Stimme abschneiden? | Ja, vor der Beta | Ändert den Klang nur in diesem Extremfall und passt zur Spec („32 klingende plus bis zu 32 ausblendende“). Ganz weg ist die Spitze damit nicht: Auch der Anschlag selbst kostet Zeit |
| E11 | Das Ende einer losgelassenen Stimme hängt von der Samplerate ab: Eine Vorlage klingt bei 48 kHz leise nach, bei 96 kHz nicht. Angleichen? | Ja, vor der Beta | Bei 48 kHz bleibt alles bitgleich, nur andere Raten ändern sich |
| E12 | Die Stimmengrenze ist etwa doppelt so streng wie nötig. Lockern? | Nach der Beta | Sie schützt zuverlässig; zum Lockern braucht es Messungen auf schwächeren Rechnern |

## 7. Wo `PLAN.md` und der Code auseinanderliegen

- **Linux:** Die Host-Matrix sagt „VST3, gebaut, pluginval in der CI“. `build.yml` baut unter Linux nur den JUCE-freien Kern.
- **Nachtläufe:** angekündigt; PR #222 liefert sie.
- **Reproduzierbare Builds:** Aktionen hängen an Versions-Tags statt an Commits, `macos-latest` statt fester Version.
- **Release bei Versions-Tag:** gibt es nur für die Probe.
- **Hilfe im Browser öffnen:** nicht gebaut.
- **MCP-Revision:** `PLAN.md` nennt nur 2026-07-28; `mcp/ui` bedient seit dem 27.12. auch 2025-11-25 und 2025-06-18 (in der Spec vermerkt).
- **Gate Phase 5 und Windows:** siehe E5.
- **[Checkliste M3](m3/checkliste.md) veraltet:** [tester-leitfaden.md](m3/tester-leitfaden.md) nennt MCP „noch nicht gebaut“; PR #218 zieht das nach.
