# KI-Zugriff

Mit dem KI-Zugriff kann ein KI-Programm auf Deinem Rechner SQN lesen und bedienen. Er ist **aus**, bis Du ihn einschaltest. Du findest ihn im Zahnrad-Menü unter „KI-Zugriff …“. Ist er an, steht unten im Fenster auch ein Knopf dafür.

SQN enthält selbst keine KI und sendet nichts ins Internet. Erreichbar ist es nur von Programmen auf diesem Rechner. Dein KI-Programm schickt aber, was es liest, an seinen Anbieter.

## Verbindung einrichten

1. Öffne „KI-Zugriff …“, Reiter „Verbindung“, und schalte den KI-Zugriff ein.
2. Lege in Deinem KI-Programm einen MCP-Server vom Typ „HTTP“ an.
3. Trage die Adresse ein, die SQN zeigt. Sie beginnt mit `http://127.0.0.1:`.
4. Füge eine Kopfzeile hinzu: Name `Authorization`, Wert `Bearer`, ein Leerzeichen und das Token. „Mit Bearer kopieren“ kopiert den ganzen Wert.
5. Frag Deine KI, welche SQN-Instanzen sie sieht.

Das Token ist wie ein Passwort. Glaubst Du, dass jemand es kennt, drück „Token erneuern“. Wartende Vorschläge verfallen dann.

**Claude Desktop und Claude im Browser** können sich nicht direkt mit SQN verbinden. Claude Code und LM Studio können es.

## Worauf Du in Deinem KI-Programm achten solltest

SQN prüft alles, was bei ihm ankommt. Was Dein KI-Programm selbst tut, kann SQN nicht sehen und nicht steuern.

- **Rückfragen:** Viele Programme fragen, bevor die KI ein Werkzeug benutzt. Lass das für Werkzeuge an, die etwas ändern oder speichern, besonders wenn Du das Nachfragen in SQN ausschaltest.
- **Andere MCP-Server:** Die KI sieht alle Server Deines Programms zugleich. Versteckte Anweisungen in einem Text, zum Beispiel in einem fremden Preset oder Baustein, könnten sie dazu bringen, auch dort etwas zu tun. Verbinde nur Server, denen Du traust.
- **Token:** Dein KI-Programm speichert es in seinen Einstellungen, oft unverschlüsselt. Gib diese Datei nicht weiter. Nach dem Kopieren liegt das Token auch in der Zwischenablage.
- **Was zum Anbieter geht:** alles, was die KI liest. Dazu gehören Formeln, Spurname, Patch-Name, Autor und die Namen Deiner Presets und Bausteine.
- **Nach einem Update von SQN** können sich die Werkzeuge ändern. Fragt Dein Programm deshalb neu nach, sieh sie Dir an.

## Vorschläge

Ab Werk ändert die KI nichts ohne Dich. Jede Änderung wartet im Reiter „Vorschläge“: Du siehst alt und neu und drückst „Übernehmen“ oder „Ablehnen“. SQN öffnet das Fenster nie von selbst und unterbricht Dein Spiel nicht.

Änderst Du vorher selbst etwas, verfällt der Vorschlag, denn er passt nicht mehr. Bitte die KI dann noch einmal. Am Master darfst Du drehen, der Vorschlag bleibt liegen. Auch ein Vorschlag, über den Du nicht entscheidest, verfällt: eine Änderung nach 10 Minuten, ein neues Preset nach 60 Minuten.

Die KI kann auch neue Presets erfinden, zum Beispiel „bau mir fünf dunkle Bässe“. Dein Klang bleibt dabei, wie er ist, und Du hörst sie danach im Preset-Browser. Solche Vorschläge verfallen nicht, wenn Du weiterspielst und etwas änderst. Ohne Nachfragen speichert die KI sie ganz allein. Jedes Preset, das die KI speichert, trägt die Marke „von KI“: Du siehst sie in den Details, und im Preset-Browser zeigt der Knopf „von KI“ nur diese.

„Übernehmen“ geht erst, wenn Du alles gesehen hast („Alles anzeigen“) und SQN die Lautstärke geprüft hat. Deinen Master-Regler und den Limiter kann die KI nicht ändern. Wird ein Klang deutlich lauter als Dein letzter eigener, steht das im Vorschlag. Die Prüfung findet nicht alles: Dreh den Master beim Ausprobieren lieber etwas zurück.

Du kannst „Vor jeder Änderung nachfragen“ ausschalten. Dann ändert die KI Deinen Klang sofort und speichert Presets ohne zu fragen. Jede Änderung ist ein Schritt, den Du mit Rückgängig zurücknimmst. Gespeicherte Presets bleiben.

## Schutz und „Klang behalten“

Solange der Klang Änderungen der KI enthält, die Du nicht behalten hast, ist der Limiter an und lässt höchstens 5 dB über Deinem Master durch. Das gilt auch, wenn Du den Limiter abgeschaltet hast. Deine Einstellungen bleiben dabei unverändert.

Gefällt Dir der Klang, drück **„Klang behalten“** in der Statuszeile oder auf der Seite „Vorschläge“. Steht dort „lauter“, wird der Klang beim Behalten lauter: Dreh vorher den Master zurück. Er endet auch, wenn von den Änderungen der KI nichts mehr im Klang ist, zum Beispiel wenn Du ein Preset lädst oder neu würfelst. „Mutieren“, ein Wurf mit gesperrten Teilen der KI, A nach B kopieren und Regler drehen lassen ihn an, ebenso Speichern. Die KI kann ihn nicht beenden.

Endet der Schutz ohne „Klang behalten“, zum Beispiel durch Rückgängig oder ein neues Preset, blendet SQN alles aus, was gerade klingt, auch die Echos. Eine gehaltene Taste setzt kurz ab und schlägt mit dem neuen Klang neu an.

Behalten gilt genau für den Klang, den Du gerade hörst, und für alles, was Du danach daraus machst. Gehst Du zu einem anderen Stand der KI, zum Beispiel mit Rückgängig, ist der Schutz wieder an.

Beim Behalten wird nur lauter, was der behaltene Klang selbst spielt. Eine gehaltene Note läuft weiter, wenn sich seit ihrem Anschlag nichts geändert hat, sonst schlägt sie neu an. Echos und Hall blendet SQN kurz aus.

Mit „Klang behalten“ gehört der Klang Dir. Ab dann vergleicht SQN Warnungen und die Grenze für den Patch-Pegel mit ihm. Vorschläge, die noch warten, verfallen dabei; die KI kann sie neu machen.

Eines solltest Du wissen: Ein Preset, das die KI gespeichert hat oder das Du bei eingeschaltetem Schutz speicherst, spielt später **ohne** Schutz.

## Ton an die KI senden

Auch dieser Schalter ist aus. Ist er an, bekommt die KI eine 4-Sekunden-Probe Deines Klangs. Manche KI-Programme können mit dem Ton nichts anfangen. Die Messwerte bekommt die KI immer, auf Wunsch auch als Bild (Pegel und Frequenzen über die Zeit) derselben Probe, nie von Deinem Spiel.

## Nur Grundwerkzeuge

Für kleine KI-Modelle, die auf Deinem Rechner laufen, zum Beispiel in LM Studio. Den Schalter findest Du im Reiter „Verbindung“. Er ist aus.

Ist er an, bekommt die KI 10 statt 26 Werkzeuge. Kleine Modelle antworten dann schneller und verirren sich seltener. Die KI kann weiter den Klang lesen, Formeln, Regler und Macros setzen, rückgängig machen, Presets laden und speichern und die Formelsprache nachschlagen. Würfeln, Bausteine, Effekte, Slots umbauen und Probehören gehen nicht. „Ton an die KI senden“ hat dann keine Wirkung.

Schaltest Du um, während Dein KI-Programm verbunden ist, verbinde es neu. Sonst kennt es oft noch die alte Liste.

Fragt SQN vor jeder Änderung nach, erfährt die KI nicht, was Du entschieden hast. Sag es ihr.

## Protokoll

Das Protokoll zeigt jede Anfrage mit Uhrzeit, Programm und Ergebnis, auch abgelehnte. Es bleibt nur im Speicher und enthält nie das Token.

## Wenn es nicht geht

- **Kein freier Anschluss:** Beende Programme, die Du nicht brauchst. SQN versucht es selbst noch einmal.
- **Ein anderes Programm belegt den gewohnten Anschluss:** Trage in Deinem KI-Programm die neue Adresse ein und erneuere das Token. Sonst bekommt das andere Programm Dein altes Token.
- **Abgelehnt (401) im Protokoll:** Das Token im KI-Programm stimmt nicht.
