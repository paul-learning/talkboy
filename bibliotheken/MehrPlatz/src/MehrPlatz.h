// WLAN, Bluetooth und Bildschirm zusammen brauchen gut 8 KB mehr schnellen Speicher (IRAM), als der ESP32 hat.
// Das Einbinden dieser Datei nimmt das Linker-Skript src/esp32/MehrPlatz.ld dazu, das selten gebrauchte Funktionen
// in den Flash schiebt. Der Eintrag "precompiled" in library.properties ist noetig, sonst beachtet arduino-cli
// "ldflags" nicht.
#pragma once
