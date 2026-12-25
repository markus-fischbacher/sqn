# Checkliste vor M3 (geschlossene Beta): Sine Qua Non – Formel-Synthesizer

Stand: 24.12.2026, geprüft am Stand `main` (e9ef204); Entscheidungen bis 25.12.2026 eingetragen. „Du“ = Eigentümer. Zeilen mit „Agent“ brauchen teils vorher Deine Entscheidung. Nichts an Tester wird ohne Dich verschickt.

## Gates davor

| Was | Wer | Quelle | Stand laut Repository |
| --- | --- | --- | --- |
| Gate Phase 2: Test mit der Testperson, Eintrag in `PLAN.md` | Du, dann Agent | Abnahmekriterien; `PLAN-phase2`, Paket 14 | offen (Aufgaben am 23.12. verschickt) |
| Gate Phase 3: 10 000 Würfe, gleiche Seeds, Tooltip und Referenz je Baustein | Agent | Abnahmekriterien | gebaut und laut `PLAN-phase3` gelaufen; Hörabnahme offen |
| Handtests Phase 3 in Live, dann Logic | Du | `TESTPROTOKOLL-phase3` 3 und 4 | offen, Ergebnisfelder leer |
| Automatische Live-Prüfungen Phase 3 | Agent | ebd. 2 | gelaufen am 24.12., ohne Fehler; 2.1 (Preset-Liste für Skripte) „nicht gelaufen“, dafür zählt Zeile 4.1 |

## Inhalt

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Neue Bausteine und Rausch-Hi-Hat abnehmen | Du | Paket 5 | erledigt am 24.12.: 8 Bausteine und 1 Klang aufgenommen, 2 gestrichen |
| 30 Presets für die Bank, abgenommen | Du (hören), Agent | `PLAN-phase3`, Paket 10 | alle 30 abgenommen (25.12.), für die Beta fehlt nichts; in der festen Bank (`presets/factory/`, eingebettet, Programme 5 bis 34) |
| Glossar und Übersicht „Tasten und Maus“ in der Hilfe | Agent, Du liest | Entscheidung 24.12. | geschrieben de/en; von Dir nicht gelesen |
| „Kein Ton?“-Hilfe | Agent | `PLAN-phase3`, Entscheidung 10 (vor M3) | gebaut (Zahnrad, Pegelanzeige, Statuszeile, Hilfeseite de/en); von Hand in Live nicht belegt |
| Gehörschutz-Hinweis in der Hilfe | Agent | Rechts-Review 6 | gebaut: Hilfeseite „Erste Schritte“ und `README.txt` im Mac-Paket |
| Version und Quellcode-Link auch im Plugin sichtbar | Agent | Dokumentations-Review, „Über-Dialog“ | gebaut: Zahnrad → „Über Sine Qua Non“, in Plugin und App (Version, Commit, Quellcode) |
| Datenschutz- und Lizenzliste im Über-Dialog | Agent | ebd.; Rechts-Review 3 | gebaut: Quellcode, AGPL, Schriften, JUCE, VST3 SDK, Verweis auf `THIRD_PARTY_LICENSES.md`, „kein Netzwerkzugriff“ |
| Hilfeseiten im Plugin | Agent | Entscheidung 5 (Hilfe im Plugin) | gebaut de/en: Anleitungen (Erste Schritte, Oberfläche, Presets, Würfel, Kein Ton?, DAW und weitere), Referenz, Fehlerkatalog, Bausteine, Klänge; dass Du sie gelesen hast, ist nicht belegt |
| „Diagnose speichern“ | Agent | „Fehlerberichte“ | gebaut (Zahnrad, Plugin und App; Hilfeseite de/en; Test auf Namen und Pfade); von Hand in Live, Logic und App nicht belegt; Logdatei später |

## Recht und Name

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Lizenz der Preset-Bank | Du | „Quellcode und GitHub“ | entschieden am 24.12.2026: AGPLv3 wie der Code |
| Beratung Anwalt und Steuerberater (JUCE-Stufe, Haftung, CRA, Arbeitsvertrag, EULA) | Du | Rechts-Review | nicht belegt |
| Name und Marke prüfen (Liste unten) | Du stimmst zu, dann Agent | Rechts-Review 4; „vor M3“ | **nicht geprüft** |
| Markenrichtlinie im Repository | Agent | „Quellcode und GitHub“ | fehlt |
| `THIRD_PARTY_LICENSES.md` auf das ausgelieferte Produkt bringen, Lizenztexte ins Paket | Agent | Rechts-Review 3 | gebaut: Liste nach JUCE 9.0.7, Lizenztexte im Paket unter `licenses/` |
| Stückliste (SBOM) je Release | Agent | Security-Review | fehlt |
| AU-Codes `Klrw`/`Sqn1` auf Belegung prüfen | Du (stimmst zu), Agent | „Kennungen“ | nicht belegt; Kennungen stehen fest in `cmake/SqnIds.cmake` |
| Datenschutz für Testnotizen und Fragebogen | Du, ggf. Anwalt | nicht im Plan | offen |

**Name und Marke: was zu prüfen ist.** Erst nach Deiner Zustimmung, weil die Namen dabei an fremde Dienste gehen.

- Namen: „Sine Qua Non“ (Produkt), „Klirrwerk“ (Firma im Plugin). „SQN“ nur als Kürzel auf Verwechslung.
- Markenregister: DPMA, EUIPO, TMview, USPTO (Klassen für Software und Musikinstrumente; welche genau, klärt die Beratung).
- Domains, Namen in sozialen Netzwerken, Plugin-Datenbanken (zum Beispiel KVR).

## Verteilung

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Skript und Ablauf für das Mac-Paket (bauen, Signatur prüfen, ZIP, Prüfsummen; Installer `.pkg` erst in Phase 5, Entscheidung 24.12.) | Agent | „Skripte statt Workflow-Logik“ | gebaut: `tools/package-mac.sh` (ZIP mit SHA-256, ad-hoc signiert, prüft Signatur, Kennungen und Lizenztexte); ein Paket für Tester ist noch nicht veröffentlicht |
| Versionsnummer an einer Stelle, Tag passend | Du (Nummer), Agent | „Versionen“ | 0.2.0 in `cmake/SqnVersion.cmake`; Vorabversionen `v0.2.0-preview.1` bis `.4` nur für Windows, Tag und Mac-Release für M3 noch nicht |
| Änderungsliste je Release | Agent | ebd. | fehlt |
| Installation aus dem Browser-Download auf einem sauberen Benutzerkonto prüfen | Du oder Agent mit Dir | Release-Probe | mit Prototyp am 19.12. bestanden, mit SQN nicht |
| Installationshinweis de/en | Agent, Du liest | Entscheidung 7 | Entwurf (`installation.md`), dazu `README.txt` im Paket (`packaging/mac/`) |
| Beta als öffentliche Vorabversion, Link nur an Tester, Quellcode je Version | Du (Freigabe) | „Beta-Verteilung“ | offen |
| README und SECURITY auf den Stand bringen | Agent | Grundausstattung | Phase 3, erledigt; README nennt noch keinen Mac-Download |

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
