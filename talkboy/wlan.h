// Liste der gefundenen WLANs. Ohne Hardware, also testbar.
#pragma once
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <vector>

static constexpr size_t SSID_LAENGE = 32;

struct WlanNetz {
  char name[SSID_LAENGE + 1] = "";
  int signal = -100;  // dBm, naeher an 0 ist staerker
  bool offen = false;
};

// Ein Name kommt oft mehrfach vor (Repeater), es zaehlt der staerkste. Danach steht der staerkste oben.
static inline void netzeOrdnen(std::vector<WlanNetz>& netze) {
  std::stable_sort(netze.begin(), netze.end(), [](const WlanNetz& a, const WlanNetz& b) { return a.signal > b.signal; });
  std::vector<WlanNetz> einmal;
  for (const auto& n : netze) {
    auto gleich = [&](const WlanNetz& e) { return !strcmp(e.name, n.name); };
    if (n.name[0] && std::none_of(einmal.begin(), einmal.end(), gleich)) einmal.push_back(n);
  }
  netze.swap(einmal);
}

static inline int signalBalken(int dbm) { return dbm >= -60 ? 4 : dbm >= -70 ? 3 : dbm >= -80 ? 2 : 1; }

// Die Schriften koennen nur ASCII: jedes andere Zeichen wird auf dem Bildschirm zu einem Fragezeichen
static inline void nameAnzeigen(const char* name, char (&s)[SSID_LAENGE + 1]) {
  size_t n = 0;
  for (; *name && n < SSID_LAENGE; ++name) {
    const unsigned char c = (unsigned char)*name;
    if ((c & 0xC0) == 0x80) continue;  // Folgebyte eines UTF-8-Zeichens
    s[n++] = c >= 0x20 && c <= 0x7E ? (char)c : '?';
  }
  s[n] = 0;
}
