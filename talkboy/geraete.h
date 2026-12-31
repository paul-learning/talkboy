// Liste der gefundenen Bluetooth-Geraete. Ohne Hardware, also testbar.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <algorithm>
#include <array>
#include <vector>
#include "wlan.h"

using BtAdresse = std::array<uint8_t, 6>;

struct BtGeraet {
  BtAdresse adresse{};
  char name[SSID_LAENGE + 1] = "";  // leer = noch unbekannt
  int signal = -127;                // dBm, naeher an 0 ist staerker
};

// Kopfhoerer und Lautsprecher melden sich als Audio-Geraet (Hauptklasse 4), Handys und Computer nicht
static inline bool istAudioGeraet(uint32_t klasse) { return ((klasse >> 8) & 0x1F) == 4; }

static inline BtGeraet* geraetFinden(std::vector<BtGeraet>& liste, const BtAdresse& adresse) {
  for (auto& g : liste) if (g.adresse == adresse) return &g;
  return nullptr;
}

static inline void geraetBenennen(BtGeraet& g, const char* name, size_t laenge) {
  laenge = std::min(laenge, SSID_LAENGE);
  if (laenge) snprintf(g.name, sizeof(g.name), "%.*s", (int)laenge, name);
}

// Ohne Namen bleibt nur die Adresse
static inline void geraetTitel(const BtGeraet& g, char (&s)[SSID_LAENGE + 1]) {
  const auto& a = g.adresse;
  if (g.name[0]) nameAnzeigen(g.name, s);
  else snprintf(s, sizeof(s), "%02X:%02X:%02X:%02X:%02X:%02X", a[0], a[1], a[2], a[3], a[4], a[5]);
}

// Das gemerkte Geraet steht immer oben, auch wenn es gerade aus ist. Danach das staerkste zuerst.
static inline void geraeteOrdnen(std::vector<BtGeraet>& liste, const BtGeraet* gemerkt) {
  std::stable_sort(liste.begin(), liste.end(), [](const BtGeraet& a, const BtGeraet& b) { return a.signal > b.signal; });
  if (!gemerkt) return;
  BtGeraet oben = *gemerkt;
  for (auto i = liste.begin(); i != liste.end(); ++i) {
    if (i->adresse != gemerkt->adresse) continue;
    oben = *i;
    if (!oben.name[0]) snprintf(oben.name, sizeof(oben.name), "%s", gemerkt->name);
    liste.erase(i);
    break;
  }
  liste.insert(liste.begin(), oben);
}
