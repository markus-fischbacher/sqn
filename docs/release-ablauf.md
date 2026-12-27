# Eine Beta veröffentlichen

Ein Tag `v…` auf `main` lässt GitHub die Pakete bauen und legt einen **Entwurf** einer Vorabversion an. Sichtbar wird er erst, wenn Du ihn selbst veröffentlichst. Ablauf: `.github/workflows/release.yml`, die Logik steht in `tools/`.

## Schritt für Schritt (Beispiel 0.3.0-beta.1)

1. Per PR nach `main`:
   - In `cmake/SqnVersion.cmake` die Nummer setzen (`0.3.0`). Sie geht nie zurück.
   - In `CHANGELOG.md` die Überschrift `## Unreleased` in `## 0.3.0-beta.1 - JJJJ-MM-TT` ändern. Ohne diesen Abschnitt bricht der Lauf ab. Er wird der Text des Releases. Für `beta.2` braucht es einen eigenen Abschnitt.
2. Probelauf auf `main`: *Actions → release → Run workflow*. Er führt alle Tests aus, baut und prüft die Pakete und legt die Dateien als Artefakte ab, ohne Tag und ohne Release. Warnungen zeigen, woran ein echter Lauf scheitern würde.
3. Tag setzen und hochladen:
   ```sh
   git checkout main && git pull
   git tag -a v0.3.0-beta.1 -m "0.3.0-beta.1"
   git push origin v0.3.0-beta.1
   ```
4. Unter *Actions* den Lauf öffnen und den Schritt **Draft pre-release** freigeben.
5. Unter *Releases* den Entwurf prüfen. Es sind zwölf Dateien. Je Plattform: ZIP, `.sha256`, Stückliste (`.spdx.json`), Symbole (`-symbols.zip`) mit `.sha256`. Dazu für den Mac der Installer (`.pkg`) mit `.sha256`.
   ```sh
   shasum -c SQN-*-mac-arm64.zip.sha256
   gh attestation verify SQN-*-mac-arm64.zip -R markus-fischbacher/sqn
   ```
   Dann den Installer nach [installation.md](m3/installation.md) ausführen und kurz spielen.
6. *Publish release*. Den Haken „Set as a pre-release“ lassen.

Die Symbol-Dateien nicht löschen: Ohne die Symbole genau dieser Version ist ein Absturzbericht nicht lesbar.

## Wenn etwas schiefgeht

- **Ein Test ist rot:** Es entsteht kein Entwurf. Auch der Tag-Lauf führt alle Tests auf genau dem getaggten Stand aus.
- **Prüfung rot:** Die Meldung nennt den Grund. Ursache auf `main` beheben.
- **Ein Job ohne Runner** („cancelled“, 0 Schritte): *Re-run failed jobs*.
- **Der Code muss sich ändern:** nicht den Tag verschieben, sondern die nächste Nummer nehmen (`beta.2`). Sonst gibt es zwei verschiedene Stände unter einem Namen.
- **Es gibt schon einen Entwurf** zum Tag: Vor einem neuen Lauf den alten Entwurf löschen, sonst kann ein zweiter daneben entstehen.

## Schutz im Repository

Eingerichtet am 27.12.2026 im Auftrag von Maxx, zu finden unter *Settings*.

1. **Umgebung `release` mit Deiner Freigabe** (*Environments → New environment*, Name genau `release`):
   - *Required reviewers*: Du. *Prevent self-review* aus, sonst kann niemand freigeben.
   - *Deployment branches and tags*: nur Tags nach dem Muster `v*`.
   - **Warum:** Wer einen Tag hochladen kann (auch ein Programm mit Deinem Zugang), löst sonst ohne Rückfrage einen Entwurf in Deinem Namen aus. **Grenze:** Ein Programm mit Deinem vollen Zugang könnte die Freigabe auch selbst erteilen.
2. **Tag-Schutz** (*Rules → Rulesets → New tag ruleset*, Ziel `v*`, Status *Active*):
   - *Restrict updates*, *Restrict deletions* und *Block force pushes*, ohne Ausnahme. Einen Tag `v…` kann also niemand mehr verschieben oder löschen, auch Du nicht, solange die Regel aktiv ist. Releases und Entwürfe lassen sich weiter löschen.
   - **Warum:** Ein verschobener Tag trennt die Dateien eines Releases von ihrem Quellcode. Die Prüfsummen und der Herkunftsnachweis beziehen sich auf genau einen Stand.

Der Herkunftsnachweis braucht keine Einstellung. Er entsteht nur bei einem echten Tag-Lauf und steht dann dauerhaft in einem öffentlichen Protokoll, auch wenn der Entwurf nie veröffentlicht wird.

## Was fest eingestellt ist

- Runner `macos-26` mit Xcode 26.6, `windows-2025-vs2026`, `ubuntu-26.04`. Entfernt GitHub das Xcode, scheitert der Lauf, und die Zeile in `release.yml` wird bewusst geändert. Die MSVC-Version folgt dem Windows-Image.
- Die Aktionen in `release.yml` hängen an festen Commits.
- Der Mac-Build ist ad-hoc signiert und nicht notarisiert, der Windows-Build unsigniert.

## Der Mac-Installer (.pkg)

Jede Beta enthält ihn neben dem ZIP (Entscheidung Maxx, 27.12.2026). Der Release-Ablauf baut ihn aus denselben Programmen und testet ihn auf einem frischen Rechner. Schlägt der Test fehl, entsteht kein Entwurf. Von Hand gebaut:

```sh
tools/package-mac.sh dist                                # das ZIP, wie bisher
tools/package-installer-mac.sh dist/SQN-*-mac-arm64.zip  # daraus .pkg und .pkg.sha256
```

- **Inhalt:** dieselben drei Programme wie im ZIP (VST3, AU, App, einzeln abwählbar), dazu immer Lizenztexte, `SOURCE.txt`, Stückliste und das Deinstallationsprogramm in `/Library/Application Support/Klirrwerk/SQN/`.
- **Ziel:** für alle Benutzer (`/Library/Audio/Plug-Ins/…`, `/Applications`), wie in `PLAN.md`: Live liest den VST3-Ordner des Benutzers nicht von selbst. Der Installer fragt dafür nach dem Passwort.
- **Warum nicht verschiebbar:** Sonst sucht macOS eine andere Kopie auf der Platte (etwa im Build-Ordner) und aktualisiert die statt der im Zielordner.
- **Update:** Jedes Programm wird ganz ersetzt, auch durch eine ältere Version. Alte Dateien bleiben nicht zurück.
- **Kopien aus dem ZIP** unter `~/Library/Audio/Plug-Ins` rührt weder Installer noch Deinstallation an. Wer beides hat, sollte die von Hand kopierten löschen.
- **Deinstallieren:** `Uninstall Sine Qua Non.command` doppelklicken. Einstellungen, Presets und Aufnahmen bleiben, außer man tippt ausdrücklich `ja` oder `yes`.
- **Ohne Apple-Konto** ist das Paket unsigniert. macOS blockiert den Download wie beim ZIP (*Systemeinstellungen → Datenschutz & Sicherheit → Dennoch öffnen*, oder `xattr -d com.apple.quarantine <Datei>.pkg`).
- **Später mit Konto:** `SQN_SIGN_APPLICATION` (Developer ID Application) und `SQN_SIGN_INSTALLER` (Developer ID Installer) setzen, danach `notarytool submit` und `stapler staple` auf das `.pkg`. Das ZIP braucht dann eine eigene Signierung in `package-mac.sh`.
- **Installationstest:** läuft in jedem Release-Lauf, allein mit *Actions → installer → Run workflow*. Er installiert, prüft Signaturen, `auval`, pluginval, Start der App, Installation darüber und Deinstallation. Das Skript `tools/installer_test_mac.sh` läuft absichtlich nur auf einem GitHub-Rechner.
