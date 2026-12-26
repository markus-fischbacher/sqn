# SQN – Handzeilen und Automatik

26.12.2026. Alle Zeilen aus den Testprotokollen (Phase 1 bis 3), die noch kein automatischer Test trägt (keine `SQN_COVERS`-Kennung, oder „nicht gelaufen“), dazu die Klickliste vom 25.12.2026 (`build/handtests/index.html`, liegt nur lokal). Die Protokolle selbst sind unverändert: Ein automatischer Test macht eine Handzeile nicht zu „ok“, darum haben die neuen Tests auch keine Zeilen-Kennung.

- **abgedeckt:** Ein Test prüft, was die Zeile verlangt. Von Hand ist nichts Wesentliches übrig.
- **ohne Host machbar:** lässt sich ohne DAW automatisieren, ist aber noch nicht gebaut.
- **braucht Live:** Übrig ist, was nur Ableton Live zeigt. Was schon geprüft ist, steht dabei.
- **braucht Mensch:** Ohren, Augen, Gefühl, echte Hardware oder Logic (nicht fernsteuerbar).

| Gruppe | Zeilen | davon eigene (ohne Doppel aus der Klickliste) |
| --- | --- | --- |
| abgedeckt | 14 | 14 |
| ohne Host machbar | 0 | 0 |
| braucht Live | 24 | 20 |
| braucht Mensch | 34 | 28 |
| **zusammen** | **72** | **62** |

**Zu „braucht Live“ (26.12.2026):** Alle diese Zeilen sind darauf durchgesehen, ob `sqn_host_tests` (die gebauten Plugins, geladen ohne DAW) den Rest prüfen kann. Keine kommt dazu: Was sich so prüfen lässt (Zustand, Schwanzlänge des Halls, „Program“, „Slot n On“), läuft dort oder in den genannten Tests schon. Offen ist jeweils das Verhalten von Live selbst (Tasten, Dialoge, Aufnahme, Ziehen, Fenster, Neustart, was beim Stopp ankommt), und das kann ein eigener Test-Host nicht nachstellen.

| Zeile | Kurz | Stand | Grund |
| --- | --- | --- | --- |
| P1 1.1 | Scan ohne Meldungsfenster | braucht Live | Meldungen beim Scan zeigt nur Live selbst; `run.py` findet und lädt VST3 und AU. |
| P1 1.2 | VST3 auf Spur, Titel und Preset „Init“ | braucht Live | Kopfzeile und „Init“ prüft jetzt `headerAndClipLampTests` (neu); offen ist nur das Ziehen auf die Spur. |
| P1 1.3 | Sofort Ton ohne Knacken | abgedeckt | `sqn_host_tests` (Ton in den ersten 10 ms, VST3 und AU), `sqn_factory_clicks` (neu). |
| P1 1.5 | Schließen und Öffnen, Zustand bleibt | abgedeckt | `editorOpenTests` (Fenster zu und auf bei gehaltener Note, Ausgabe bitgleich), `windowTests` (Größe). |
| P1 2.1 | Preset Init | abgedeckt | wie 1.3. |
| P1 2.2 | Kick ohne Knacken am Ende | abgedeckt | `sqn_factory_clicks` (neu) (Notenende), Referenz-Wiedergabe in `sqn_measure_tests`. |
| P1 2.3 | Bass, kein Knacken beim Wiederholen | abgedeckt | `sqn_factory_clicks` (neu) (Wiederanschlag), Referenz-Wiedergabe. |
| P1 2.4 | Arp: 7 von 16 Schritten in C-Moll | abgedeckt | `sqn_measure_tests` `testArpPattern`. |
| P1 2.5 | Pad: langsame Attacke, kein Knacken beim Wechsel | abgedeckt | `sqn_factory_clicks` (neu), Referenz-Wiedergabe. Ob es breit klingt, ist beurteilt. |
| P1 2.6 | Pegel je Preset | abgedeckt | `sqn_factory_levels` (−18 LUFS). |
| P1 2.7 | Lautheit (Entscheidung) | abgedeckt | Entschieden; `sqn_factory_levels` hält die Entscheidung. |
| P1 2.8 | Akkord nie über 0 dBFS | abgedeckt | `sqn_host_tests` (6 Töne, Velocity 127, jedes Preset). |
| P1 2.9 | Clip-Lampe geht per Klick aus | abgedeckt | `headerAndClipLampTests` (neu). |
| P1 3.1–3.3 | Tippen mit Tottaste, Klaviatur und Leertaste in Live | braucht Live | Ob Live Tasten abfängt, sieht man nur in Live; das Feld selbst prüft `sqn_ui_tests` („keys of Phase 1“). |
| P1 3.4 | Cmd+C/V/A und Rechtsklick-Menü | braucht Live | Feld und Menü prüft jetzt `formulaClipboardTests` (neu); offen ist, ob Live die Tasten durchlässt. |
| P1 3.8 | Cmd+Z geht an die Patch-Historie | braucht Live | Editor-Teil in `sqn_ui_tests`; „Live verschiebt nichts“ nur in Live. |
| P1 9.5 | Live-Set speichern und öffnen | braucht Live | Zustand in neue Instanz: `stateKeepsEverythingTests` (neu); Neustart mit Automation in Live: `run.py --reopen` deckt nur den Klang. |
| P1 11.2 | Tippen im AU in Live | braucht Live | wie 3.1. |
| P1 10.x | Hörmappe | braucht Mensch | Nur Gehör; entschieden. |
| P1 12.13 | Logic prüft das Plugin | braucht Mensch | Logic ist nicht fernsteuerbar; `auval` in `cycle.sh` prüft dasselbe Format. |
| P1 12.1 | Logic: Laden, Ton | braucht Mensch | Logic; der AU selbst läuft in `sqn_host_tests`. |
| P1 12.4, 12.6 | Logic: Tippen und Cmd+Z | braucht Mensch | Tastatur in Logic. |
| P1 12.7 | Logic: Parameterliste und Latch | braucht Mensch | Reihenfolge: `sqn_host_params_tests`; Aufnahme in Logic von Hand. |
| P1 12.11 | Logic: Projekt speichern und öffnen | braucht Mensch | Logic; Zustand: `stateKeepsEverythingTests` (neu), `sqn_host_tests`. |
| P2 4.1 | Tab übernimmt, Fokus bleibt (Live) | braucht Live | Übernahme und „Tab geht nicht an den Host“: `sqn_ui_tests` („keys“); Fokus in Live nur dort. |
| P2 4.3 | Esc schließt die Liste, nicht an Live | braucht Live | wie 4.1. |
| P2 6.3 | Audio-Wahl bleibt nach Neustart | abgedeckt | `appRestartTests` in `sqn_ui_tests` (neu): die App selbst mit Ersatz-Audiogerät, Ausgang, Samplerate und Puffer im echten Dialog gewählt, beendet, neu gestartet; Dialogtexte in beiden Sprachen. Mit echter Hardware nicht geprüft. |
| P2 6.4 | Kopfhörer im Betrieb abziehen | braucht Mensch | Echte Hardware. |
| P2 6.5 | Keine Mikrofon-Abfrage | abgedeckt | `tools/standalone_smoke.sh` prüft die `Info.plist`, läuft in der CI. |
| P2 7.4 | Hall nicht metallisch | braucht Mensch | Hörurteil; das Ausklingen prüft `sqn_effects_tests`. |
| P2 7.8 | Export mit Hall bis zum Ende | braucht Live | Offline gleich wie beim Spielen und Schwanzlänge reicht: `offlineRenderTests` (neu); Lives Export-Dialog nur in Live. |
| P2 7.10 | Set mit Effekten speichern und laden | braucht Live | Zustand in neue Instanz: `stateKeepsEverythingTests` (neu); Lives Speichern und Neustart nur in Live. |
| P2 8.9 | Trackpad-Gesten im Canvas | braucht Mensch | Echtes Trackpad; Zoom und Verschieben selbst sind getestet. |
| P2 9.1 | Scharf auf zwei Monitoren (VST3) | braucht Mensch | Echte Monitore, Augenurteil. |
| P2 9.2 | Dasselbe mit AU | braucht Mensch | wie 9.1. |
| P2 9.3 | Dasselbe in der App | braucht Mensch | wie 9.1. |
| P2 9.5 | Fenster zwischen Monitoren (VST3) | braucht Mensch | Echte Monitore. |
| P2 9.6 | Zurück und mit AU | braucht Mensch | Echte Monitore. |
| P2 9.7 | App zwischen Monitoren | braucht Mensch | Echte Monitore. |
| P2 9.8 | Zoom-Knopf, Live-Fenster wächst mit | braucht Live | Der Zoom im Editor ist getestet; die Fenstergröße in Live nicht. |
| P2 10.21 | Griffe in Pitch- und Amp-Kurve | braucht Mensch | „Gut einstellbar“ ist ein Urteil; dass die Griffe wirken, prüft `sqn_ui_tests`. |
| P2 11.7 | „Slot 1 On“ automatisieren und aufnehmen | braucht Live | Schalter meldet eine Geste, Automation blendet: `recordedAutomationTests` (neu); Aufnahme in Live nur dort. |
| P2 11.9 | Logic: dieselbe Parameterliste | braucht Mensch | Logic. |
| P3 2.1 | Preset-Liste, die Live Skripten zeigt | braucht Mensch | Live gibt die Liste nicht heraus (`auto: nicht gelaufen`); dafür Klickliste „Preset-Liste“. |
| P3 3.1 | Hören: Würfe | braucht Mensch | Gehör. |
| P3 3.2 | Hören: neue Bausteine | braucht Mensch | Gehör. |
| P3 3.3 | Aussehen Würfel, Browser, Bibliothek | braucht Mensch | Aussehen und Verständlichkeit. |
| P3 3.4 | Preset-Wechsel während „Latch“ | braucht Live | Je geändertem Parameter genau eine Geste, danach Ruhe: `recordedAutomationTests` (neu); was Live schreibt, nur in Live. |
| P3 3.5 | Als Live-Preset speichern und laden | braucht Live | Zustand mit Namen: `stateKeepsEverythingTests` (neu); Lives Disketten-Knopf nur in Live. |
| P3 3.6 | `.sqnpatch` aus dem Finder ziehen | braucht Live | Laden und Ablehnen: `sqn_preset_plugin_tests` („Import … by drop“); das Ziehen aus dem Finder nur mit Live-Fenster. |
| P3 3.7 | Export mit „Program“-Automation | braucht Live | Programmwechsel aus einem anderen Thread: `sqn_preset_plugin_tests`; Lives Export nur in Live. |
| P3 4.1 | Logic: Werks-Presets, Projekt, Kopie | braucht Mensch | Logic; Zustand: `sqn_host_tests`. |
| P3 4.2 | Logic: `.aupreset` | braucht Mensch | Logic; Zustand: `stateKeepsEverythingTests` (neu). |
| P3 4.3 | Logic: speichern, Ordner öffnen, löschen | braucht Mensch | Logic und Finder; die Dateiaktionen prüft `sqn_preset_plugin_tests`. |
| P3 4.4 | Logic: wechseln und würfeln bei Note | braucht Mensch | Logic und Gehör; Kern: `sqn_patch_change_tests`. |
| Klickliste (= P3 2.1) | Preset-Liste in Lives Menü | braucht Mensch | Lives eigenes Menü, für Skripte nicht lesbar; Namen und Reihenfolge: `sqn_preset_plugin_tests`. |
| Klickliste | „Kein Ton?“-Hilfe | abgedeckt | `noSoundTests` (Master zu, Klick auf die Anzeige, Ton wieder da). |
| Klickliste | Trackpad an den Reglern | braucht Mensch | Ob sich das Tempo gut anfühlt; Cmd, Nachlauf und ein Rückgängig-Schritt: `wheelStepTests`. |
| Klickliste | Fein einstellen mit Umschalt | braucht Live | Verhalten: `fineModeTests`; offen ist nur, ob Live Tasten wegnimmt. |
| Klickliste (= P3 3.3) | Aussehen Würfel, Browser, Bibliothek | braucht Mensch | siehe 3.3. |
| Klickliste (= P3 3.5) | Als Live-Preset speichern | braucht Live | siehe 3.5. |
| Klickliste | „Diagnose speichern“ in Live | braucht Live | Inhalt und Datenschutz: `diagnosticsTests`; der macOS-Dialog vor Live nur dort. |
| Klickliste (= P3 3.6) | Patch-Datei ins Fenster ziehen | braucht Live | siehe 3.6. |
| Klickliste | Hall klingt nach bei Transport-Stopp | braucht Live | SQN schneidet nicht ab: `transportStopTests` (neu); was Live beim zweiten Stopp schickt, nur in Live. |
| Klickliste (= P3 3.4) | Preset-Wechsel bei „Latch“ | braucht Live | siehe 3.4. |
| Klickliste (= P3 3.7) | Export mit „Program“-Automation | braucht Live | siehe 3.7. |
| Klickliste (= P3 4.1) | Logic: Werks-Presets | braucht Mensch | siehe 4.1. |
| Klickliste (= P3 4.2) | Logic: `.aupreset` | braucht Mensch | siehe 4.2. |
| Klickliste (= P3 4.3) | Logic: Ordner | braucht Mensch | siehe 4.3. |
| Klickliste (= P3 4.4) | Logic: Wechseln bei Note | braucht Mensch | siehe 4.4. |
| Klickliste | Logic: „Diagnose speichern“ | braucht Mensch | Logic; Inhalt: `diagnosticsTests`. |
| Klickliste | App: „Diagnose speichern“ | braucht Mensch | Nur der echte Datei-Dialog; Inhalt ohne Namen und Pfade: `diagnosticsTests`. |

Außerhalb der Tabellen: Einsteiger-Test und Tester-Leitfaden (`docs/m3/`) sind Tests mit Menschen.
