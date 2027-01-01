// Der gesamte Zustand der Bedienung an einer Stelle. Die Anzeige liest ihn, der Ablauf aendert ihn.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "effekte.h"
#include "tastatur.h"
#include "version.h"
#include "wav.h"

enum class Zustand : uint8_t { BEREIT, AUFNAHME, ABSPIELEN };
enum class Seite : uint8_t {
  HAUPT, STIMME, SD, LISTE, AENDERN, TASTATUR, EINSTELLUNGEN, LAUTSTAERKE, WLAN, PASSWORT, UPDATE, BLUETOOTH
};
enum class UpdateStand : uint8_t { AKTUELL, NEU, VORAUS, FEHLER };  // VORAUS: neuer als GitHub

struct Modell {
  Zustand zustand = Zustand::BEREIT;
  Seite seite = Seite::HAUPT;
  size_t audioLen = 0;       // Laenge der geladenen Aufnahme, 0 = keine
  int auswahl = -1;          // geladene Aufnahme, Index in Speicher::aufnahmen, -1 = nicht gespeichert
  Effekt effekt = FX_NORMAL;
  float tempo = 1.0f;
  int lautstaerke = 8;       // 0..LAUTSTAERKE_MAX
  bool lautFenster = false;  // die Lautstaerke ist gerade ueber der Seite eingeblendet
  bool ueberBluetooth = false;  // die laufende Wiedergabe geht an den Bluetooth-Lautsprecher
  bool formatFrage = false;  // SD-Seite wartet auf die Bestaetigung zum Formatieren

  // Seite mit den Aufnahmen
  int listeAb = 0;           // erste sichtbare Zeile
  int markiert = -1;         // Index in Speicher::aufnahmen, wird erst beim Abspielen oder Verlassen geladen
  bool loeschFrage = false;  // wartet auf die Bestaetigung zum Loeschen
  NamensEingabe eingabe;     // Tastatur fuer den Namen

  // Einstellungen
  int wlanAb = 0;            // erste sichtbare Zeile der WLAN-Liste
  int wlanWahl = -1;         // angetipptes WLAN, Index in Netz::netze
  int btAb = 0;              // erste sichtbare Zeile der Bluetooth-Liste
  char passwort[PASSWORT_MAX + 1] = "";
  Ebene ebene = Ebene::KLEIN;  // was die Passwort-Tastatur gerade zeigt
  UpdateStand update = UpdateStand::AKTUELL;
  char neuerTag[TAG_LAENGE + 1] = "";  // neueste Version auf GitHub, leer = unbekannt
};
