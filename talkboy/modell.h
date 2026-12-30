// Der gesamte Zustand der Bedienung an einer Stelle. Die Anzeige liest ihn, der Ablauf aendert ihn.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "effekte.h"

enum class Zustand : uint8_t { BEREIT, AUFNAHME, ABSPIELEN, SD_SEITE };

struct Modell {
  Zustand zustand = Zustand::BEREIT;
  size_t audioLen = 0;       // Laenge der geladenen Aufnahme, 0 = keine
  int auswahl = -1;          // Index in Speicher::nummern, -1 = nicht gespeichert
  Effekt effekt = FX_NORMAL;
  float tempo = 1.0f;
  int lautstaerke = 8;       // 0..LAUTSTAERKE_MAX
  bool formatFrage = false;  // SD-Seite wartet auf die Bestaetigung zum Formatieren
};
