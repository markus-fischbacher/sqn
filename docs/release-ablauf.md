# Eine Beta veröffentlichen

Ein Tag `v…` auf `main` lässt GitHub die Pakete bauen und legt einen **Entwurf** einer Vorabversion an. Sichtbar wird er erst, wenn Du ihn selbst veröffentlichst. Ablauf: `.github/workflows/release.yml`, die Logik steht in `tools/`.

**Vor dem ersten Tag** die beiden Einstellungen unten setzen.

## Schritt für Schritt (Beispiel 0.3.0-beta.1)

1. Per PR nach `main`:
   - In `cmake/SqnVersion.cmake` die Nummer setzen (`0.3.0`). Sie geht nie zurück.
   - In `CHANGELOG.md` die Überschrift `## Unreleased` in `## 0.3.0-beta.1 - JJJJ-MM-TT` ändern. Ohne diesen Abschnitt bricht der Lauf ab. Er wird der Text des Releases. Für `beta.2` braucht es einen eigenen Abschnitt.
2. Auf `main` unter *Actions* die Abläufe **product build** und **core** starten (*Run workflow*) und auf Grün warten. Nach dem Merge laufen sie nicht von selbst, und der Release-Ablauf führt die Tests nicht aus.
3. Wenn Du magst: Probelauf, *Actions → release → Run workflow*. Er baut und prüft alles und legt die Dateien als Artefakte ab, ohne Tag und ohne Release. Warnungen zeigen, woran ein echter Lauf scheitern würde.
4. Tag setzen und hochladen:
   ```sh
   git checkout main && git pull
   git tag -a v0.3.0-beta.1 -m "0.3.0-beta.1"
   git push origin v0.3.0-beta.1
   ```
5. Unter *Actions* den Lauf öffnen und den Schritt **Draft pre-release** freigeben.
6. Unter *Releases* den Entwurf prüfen. Es sind zehn Dateien, je Plattform: ZIP, `.sha256`, Stückliste (`.spdx.json`), Symbole (`-symbols.zip`) mit `.sha256`.
   ```sh
   shasum -c SQN-*-mac-arm64.zip.sha256
   gh attestation verify SQN-*-mac-arm64.zip -R markus-fischbacher/sqn
   ```
   Dann das Mac-ZIP nach seiner `README.txt` installieren und kurz spielen.
7. *Publish release*. Den Haken „Set as a pre-release“ lassen.

Die Symbol-Dateien nicht löschen: Ohne die Symbole genau dieser Version ist ein Absturzbericht nicht lesbar.

## Wenn etwas schiefgeht

- **Prüfung rot:** Die Meldung nennt den Grund. Ursache auf `main` beheben.
- **Ein Job ohne Runner** („cancelled“, 0 Schritte): *Re-run failed jobs*.
- **Der Code muss sich ändern:** nicht den Tag verschieben, sondern die nächste Nummer nehmen (`beta.2`). Sonst gibt es zwei verschiedene Stände unter einem Namen.
- **Es gibt schon einen Entwurf** zum Tag: Vor einem neuen Lauf den alten Entwurf löschen, sonst kann ein zweiter daneben entstehen.

## Was nur Du einstellen kannst

Beides unter *Settings* im Repository. Ich habe nichts davon geändert.

1. **Umgebung `release` mit Deiner Freigabe** (*Environments → New environment*, Name genau `release`):
   - *Required reviewers*: Du. *Prevent self-review* aus, sonst kann niemand freigeben.
   - *Deployment branches and tags*: nur Tags nach dem Muster `v*`.
   - **Warum:** Wer einen Tag hochladen kann (auch ein Programm mit Deinem Zugang), löst sonst ohne Rückfrage einen Entwurf in Deinem Namen aus. Fehlt die Umgebung beim ersten Lauf, legt GitHub sie selbst an, **ohne** Schutz.
2. **Tag-Schutz** (*Rules → Rulesets → New tag ruleset*, Ziel `v*`, Status *Active*):
   - *Restrict updates*, *Restrict deletions* und *Block force pushes*. Wenn nur Du Release-Tags setzen sollst, auch *Restrict creations* mit Dir als Ausnahme.
   - **Warum:** Ein verschobener Tag trennt die Dateien eines Releases von ihrem Quellcode. Die Prüfsummen und der Herkunftsnachweis beziehen sich auf genau einen Stand.

Der Herkunftsnachweis braucht keine Einstellung. Er entsteht nur bei einem echten Tag-Lauf und steht dann dauerhaft in einem öffentlichen Protokoll, auch wenn der Entwurf nie veröffentlicht wird.

## Was fest eingestellt ist

- Runner `macos-26` mit Xcode 26.6, `windows-2025-vs2026`, `ubuntu-26.04`. Entfernt GitHub das Xcode, scheitert der Lauf, und die Zeile in `release.yml` wird bewusst geändert. Die MSVC-Version folgt dem Windows-Image.
- Die Aktionen in `release.yml` hängen an festen Commits.
- Der Mac-Build ist ad-hoc signiert und nicht notarisiert, der Windows-Build unsigniert.
