# Talkboy für den M5Stack Core2

Stimme aufnehmen und verzerrt abspielen, mit Tempo und Effekten über den Touchscreen. Aufnahmen landen als WAV auf der SD-Karte im Ordner `talkboy`. Ohne Karte bleibt die letzte Aufnahme bis zum Ausschalten im Speicher.

Auf der Hauptseite sind nur REC, PLAY, das Tempo und die Stimme. Ein Tipp auf die Stimme öffnet die Auswahl: Normal, Tief, Hoch, Robo und Echo. Dort lässt sich auch gleich abspielen und beim Hören umschalten.

Oben auf den Namen der Aufnahme tippen öffnet die Liste aller Aufnahmen. Dort lassen sie sich durchblättern und anhören, „Ändern“ benennt sie um oder löscht sie nach einer Rückfrage. Ein Name darf 40 Zeichen lang sein und Groß- und Kleinbuchstaben, Ziffern, ä ö ü ß und alle üblichen Satz- und Sonderzeichen enthalten. Er steht hinter der Nummer im Dateinamen, zum Beispiel `A0007 Oma.wav`. Die Zeichen `\ / : * ? " < > |` sind in Dateinamen verboten, dort stehen stattdessen ähnliche wie `：`. Am PC geht das Umbenennen genauso, mit denselben Zeichen. Dateien mit anderen Namen zeigt der Talkboy nicht an, er überschreibt sie aber auch nicht. Ist die Karte voll, lässt sich in der Liste Platz schaffen.

Das Zahnrad oben öffnet die Einstellungen mit Lautstärke, Bluetooth, WLAN, Update und SD-Karte, siehe „Bluetooth-Lautsprecher“ und „Update über WLAN“. Dort steht auch der Akkustand. Ein roter Punkt am Zahnrad heißt: Die SD-Karte macht Probleme oder der Akku hat weniger als 20 %.

Die drei Kreise unter dem Bildschirm: links leiser, Mitte nächster Effekt, rechts lauter. Die neue Lautstärke wird kurz groß eingeblendet.

## Einmalig einrichten (Windows, PowerShell)

```powershell
winget install Git.Git
winget install ArduinoSA.CLI
```

Danach PowerShell schließen, neu öffnen und den Code holen:

```powershell
git clone https://github.com/paul-learning/talkboy.git
cd talkboy
arduino-cli lib update-index                       # Liste der Bibliotheken laden
```

Später holt `git pull` in diesem Ordner den neuesten Stand.

## Bauen und aufspielen

Alle Befehle in diesem Ordner ausführen.

```powershell
arduino-cli board list                             # zeigt den Anschluss, z. B. COM5
arduino-cli compile --upload -p COM5 talkboy       # COM5 durch deinen Anschluss ersetzen
```

Beim ersten Mal lädt arduino-cli Compiler und Bibliotheken herunter (über 1 GB). Danach geht es viel schneller. Die Versionen stehen in `talkboy/sketch.yaml`.

Meldungen des Geräts ansehen (Ende mit Strg+C):

```powershell
arduino-cli monitor -p COM5 --config baudrate=115200
```

## Update über WLAN

Ab Test 5 holt sich der Talkboy neue Versionen selbst. Test 5 muss dafür einmal per Kabel drauf.

1. Zahnrad antippen, dann „WLAN“. WLAN auswählen und das Passwort eintippen.
2. „Update“ in den Einstellungen zeigt, ob es auf GitHub ein neueres Release gibt. Erst „Installieren“ lädt es und startet neu.

- Es gehen WLANs mit 2,4 GHz und WPA2 oder WPA3 sowie offene ohne Anmeldeseite. Versteckte WLANs findet er nicht.
- Name und Passwort liegen unverschlüsselt im internen Speicher des Geräts, nicht auf der SD-Karte und nicht auf GitHub. „Vergessen“ in der WLAN-Liste entfernt sie. Auch das Aufspielen von `talkboy.bin` per Kabel löscht sie, `arduino-cli compile --upload` nicht.
- Bricht das Laden ab, läuft die alte Version weiter. Startet eine neue Version nicht richtig, nimmt der Talkboy nach dem nächsten Aus- und Einschalten wieder die alte. Sonst hilft das Kabel.
- Das WLAN ist nur an, solange die Einstellungen es brauchen.

## Bluetooth-Lautsprecher

1. Lautsprecher oder Kopfhörer in den Koppelmodus schalten.
2. Zahnrad antippen, dann „Bluetooth“. Die Suche dauert etwa 8 bis 20 Sekunden.
3. Den Lautsprecher in der Liste antippen. Ist er verbunden, wird die Zeile gelb, und in den Einstellungen steht sein Name in Blau.

- Der Talkboy merkt sich einen Lautsprecher und verbindet sich beim Einschalten von selbst. Noch einmal antippen trennt ihn, „Vergessen“ entfernt ihn.
- Aufgenommen wird immer mit dem eingebauten Mikrofon. Ohne Verbindung spielt der eingebaute Lautsprecher.
- Der Ton kommt über Bluetooth etwas verzögert.
- WLAN und Bluetooth sind nie gleichzeitig an. Für WLAN-Suche und Update wird der Lautsprecher kurz getrennt und danach wieder verbunden.
- Nach einem Absturz bleibt Bluetooth beim nächsten Start erst einmal aus. Aus- und Einschalten oder ein Tipp auf den Lautsprecher in den Einstellungen verbindet ihn wieder.

## Nur die fertige Datei aufspielen

Braucht Python, aber keinen Compiler. Die Datei stammt aus dem neuesten [Release](https://github.com/paul-learning/talkboy/releases/latest):

```powershell
py -m pip install esptool
curl.exe -LO https://github.com/paul-learning/talkboy/releases/latest/download/talkboy.bin
py -m esptool --port COM5 write-flash 0x0 talkboy.bin
```

## Wenn etwas hakt

- **`Bibliothek M5Unified ... nicht gefunden` oder `M5Unified.h: No such file or directory`:** `arduino-cli lib update-index` ausführen und noch mal bauen. Das kann auch nach einem `git pull` nötig sein, wenn sich die Versionen geändert haben.
- **Kein COM-Anschluss:** Datenkabel statt Ladekabel nehmen. Sonst den CH9102-Treiber von https://docs.m5stack.com/en/core/Core2_v1.3 installieren.
- **Anschluss belegt oder "Access denied":** Browser-Tab mit dem ESP Tool und offene Monitor-Fenster schließen.
- **Aufspielen bricht ab:** in `talkboy/sketch.yaml` `UploadSpeed=921600` auf `UploadSpeed=115200` ändern und noch mal starten.
- **Fehler wegen zu langer Pfade oder fehlender Dateien beim ersten Bauen:** vorher `$env:ARDUINO_DIRECTORIES_DATA = "C:\ard"` setzen und noch mal starten.

- **SD-Karte wird nicht erkannt:** Zahnrad und dann „SD-Karte“ antippen, die Seite nennt den Grund. Manche Karten kommen mit dem Core2 nicht zurecht, obwohl sie am PC laufen. Dann hilft eine andere Karte mit FAT32.

## Was wo liegt

| Datei | Inhalt | Test ohne Gerät |
|---|---|---|
| `talkboy/talkboy.ino` | Ablauf: Aufnehmen, Abspielen, Eingaben | |
| `talkboy/modell.h` | Zustand der Bedienung | |
| `talkboy/anzeige.h` | alles, was gezeichnet wird | |
| `talkboy/layout.h` | Lage der Tasten auf dem Bildschirm | ja |
| `talkboy/regler.h` | Tempo, Lautstärke, Effektwahl, Blättern | ja |
| `talkboy/zeichen.h` | Umlaute und Sonderzeichen in Namen | ja |
| `talkboy/schrift.h` | Schrift mit Umlauten für die Namen | |
| `talkboy/tastatur.h` | Bildschirmtastatur für Namen und WLAN-Passwörter | ja |
| `talkboy/effekte.h` | Klang: Tempo, Tief, Hoch, Roboter, Echo | ja |
| `talkboy/lautheit.h` | lauterer Klang für den kleinen Lautsprecher | ja |
| `talkboy/wav.h` | Dateiformat und Dateinamen | ja |
| `talkboy/speicher.h` | SD-Karte: Erkennung, Speichern, Laden, Umbenennen, Löschen | |
| `talkboy/netz.h` | WLAN verbinden, Update suchen und installieren | |
| `talkboy/wlan.h` | Liste der gefundenen WLANs | ja |
| `talkboy/bluetooth.h` | Bluetooth-Lautsprecher suchen, verbinden, Ton senden | |
| `talkboy/geraete.h` | Liste der gefundenen Bluetooth-Geräte | ja |
| `talkboy/umrechnen.h` | Ton für Bluetooth umrechnen und puffern | ja |
| `talkboy/version.h` | Versionen vergleichen | ja |
| `talkboy/sketch.yaml` | Board und feste Versionen | |
| `bibliotheken/MehrPlatz/` | Linker-Skript, damit das Programm mit Bluetooth in den schnellen Speicher (IRAM) passt | |
| `tests/` | die Tests | |

## Ändern und testen

Änderungen kommen als Pull Request. GitHub Actions führt dabei die Tests aus und baut die Firmware. Die gebaute Datei hängt am Lauf unter „Artifacts“, so lässt sie sich vor dem Merge ausprobieren.

Für eine neue Version `VERSION` in `talkboy.ino` hochzählen. Nach dem Merge entsteht automatisch ein Release mit `talkboy.bin` fürs Kabel und `talkboy-update.bin` fürs WLAN. Der Talkboy vergleicht die Zahl am Ende von `VERSION`, sie muss also steigen (Form: `Test 8`).

Die Tests laufen auch lokal mit `make -C tests` (Linux, macOS oder WSL).
