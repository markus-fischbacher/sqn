# Namen und Logo von Sine Qua Non (Markenrichtlinie)

**ENTWURF. Gilt noch nicht.** Der Eigentümer und ein Anwalt müssen ihn erst prüfen. Die README verweist noch nicht darauf.
Englische Fassung: [TRADEMARK.md](TRADEMARK.md).

Der Code von Sine Qua Non (Formel-Synthesizer) ist freie Software unter der [AGPL-3.0-only](../LICENSE). Diese Lizenz regelt den Code. Sie gibt
niemandem ein Recht an den Namen oder am Logo des Projekts. Diese Seite sagt, wie Du sie benutzen darfst. Sie behauptet **keine eingetragene
Marke**: Es ist keine eingetragen, und die Suche in den Markenregistern steht noch aus.

„Die Namen“ heißt: **Sine Qua Non** (als Name eines Synthesizers oder einer Musiksoftware), **SQN**, **Klirrwerk** und das Logo des Projekts.

## Was Du mit dem Code darfst

Nach der AGPL darfst Du SQN und Deine eigene Fassung davon benutzen, ändern, weitergeben und verkaufen, ohne zu fragen. Die Bedingungen stehen in
der Lizenz, darunter: Du gibst den vollständigen Quellcode dessen mit, was Du weitergibst (auch an Menschen, die eine geänderte Fassung über ein
Netzwerk benutzen), lässt Lizenz und Hinweise stehen und sagst, dass und wann Du etwas geändert hast. Schriften und Bibliotheken behalten ihre
eigenen Lizenzen ([THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md)). Nichts auf dieser Seite nimmt Dir eines dieser Rechte.

## Gibst Du eine geänderte Fassung weiter, gib ihr eine eigene Identität

- Ein eigener Produktname. Nicht „Sine Qua Non“, „SQN“ oder „Klirrwerk“, nichts, das diese enthält („SQN Pro“, „Sine Qua Non 2“), nichts, das so
  klingt oder so aussieht.
- Ein eigenes Logo und ein eigenes Symbol.
- Eigene Kennungen: Bundle-ID (nicht `com.klirrwerk.sqn`), AU-Hersteller- und Plugin-Code (nicht `Klrw` / `Sqn1`), VST3-Klassen-ID und ein
  eigener Einstellungsordner (nicht `Klirrwerk/SQN`). Sie stehen in `cmake/SqnIds.cmake`. Das schützt auch Menschen, die beide benutzen: Sonst lädt
  eine DAW Deine Fassung an Stelle unserer.
- Ein eigener Ort für Fehlermeldungen, und kein Eindruck, dieses Projekt habe Deine Fassung gemacht, geprüft oder unterstütze sie.

## Was Du sagen darfst

Schlichte Tatsachen sind willkommen, als Text, ohne unser Logo und nicht im Namen Deines Produkts:

- „Basiert auf Sine Qua Non“ oder „ein Fork von Sine Qua Non“
- „Öffnet Patches von Sine Qua Non (`.sqnpatch`)“ oder „kompatibel zur Formelsprache von Sine Qua Non“, wenn es stimmt; nenn die Version
- „Klänge für Sine Qua Non“ für Deine Sammlung von Presets oder Bausteinen

Du darfst über SQN schreiben, es in Videos und Tests zeigen, damit unterrichten und es in Deiner Werkzeugliste nennen.

## Unveränderte Kopien

Ein unverändertes Release, oder einen Build aus einem unveränderten Release-Tag, darfst Du unter seinem Namen weitergeben, mit den Lizenztexten und
dem Hinweis auf den Quellcode. Pack unter diesem Namen keine andere Software, keine Werbung und keinen eigenen Installer dazu.

## Fragen

Frag über die [Issues](https://github.com/markus-fischbacher/sqn/issues) des Projekts (öffentlich).

Andere Namen: VST ist eine eingetragene Marke der Steinberg Media Technologies GmbH. Ableton Live, Logic Pro und Audio Units sind Marken ihrer
Inhaber. Nenn sie nur, um zu sagen, womit Deine Software arbeitet.

---

## Offen für Eigentümer und Anwalt (vor dem Inkrafttreten entfernen)

1. Namenssuche (DPMA, EUIPO, TMview, USPTO), Domains und Plugin-Datenbanken: nicht gemacht.
2. „Sine qua non“ ist eine geläufige lateinische Wendung. Wie weit lässt sich ihr Gebrauch überhaupt einschränken, und ist „Klirrwerk“ der bessere
   Anker?
3. Wem gehören die Namen (Person oder Firma)? Ein Kontakt, der nicht öffentlich ist?
4. Braucht es einen Zusatz nach Abschnitt 7(e) der AGPL (keine Rechte an Namen und Marken)?
5. Dürfen Paketverwaltungen, die nur das Paketieren ändern, den Namen behalten?
6. Welche Sprachfassung gilt?
