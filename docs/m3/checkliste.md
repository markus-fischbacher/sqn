# Checkliste vor M3 (geschlossene Beta): Sine Qua Non – Formel-Synthesizer

Stand: 24.12.2026, geprüft am Stand `main` (a2dc5e4). „Du“ = Eigentümer. Zeilen mit „Agent“ brauchen teils vorher Deine Entscheidung. Nichts an Tester wird ohne Dich verschickt.

## Gates davor

| Was | Wer | Quelle | Stand laut Repository |
| --- | --- | --- | --- |
| Gate Phase 2: Test mit der Testperson, Eintrag in `PLAN.md` | Du, dann Agent | Abnahmekriterien; `PLAN-phase2`, Paket 14 | offen (Aufgaben am 23.12. verschickt) |
| Gate Phase 3: 10 000 Würfe, gleiche Seeds, Tooltip und Referenz je Baustein | Agent | Abnahmekriterien | gebaut und laut `PLAN-phase3` gelaufen; Hörabnahme offen |
| Handtests Phase 3 in Live, dann Logic | Du | `TESTPROTOKOLL-phase3` 3 und 4 | offen, Ergebnisfelder leer |
| Automatische Live-Prüfungen Phase 3 | Agent | ebd. 2 | gebaut, noch nicht in Live gelaufen |

## Inhalt

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| 30 Presets für die Bank, abgenommen | Du (hören), Agent | `PLAN-phase3`, Paket 10 | 0 abgenommen; 10 Entwürfe in PR #151, nicht in `main`; 5 Werks-Presets in `main` |
| Neue Bausteine und Rausch-Hi-Hat abnehmen | Du | Paket 5 | 10 Bausteine und 1 Klang in `draft/` |
| „Kein Ton?“-Hilfe | Agent | `PLAN-phase3`, Entscheidung 10 (vor M3) | **nicht gebaut** (nur MIDI-Lampe in der App) |
| Gehörschutz-Hinweis in der Hilfe | Agent | Rechts-Review 6 | nicht gefunden |
| Version und Quellcode-Link auch im Plugin sichtbar | Agent | Dokumentations-Review, „Über-Dialog“ | „Über“ nur in der App |
| Datenschutz- und Lizenzliste im Über-Dialog | Agent | ebd.; Rechts-Review 3 | teilweise (Quellcode, AGPL, Schriften); JUCE und VST3 nicht genannt |
| „Diagnose speichern“ | Du (Phase wählen), Agent | „Fehlerberichte“ | nicht gebaut, keiner Phase vor M3 sicher zugeordnet |

## Recht und Name

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| Lizenz der Preset-Bank | Du | „Quellcode und GitHub“ | entschieden am 24.12.2026: AGPLv3 wie der Code |
| Beratung Anwalt und Steuerberater (JUCE-Stufe, Haftung, CRA, Arbeitsvertrag, EULA) | Du | Rechts-Review | nicht belegt |
| Name und Marke prüfen (Liste unten) | Du stimmst zu, dann Agent | Rechts-Review 4; „vor M3“ | **nicht geprüft** |
| Markenrichtlinie im Repository | Agent | „Quellcode und GitHub“ | fehlt |
| `THIRD_PARTY_LICENSES.md` auf das ausgelieferte Produkt bringen, Lizenztexte ins Paket | Agent | Rechts-Review 3 | veraltet (JUCE nur beim Prototyp genannt) |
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
| Skript und Ablauf für das Mac-Paket (bauen, Signatur prüfen, ZIP oder `.pkg`, Prüfsummen) | Agent | „Skripte statt Workflow-Logik“ | nur für den Testprototyp; Vorabversionen bisher nur Windows |
| Versionsnummer an einer Stelle, Tag passend | Du (Nummer), Agent | „Versionen“ | 0.2.0 steht in `cmake/SqnVersion.cmake`; Tag und Release noch nicht |
| Änderungsliste je Release | Agent | ebd. | fehlt |
| Installation aus dem Browser-Download auf einem sauberen Benutzerkonto prüfen | Du oder Agent mit Dir | Release-Probe | mit Prototyp am 19.12. bestanden, mit SQN nicht |
| Installationshinweis de/en | Agent, Du liest | Entscheidung 7 | Entwurf (`installation.md`) |
| Beta als öffentliche Vorabversion, Link nur an Tester, Quellcode je Version | Du (Freigabe) | „Beta-Verteilung“ | offen |
| README und SECURITY auf den Stand bringen | Agent | Grundausstattung | veraltet („Phase 1, kein Release“) |

## Tester

| Was | Wer | Quelle | Stand |
| --- | --- | --- | --- |
| 15 bis 30 Tester gewinnen (Vorschlag), mit Live und Logic | Du | „Beta-Tester“ | nicht belegt |
| Einsteiger finden, mindestens 2 in der Beta (5 vor Release) | Du | „Abnahme durch echte Einsteiger“ | nicht belegt |
| Testleitfaden und Fragebogen | Agent, Du liest | ebd. | Entwurf (`tester-leitfaden.md`) |
| Skript Einsteiger-Test | Agent, Du liest | ebd. | Entwurf (`einsteiger-test.md`) |
| Nicht-öffentlicher Meldeweg oder nur GitHub | Du | nicht im Plan | offen |
| Hinweis „nichts Privates“ in der Issue-Vorlage | Agent | „Fehlerberichte“ | fehlt |

Nicht Teil von M3: Preis („Bis M3 gibt es keinen Preis“), Windows-Signierung, Apple-Developer-Konto (spätestens vor Phase 5).
