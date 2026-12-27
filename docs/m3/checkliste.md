# Checkliste vor M3 (geschlossene Beta): Sine Qua Non – Formel-Synthesizer

Stand: 25.12.2026, geprüft am Stand `main` (a50fd35). „Du“ = Eigentümer. Zeilen mit „Agent“ brauchen teils vorher Deine Entscheidung. Nichts an Tester wird ohne Dich verschickt.

## Gates davor

| Was | Wer | Quelle | Stand laut Repository |
| --- | --- | --- | --- |
| Gate Phase 2: Test mit der Testperson, Eintrag in `PLAN.md` | Du, dann Agent | Abnahmekriterien; `PLAN-phase2`, Paket 14 | Gate geschlossen (Maxx, 25.12.2026) ohne Ergebnis der Testperson; es wird nachgetragen |
| Gate Phase 3: 10 000 Würfe, gleiche Seeds, Tooltip und Referenz je Baustein | Agent | Abnahmekriterien | geschlossen (Maxx, 25.12.2026) |
| Handtests Phase 3 in Live, dann Logic | Du | `TESTPROTOKOLL-phase3` 3 und 4 | nicht durchgespielt, Logic zurückgestellt (Maxx, 25.12.2026), vor dem Release nachholen; Klickliste (17 Zeilen, etwa 45 Minuten) liegt lokal unter `build/handtests/index.html`, nicht im Repository |
| Automatische Live-Prüfungen Phase 3 | Agent | ebd. 2 | gelaufen am 24.12., ohne Fehler, und laut PR #181 am 25.12. mit der neuen Preset-Bank; 2.1 (Preset-Liste in Lives eigenem Menü) bleibt Handprüfung |

## Inhalt

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Neue Bausteine und Rausch-Hi-Hat abnehmen | Du | Paket 5 | erledigt am 24.12.: 8 Bausteine und 1 Klang aufgenommen, 2 gestrichen |
| 30 Presets für die Bank, abgenommen | Du (hören), Agent | `PLAN-phase3`, Paket 10 | erledigt: alle 30 abgenommen und am 25.12. in die feste Bank übernommen (`presets/factory/`, Programme 5 bis 34) |
| Glossar und Übersicht „Tasten und Maus“ in der Hilfe | Agent, Du liest | Entscheidung 24.12. | geschrieben de/en; von Dir nicht gelesen |
| „Kein Ton?“-Hilfe | Agent | `PLAN-phase3`, Entscheidung 10 (vor M3) | gebaut (Zahnrad, Pegelanzeige, Statuszeile, Hilfeseite de/en); von Hand in Live nicht belegt (Klickliste) |
| Gehörschutz-Hinweis in der Hilfe | Agent | Rechts-Review 6 | gebaut: Hilfeseite „Erste Schritte“ und `README.txt` im Mac-Paket |
| Version und Quellcode-Link auch im Plugin sichtbar | Agent | Dokumentations-Review, „Über-Dialog“ | gebaut: Zahnrad → „Über Sine Qua Non“, in Plugin und App (Version, Commit, Quellcode) |
| Datenschutz- und Lizenzliste im Über-Dialog | Agent | ebd.; Rechts-Review 3 | gebaut (27.12.): Icon, Version, Klirrwerk, Quellcode, AGPL, Lizenzen Dritter mit Verweis auf `THIRD_PARTY_LICENSES.md`, Datenschutzsatz zum KI-Zugriff, Markenhinweise VST und Audio Units; Aussehen und Wortlaut von Dir noch nicht abgenommen |
| Hilfeseiten im Plugin | Agent | Entscheidung 5 (Hilfe im Plugin) | gebaut de/en: Anleitungen (Erste Schritte, Oberfläche, Presets, Würfel, Kein Ton?, DAW und weitere), Referenz, Fehlerkatalog, Bausteine, Klänge; dass Du sie gelesen hast, ist nicht belegt |
| „Diagnose speichern“ | Agent | „Fehlerberichte“ | gebaut, am 25.12. auf `main` (PR #178; Zahnrad, Plugin und App; Hilfeseite de/en; Test auf Namen und Pfade); von Hand in Live, Logic und App nicht belegt (Klickliste); Logdatei später |
| Hörentscheidungen vom 24.12.: Wellen, Resonanz am Macro, Beginn der Schwingung | Agent | Entscheidungen 24.12. | am 25.12. auf `main` (PR #174, #176, #179); Fehler beim „wechselnd“-Start behoben (PR #182) |
| Feste Leiste, Master-Schieber, Fein-Einstellen mit Umschalt, eine Geste = ein Rückgängig-Schritt | Agent | Entscheidungen 24./25.12. | am 25.12. auf `main` (PR #180) |
| Würfel: neuer Arp, Stab, FX | Agent | `PLAN-phase3`, Frage 2 | am 25.12. auf `main` (PR #165) |

## Recht und Name

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Lizenz der Preset-Bank | Du | „Quellcode und GitHub“ | entschieden am 24.12.2026: AGPLv3 wie der Code |
| Beratung Anwalt und Steuerberater (JUCE-Stufe, Haftung, CRA, EULA) | Du | Rechts-Review | nicht belegt |
| Name und Marke prüfen (Liste unten) | Du stimmst zu, dann Agent | Rechts-Review 4; „vor M3“ | **nicht geprüft** |
| Markenrichtlinie im Repository | Agent, Du und Anwalt prüfen | „Quellcode und GitHub“ | Entwurf liegt bei Dir (nicht im Repository); kommt erst nach Prüfung und Namenssuche hinein |
| `THIRD_PARTY_LICENSES.md` auf das ausgelieferte Produkt bringen, Lizenztexte ins Paket | Agent | Rechts-Review 3 | gebaut: Liste nach JUCE 9.0.7, Lizenztexte im Paket unter `licenses/` |
| Stückliste (SBOM) je Release | Agent | Security-Review | gebaut: `tools/make_sbom.py` (SPDX 2.3), liegt im Paket und neben dem ZIP; Test `sqn_sbom_tests` gegen `THIRD_PARTY_LICENSES.md` und die festen Versionen; mit keinem fremden SPDX-Prüfer geprüft |
| AU-Codes `Klrw`/`Sqn1` auf Belegung prüfen | Du (stimmst zu), Agent | „Kennungen“ | nicht belegt; Kennungen stehen fest in `cmake/SqnIds.cmake` |
| Datenschutz für Testnotizen und Fragebogen | Du, ggf. Anwalt | nicht im Plan | offen |

**Name und Marke: was zu prüfen ist.** Erst nach Deiner Zustimmung, weil die Namen dabei an fremde Dienste gehen.

- Namen: „Sine Qua Non“ (Produkt), „Klirrwerk“ (Firma im Plugin). „SQN“ nur als Kürzel auf Verwechslung.
- Markenregister: DPMA, EUIPO, TMview, USPTO (Klassen für Software und Musikinstrumente; welche genau, klärt die Beratung).
- Domains, Namen in sozialen Netzwerken, Plugin-Datenbanken (zum Beispiel KVR).

## Verteilung

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Skript und Ablauf für das Mac-Paket (bauen, Signatur prüfen, ZIP, Prüfsummen; Installer `.pkg` erst in Phase 5, Entscheidung 24.12.) | Agent | „Skripte statt Workflow-Logik“ | gebaut: `tools/package-mac.sh` (ZIP mit SHA-256, ad-hoc signiert, prüft Signatur, Kennungen, Lizenztexte, Stückliste); Probepaket am 25.12. gebaut und geprüft, nicht installiert; ein Paket für Tester ist noch nicht veröffentlicht |
| Windows-Paket (kein Teil der Mac-Beta) | Agent | `PLAN.md`, „AGPL-Pflichten“ | gebaut: `tools/package_files.py` im Job „Product Windows x64 MSVC“ (ZIP mit Lizenztexten, `SOURCE.txt`, Stückliste, SHA-256); zum Weitergeben nur das Artefakt eines Laufs von Hand auf `main`; auf einem Windows-Rechner nicht geprüft |
| Versionsnummer an einer Stelle, Tag passend | Du (Nummer), Agent | „Versionen“ | 0.2.0 in `cmake/SqnVersion.cmake`; Vorabversionen `v0.2.0-preview.1` bis `.4` nur für Windows, Tag und Mac-Release für M3 noch nicht |
| Änderungsliste je Release | Agent, Du liest | ebd. | angelegt: `CHANGELOG.md` mit „Unreleased“ für die Beta, liegt auch im Paket |
| Installation aus dem Browser-Download auf einem sauberen Benutzerkonto prüfen | Du oder Agent mit Dir | Release-Probe | mit Prototyp am 19.12. bestanden, mit SQN nicht |
| Installationshinweis de/en | Agent, Du liest | Entscheidung 7 | Entwurf (`installation.md`), dazu `README.txt` im Paket (`packaging/mac/`) |
| Beta als öffentliche Vorabversion, Link nur an Tester, Quellcode je Version | Du (Freigabe) | „Beta-Verteilung“ | offen |
| README und SECURITY auf den Stand bringen | Agent | Grundausstattung | Phase 3, erledigt; README nennt noch keinen Mac-Download |

### Schritte je Release

1. In `CHANGELOG.md` die Änderungen seit dem letzten Release nachtragen (für Menschen, die spielen, keine Commit-Texte), „Unreleased“ in Version und Datum umbenennen und darüber einen leeren Abschnitt „Unreleased“ anlegen.
2. Version in `cmake/SqnVersion.cmake` prüfen (geht nie zurück). `main` ist grün und ohne offene Änderungen.
3. `tools/package-mac.sh`: baut ZIP, SHA-256 und Stückliste (`.spdx.json`). Bricht es wegen Lizenzliste oder Stückliste ab, erst `THIRD_PARTY_LICENSES.md` in Ordnung bringen.
4. Das ZIP aus einem Browser-Download auf einem sauberen Benutzerkonto nach `installation.md` installieren.
5. Erst nach Deiner Freigabe: Tag auf genau diesen Commit, Vorabversion mit ZIP, SHA-256 und Stückliste.

## Tester

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| 15 bis 30 Tester gewinnen (Vorschlag), mit Live und Logic | Du | „Beta-Tester“ | nicht belegt |
| Einsteiger finden, mindestens 2 in der Beta (5 vor Release) | Du | „Abnahme durch echte Einsteiger“ | nicht belegt |
| Testleitfaden und Fragebogen | Agent, Du liest | ebd. | Entwurf (`tester-leitfaden.md`) |
| Skript Einsteiger-Test | Agent, Du liest | ebd. | Entwurf (`einsteiger-test.md`) |
| Nicht-öffentlicher Meldeweg oder nur GitHub | Du | nicht im Plan | offen |
| Hinweis „nichts Privates“ in der Issue-Vorlage | Agent | „Fehlerberichte“ | gebaut (`bug_report.yml`) |

Nicht Teil von M3: Preis („Bis M3 gibt es keinen Preis“), Windows-Signierung, Apple-Developer-Konto (spätestens vor Phase 5).
