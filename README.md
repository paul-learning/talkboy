# Talkboy für den M5Stack Core2

Testversion 2: aufnehmen, abspielen, Tempo und Effekte über den Touchscreen. Aufnahmen landen als WAV auf der SD-Karte im Ordner `talkboy`. Ohne Karte bleibt die letzte Aufnahme bis zum Ausschalten im Speicher.

## Einmalig einrichten (Windows, PowerShell)

```powershell
winget install Git.Git
winget install ArduinoSA.CLI
```

Danach PowerShell schließen, neu öffnen und den Code holen:

```powershell
git clone https://github.com/paul-learning/talkboy.git
cd talkboy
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

## Nur die fertige Datei aufspielen

Braucht Python, aber keinen Compiler:

```powershell
py -m pip install esptool
py -m esptool --port COM5 write-flash 0x0 fertig\talkboy-test2.bin
```

## Wenn etwas hakt

- **Kein COM-Anschluss:** Datenkabel statt Ladekabel nehmen. Sonst den CH9102-Treiber von https://docs.m5stack.com/en/core/Core2_v1.3 installieren.
- **Anschluss belegt oder "Access denied":** Browser-Tab mit dem ESP Tool und offene Monitor-Fenster schließen.
- **Aufspielen bricht ab:** in `talkboy/sketch.yaml` `UploadSpeed=921600` auf `UploadSpeed=115200` ändern und noch mal starten.
- **Fehler wegen zu langer Pfade oder fehlender Dateien beim ersten Bauen:** vorher `$env:ARDUINO_DIRECTORIES_DATA = "C:\ard"` setzen und noch mal starten.

- **SD-Karte wird nicht erkannt:** Oben links auf die SD-Anzeige tippen, die Seite nennt den Grund. Manche Karten kommen mit dem Core2 nicht zurecht, obwohl sie am PC laufen. Dann hilft eine andere Karte mit FAT32.

## Was wo liegt

| Datei | Inhalt |
|---|---|
| `talkboy/talkboy.ino` | Bedienung, Bildschirm, Ablauf |
| `talkboy/effekte.h` | Klang: Tempo, Tief, Hoch, Roboter, Echo |
| `talkboy/speicher.h` | SD-Karte: Erkennung, Speichern, Laden |
| `talkboy/sketch.yaml` | Board und feste Versionen |
| `fertig/talkboy-test2.bin` | fertig gebaute Testversion 2 |
