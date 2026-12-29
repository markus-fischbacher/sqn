# SQN – Plan für Phase 5 „Release“

**Status: FREIGEGEBEN von Maxx am 27.12.2026,** mit seinen Antworten in Abschnitt 6. Stand 27.12.2026 früh, `main` bei `d074226`, MCP-Zweig `mcp/ui` bei `e3eb864`. **Nachgeführt am 29.12.2026** (Abschnitte 2 und 7, neuer Stand unten).

## Stand 29.12.2026

Die Beta `v0.3.0-beta.1` ist seit dem 28.12.2026 als Vorabversion öffentlich (Tag auf `70faed8`, mit MCP, für den Mac ZIP und `.pkg`, dazu die Windows-Vorschau). Aus den Rückmeldungen wird `beta.2`.

| Paket | Stand |
| --- | --- |
| 1 MCP nach `main` | erledigt (#163) |
| 2 Sicherheitsprüfung MCP | erledigt (#225, #227); ein Lauf mit einem Werkzeug-Scanner ist offen |
| 3 Stabilität und Leistung | erledigt (#223, #224); nächtlicher Lauf seit #222 |
| 4 Hosts | Live geprüft, KI-Vorschlag angenommen; Logic und die übersprungenen Live-Zeilen **nicht getestet** |
| 5 Über-Dialog | erledigt (#218) |
| 6 Release-Ablauf | erledigt (#226), Freigabe-Umgebung und Tag-Schutz eingerichtet |
| 7 Mac-Paket | veröffentlicht; Probe-Installation ok (27.12.2026). Ein sauberes Benutzerkonto samt Update und Deinstallation ist nicht belegt |
| 8 Beta veröffentlichen | erledigt (28.12.2026) |
| 9 Rückmeldungen, Einsteiger-Test | offen |
| 10 Schnellstart, Tour, Videos | Schnellstart, Tour und Hilfe im Browser erledigt (#230); Videos und Demo-Track offen |
| 11 Preset-Bank auf 100 | 99 in `main`; 40 Kandidaten warten auf den Hörtest |
| 12 Installer | erledigt (#229, #232) |
| 13 Webseite, englische Specs | Webseite offen. Englisch: Formelsprache 1.0 und 2.0, Patch-Format, Themes, Effekte (#254, #255); Oberfläche, Würfel, MCP, Bausteine und Preset-Verwaltung nur deutsch |
| 14 Windows-Vorschau | veröffentlicht mit der Beta, die vier alten Vorschauen gelöscht |

Vor 1.0 kommt außerdem das Apple-Konto (E1). Entschieden am 28.12.2026: Mehr als 127 Werks-Presets sind erlaubt, die weiteren ohne DAW-Programm nur im Preset-Fenster von SQN (noch nicht gebaut).

Dieser Plan konkretisiert Phase 5 aus [PLAN.md](PLAN.md). Was nur Du entscheiden konntest, steht mit Deinen Antworten in Abschnitt 6. Gilt für Apple Silicon.

## 1. Zwei Haltepunkte

Laut `PLAN.md` enthält die erste öffentliche Version den MCP-Server, und Phase 5 endet mit dem Release (M4). Die Beta M3 ist noch nicht verschickt: Es gibt keinen Mac-Download und kein Ergebnis der Namensprüfung ([Checkliste](m3/checkliste.md)). Deshalb hat dieser Plan zwei Haltepunkte:

- **Haltepunkt A, erste öffentliche Beta für den Mac** (Pakete 1 bis 8): mit MCP, als Vorabversion, Link nur an Tester.
- **Haltepunkt B, Release 1.0** (Pakete 9 bis 14): das Gate aus `PLAN.md`.

**Warum zwei:** Die Rückmeldungen der Tester sollen ankommen, bevor Installer, Videos und die volle Preset-Bank fertig sind.

## 2. Bestand: was da ist und was fehlt

**fertig** = im Repository belegt. **teilweise** = etwas davon fehlt. **fehlt** = nichts gefunden. Pfade ohne Zweigangabe gelten für `main`.

| Thema | Stand | Beleg und Lücke |
| --- | --- | --- |
| Mac-Paket (ZIP, Lizenztexte, Stückliste, SHA-256) | fertig | `tools/package-mac.sh` prüft Signatur, arm64, Kennungen, Lizenztexte. Veröffentlicht mit `v0.3.0-beta.1` (28.12.2026) |
| Ad-hoc-Signatur, nicht notarisiert | fertig | ebd.; notarisiert wird ab Release 1.0 (E1) |
| Installationshinweis Mac | teilweise | `packaging/mac/README.txt`, [installation.md](m3/installation.md). Probe-Installation am 27.12.2026 ok; ob jeder Schritt der Anleitung damit durchgegangen wurde, ist nicht belegt |
| Installer `.pkg`, Deinstallation | teilweise | Seit 27.12.2026 in `main` (PR #229), Installationstest auf einem GitHub-Rechner grün. Liegt schon der Beta bei (Entscheidung Maxx, 27.12.2026). Probe-Installation mit dem Paket aus dem Probelauf: laut Maxx ok (27.12.2026). Browser-Download aus dem Release-Entwurf am 28.12.2026: macOS meldet „Not Opened“, „Dennoch öffnen“ funktioniert (Maxx) |
| Windows-Paket (unsigniert) | fertig | Seit 27.12. mit Lizenztexten, Stückliste, `SOURCE.txt`, SHA-256 und Prüfungen (`tools/package_files.py`, PR #217). Auf einem echten Windows-Rechner nicht ausprobiert. Veröffentlicht mit `v0.3.0-beta.1` (28.12.2026); die vier alten Vorschauen ohne Lizenztexte sind gelöscht (E6) |
| Über-Dialog | fertig | Von Dir abgenommen am 27.12.2026 (PR #218) |
| Lizenzliste | fertig | `THIRD_PARTY_LICENSES.md`, `tools/make_sbom.py`, `tools/tests/test_make_sbom.py` |
| Version an einer Stelle | fertig | `cmake/SqnVersion.cmake` (0.3.0) |
| Release-Ablauf bei Versions-Tag | fertig | `release.yml`; Probelauf ohne Veröffentlichung am 28.12.2026 grün (Lauf 52260592937, Stand 4cc952e; die Kerntests auf dem Mac brauchten mehrere Anläufe, weil GitHub keinen freien Mac-Rechner hatte). Prüfsummen, Version und Signatur der Mac-Pakete geprüft. Mit dem echten Tag `v0.3.0-beta.1` am 28.12.2026 grün (Lauf 52303581901), Freigabe durch Maxx, Entwurf mit zwölf Dateien geprüft |
| Schutz des Releases | fertig | Pflicht-Prüfungen auf `main`, Secret-Scanning, Umgebung `release` mit Deiner Freigabe, Tag-Schutz für `v*` (27.12.). In `release.yml` Aktionen auf festem Commit, festes Xcode, Herkunftsnachweis, Debug-Symbole ([release-ablauf.md](release-ablauf.md)). `build.yml` und `nightly.yml` nutzen Versions-Tags |
| Änderungsliste | fertig | `CHANGELOG.md`, Abschnitt `0.3.0-beta.1` und „Unreleased“ |
| Hilfe im Plugin (de, en) | teilweise | `docs/help/`, `HelpPanel.cpp`, `sqn_help_tests`, „im Browser öffnen“ (#230). Dass Du die Seiten gelesen hast, ist nicht belegt |
| Schnellstart (eine Seite, fünf Schritte) | fertig | `guide/erste-schritte.md` mit Voraussetzungen und Installation (#230) |
| Erste-Start-Tour | fertig | Vier Schritte, im Zahnrad-Menü wiederholbar (#230), Aussehen und Wortlaut von Dir freigegeben (#232) |
| Videos, Demo-Track | fehlt | |
| Fehlerhilfe | fertig | Katalog mit Kennungen, Hilfeseite je Kennung, `sqn_error_catalog_tests`; MCP-Kennungen auf `mcp/ui` |
| Fehler melden | teilweise | „Diagnose speichern“, `.github/ISSUE_TEMPLATE/`, private Sicherheitsmeldung eingeschaltet, `SECURITY.md` auf dem Stand mit MCP. Ein Zeitraum für Sicherheitsupdates steht nirgends (`PLAN.md`, Rechts-Review 6) |
| Plugin-Validierung | fertig | `auval`, pluginval Stufe 5 (VST3 und AU), VST3-Validator in `build.yml`; `release.yml` ruft diese Jobs auf, der Tag-Lauf vom 28.12. war grün |
| Stabilität | gemessen | 60 Minuten Dauerlauf (41,8 Stunden Ton) ohne Absturz und ohne Speicherleck; 59 mitgelieferte Klänge bei fünf Sampleraten und elf Blockgrößen ohne Fehler ([messwerte-phase5.md](messwerte-phase5.md)). Nächtlicher Lauf in `main` (#222), am 28.12. grün. E10 und E11 umgesetzt (#224). Der Sanitizer-Job ist keine Pflicht-Prüfung |
| Leistung | gemessen | 139 Klänge, 48 kHz, 128 Samples, 32 Stimmen: Mittel höchstens 15,4 % eines Kerns, Budget 25 %. Nicht in Live oder Logic gemessen |
| Hosts Live und Logic | teilweise | Live automatisch geprüft, zuletzt am 28.12.2026 mit den Popups im Canvas: VST3 und AU ohne Fehler, auch Set speichern, Live neu starten und wieder öffnen. KI-Vorschlag in Live (AU) angenommen, laut Maxx ok (27.12.2026). Klickliste gespielt (27.12.2026): Live acht Punkte ok, App ok, dazu „Kein Ton?“, Trackpad, Fein einstellen, Hall beim Stopp. **Nicht getestet**, auf Entscheidung von Maxx nicht nachgeholt: Preset-Liste in Lives Geräte-Menü, Latch, Export mit „Program“-Automation und Logic (zuletzt in Phase 2 geprüft) |
| Installation auf sauberem Rechner | teilweise | Der Release-Ablauf testet den Installer auf einem frischen GitHub-Rechner (Installieren, Update, Deinstallieren); Probe-Installation laut Maxx ok (27.12.2026). Ein sauberes Benutzerkonto von Hand ist nicht belegt |
| Einsteiger-Test (fünf Personen) | fehlt | Skript als Entwurf ([einsteiger-test.md](m3/einsteiger-test.md)); auch die Testperson aus Phase 2 hat kein Ergebnis geliefert |
| Fehlerklassen A und B | teilweise | Labels `class A`, `class B`, `class C` angelegt; bisher keine Issues |
| Preset-Bank | fast fertig | 99 Werks-Presets seit 28.12.2026 (PR #251), in der ersten Beta 34; Ziel 100 bis zum Release |
| Englische Fassung der Specs | teilweise | Seit 28.12.2026 in `docs/en/`: Formelsprache 1.0 und 2.0, Patch-Format, Themes, Effekte. Die deutsche Fassung gilt. `PLAN.md`: spätestens vor dem ersten öffentlichen Release |
| Name und Marke, AU-Codes, Markenrichtlinie | entfällt für die Beta | Entscheidung Maxx, 27.12.2026: Er will keine Namen sichern, die Registersuche ist derzeit nicht nötig. Die Websuche ist gemacht. AU-Codes `Klrw`/`Sqn1` bleiben fest |
| Beratung Anwalt und Steuerberater | entfällt | Entscheidung E7 |
| Webseite, KVR-Eintrag | fehlt | `PLAN.md`, Markt-Review |
| MCP in `main` | fertig | Seit 27.12.2026, PR #163, alle CI-Jobs samt macOS grün; in der Beta enthalten |
| Abschließende Sicherheitsprüfung MCP, OWASP-Liste | teilweise | Fünfte interne Prüfung am 27.12., drei begrenzte Fehler behoben (PR #216), Abschluss am 27.12. (PR #227): Inspector und Fremdteile geprüft. OWASP-Liste in `docs/mcp-sicherheits-checkliste.md`: offen ist ein Lauf mit einem Werkzeug-Scanner |

## 3. Arbeitspakete in Reihenfolge

Größe: klein, mittel, groß. „Ohne Dich“ heißt: Ich kann es allein fertig bauen und prüfen.

### Haltepunkt A: Beta

**1. MCP abschließen und nach `main`** (mittel)
- **Ziel:** Ein Stand, der den KI-Zugriff enthält. **Warum:** Jede spätere Prüfung muss an dem Code laufen, der ausgeliefert wird.
- **Ohne Dich:** Ein PR von `mcp/ui` gegen `main`, als „bereit“ markiert, damit die macOS-Prüfungen laufen; Texte anpassen, die „kein Netzwerk“ sagen oder MCP als nicht gebaut führen (`SECURITY.md`, `README.md`, `CHANGELOG.md`, beide Paket-`README.txt`, `docs/m3/`); Inspector wiederholen.
- **Braucht Dich:** nichts mehr, Dein Ja ist da (E2, „jetzt gleich“).
- **Beweis:** Alle CI-Jobs grün. Die offenen Zeilen aus Abschnitt 4 (Inspector, Live) gelten weiter und müssen vor der Beta belegt sein (Gate A). Logic und die übersprungenen Live-Zeilen entfallen für die Beta (Entscheidung Maxx, 27.12.2026).

**2. Abschließende Sicherheitsprüfung MCP** (mittel)
- **Ziel:** Der Server ist vor dem ersten fremden Nutzer als Ganzes geprüft. **Warum:** Er läuft mit Deinen Rechten in der DAW.
- **Ohne Dich:** Unabhängige Prüfung des Stands aus `main`, vor allem die älteren Revisionen; OWASP-Checkliste Punkt für Punkt in der Spec; längeres Fuzzing.
- **Braucht Dich:** Nur, wenn ein Befund eine Deiner Entscheidungen ändern würde.
- **Beweis:** Kein offener Befund der Klasse A oder B, jeder behobene hat einen Test.

**3. Stabilität und Leistung** (mittel)
- **Ziel:** Gemessene Zahlen statt Vermutungen. **Warum:** Aussetzer und Abstürze sind Klasse A.
- **Ohne Dich:** Dauerlauf mit `sqn_endurance`; CPU-Messung aller Werks-Presets mit 128 Samples gegen das Budget aus `PLAN.md`; Blockgrößen, Sampleraten, Bounce gegen Echtzeit; nächtlicher Lauf für Fuzzing und Messtests; Stimmen-Vorrat auf 64 begrenzen (E10); Ausklang bei allen Sampleraten angleichen (E11).
- **Braucht Dich:** nichts. Hörst Du bei E11 einen Unterschied, entscheidest Du.
- **Beweis:** Messprotokoll im Repository; Dauerlauf ohne Fund; Ausgabe bei 48 kHz für E11 bitgleich.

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
- **Braucht Dich:** Freigabe-Umgebung und Tag-Schutz (Einstellungen im Repository).
- **Beweis:** Probelauf liefert dieselben Dateien wie das Skript auf Deinem Mac.

**7. Mac-Paket und Installationshinweis** (klein)
- **Ziel:** Ein Tester kommt allein zum ersten Ton. **Warum:** Ohne Notarisierung blockiert macOS den Download.
- **Ohne Dich:** Paket bauen, Anleitung de/en daran angleichen.
- **Braucht Dich:** Installation aus dem Browser-Download auf einem sauberen Benutzerkonto, samt Update über eine ältere Version und Deinstallation.
- **Beweis:** Protokoll der Installation; kein Schritt fehlt in der Anleitung.

**8. Namen, Meldeweg, Beta veröffentlichen** (klein für mich)
- **Ziel:** Vorabversion bei den Testern. **Warum der Name vorher:** Ein Wechsel nach der Beta bricht Projekte und Links.
- **Ohne Dich:** Release-Text, Fehlerklassen als Labels.
- **Braucht Dich:** Tester, Freigabe der Veröffentlichung.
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
- **Stand 28.12.2026:** 99 Werks-Presets in `main`, alle von Maxx nach Gehör abgenommen.

**12. Installer** (mittel)
- **Ziel:** Ein `.pkg` für Plugin und App. **Warum:** Entschieden für Phase 5; das ZIP verlangt Handarbeit.
- **Ohne Dich:** Skript, Intel-Meldung, Deinstallation (fragt nach Benutzerdaten), Installationstest auf frischem Runner mit pluginval und `auval`.
- **Braucht Dich:** Einmal auf einem sauberen Konto installieren (Probe-Installation am 27.12.2026: ok). Vor der Veröffentlichung einmal mit dem Browser aus dem Release-Entwurf laden und öffnen.
- **Beweis:** CI-Installationstest grün.

**13. Webseite, KVR, englische Specs** (mittel)
- **Ziel:** Ein Ort für Download, Hörbeispiele, Voraussetzungen, Sicherheitshinweise. **Warum:** Ohne Update-Prüfung erfährt man Neues nur dort.
- **Ohne Dich:** Seite ohne Tracking, Übersetzung der Specs.
- **Braucht Dich:** Domain, Impressum und Datenschutzerklärung, Veröffentlichung.
- **Beweis:** Links geprüft, Seite erreichbar.

**14. Windows-Vorschau** (mittel, E5)
- **Ziel und Warum:** Windows bleibt Zielplattform, gehört aber nicht zu 1.0. Es gibt eine gekennzeichnete Vorschau.
- **Ohne Dich:** Vollständiges Vorschau-Paket veröffentlichen, danach die vier alten Vorschauen entfernen (E6).
- **Braucht Dich:** Freigabe der Veröffentlichung.
- **Beweis:** Paketprüfung (`tools/package_files.py`) grün. Installer, Signatur, Token-Rechte und Tests auf dem Notebook kommen mit dem ersten Windows-Release.

**Über Nacht geeignet:** Pakete 1 (ohne Merge), 2, 3 und 6 (ohne Einstellungen).

## 4. Stand Phase 4

*Stand vom 27.12.2026 vor der Beta, inzwischen überholt: Inspector wiederholt (`SPEC-mcp-v0.1.md`, 13.17), Vorschlag in Live angenommen, Phase 4 abgeschlossen (siehe „Stand 29.12.2026“).*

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
- **macOS-Produkttests** (`sqn_mcp_plugin_tests`, UI-, Host-Tests, Validatoren): am 27.12. auf dem Stand von PR #163 grün.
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
3. Das Paket aus dem Browser-Download lässt sich auf einem sauberen Benutzerkonto nach Anleitung installieren; Live (VST3, AU) und die App spielen Ton. Logic wird für die Beta nicht von Hand geprüft (Entscheidung Maxx, 27.12.2026); die Hinweise für die Tester sagen das.
4. Kein offener Fehler der Klasse A.
5. Über-Dialog, `README.md`, `SECURITY.md`, `CHANGELOG.md` und Installationshinweis beschreiben diesen Stand.
6. Entfällt (Markenregister, Entscheidung 27.12.2026).

**Haltepunkt B (Release, aus `PLAN.md` und den dort verlangten Punkten):**

1. Installation und Deinstallation auf einem sauberen Rechner mit macOS.
2. Linux-Build läuft in der CI durch.
3. Mac-Build signiert und notarisiert (E1: Konto vor 1.0).
4. Windows ist als Vorschau gekennzeichnet; Signatur und saubere Rechner gelten ab dem ersten Windows-Release (E5).
5. Keine offenen Fehler der Klasse A oder B.
6. Lizenzliste vollständig.
7. Einsteiger-Test mit fünf Personen bestanden.
8. 100 Presets abgenommen.
9. Host-Testliste in Live und Logic ohne Fehler.

## 6. Deine Entscheidungen (27.12.2026)

| Nr. | Frage | Entscheidung |
| --- | --- | --- |
| E1 | Apple-Entwicklerkonto | Die Beta ohne Konto, vor Release 1.0 kaufen |
| E2 | Wann kommt MCP nach `main`? | Jetzt gleich. Abweichend von der Empfehlung vor dem Durchlauf in Live; der bleibt Bedingung für die Beta (Gate A) |
| E3 | Nummer und Tag der Beta | Version 0.3.0, Tag `v0.3.0-beta.1` |
| E4 | Abkürzung SQN („SQN Electronics“ gibt es schon) | Nach außen immer „Sine Qua Non“, SQN nur als Abkürzung. Markenregister: zuerst „vor der Beta prüfen“, am 27.12.2026 nachmittags aufgehoben, keine Namen sichern |
| E5 | Windows zum Release 1.0 | 1.0 nur für den Mac, Windows als gekennzeichnete Vorschau |
| E6 | Vier Windows-Vorschauen ohne Lizenztexte | Nach Paket 6 durch eine vollständige ersetzen, dann die alten entfernen. **Erledigt am 28.12.2026**, die Versions-Tags bleiben |
| E7 | Beratung durch Anwalt und Steuerberater vor der Beta | Keine Beratung. Die Fragen dazu in `PLAN.md` bleiben damit unbeantwortet |
| E8 | Meldeweg für Tester | Nur GitHub, Sicherheitslücken nicht öffentlich |
| E9 | „Gut genug“ und „erfolgreich“ | „Gut genug“ ist das Gate dieses Plans. Für „erfolgreich“ gibt es keine Zahl |
| E10 | Stimmen-Vorrat von 272 auf 64 begrenzen, bei Überlauf verstummt die älteste ausklingende | Ja, vor der Beta |
| E11 | Ausklang bei allen Sampleraten angleichen | Ja, vor der Beta; bei 48 kHz bleibt alles bitgleich |
| E12 | Stimmengrenze lockern | Erst nach der Beta. **Umgesetzt am 28.12.2026:** kleinere Gewichte für die seit dem 24.12. schnelleren Funktionen, Budget unverändert; kein Klang bekommt weniger Stimmen (`messwerte-phase5.md`, 1a) |
| E13 | Schalter „Nur Grundwerkzeuge“ im KI-Zugriff (nachgetragen am 27.12.2026) | Nach der Beta. Statt 26 Werkzeugen bietet SQN nur zehn an: `list_instances`, `get_patch`, `set_formula`, `set_knob`, `set_macro`, `undo`, `list_presets`, `load_preset`, `save_preset`, `get_reference`. Warum: Lokale Modelle antworten damit etwa dreimal so schnell und lösen mehr Aufgaben (`SPEC-mcp-v0.1.md`, 13.15). **Umgesetzt am 28.12.2026,** Aussehen von Maxx freigegeben (13.18) |

## 7. Wo `PLAN.md` und der Code auseinanderliegen

- **Linux:** Die Host-Matrix sagt „VST3, gebaut, pluginval in der CI“. `build.yml` baut unter Linux nur den JUCE-freien Kern.
- **Nachtläufe:** erledigt (PR #222).
- **Reproduzierbare Builds:** in `release.yml` erledigt; `build.yml` und `nightly.yml` hängen an Versions-Tags statt an Commits, `build.yml` nutzt `macos-latest`.
- **Release bei Versions-Tag:** erledigt (`release.yml`, PR #226).
- **Hilfe im Browser öffnen:** erledigt (PR #230).
- **MCP-Revision:** `PLAN.md` nennt nur 2026-07-28; der Server bedient seit dem 27.12. auch 2025-11-25 und 2025-06-18 (in der Spec vermerkt).
- **[Tester-Leitfaden](m3/tester-leitfaden.md):** nannte MCP „noch nicht gebaut“; mit PR #218 nachgezogen.
