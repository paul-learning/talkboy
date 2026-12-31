// Versionen vergleichen: "Test 5" in der Firmware, "test-5" als Tag auf GitHub. Ohne Hardware, also testbar.
#pragma once
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static constexpr size_t TAG_LAENGE = 20;

// Holt den Tag aus der Adresse ".../releases/tag/test-5". false, wenn keiner darin steht.
static inline bool tagAusAdresse(const char* adresse, char (&tag)[TAG_LAENGE + 1]) {
  static constexpr const char* DAVOR = "/releases/tag/";
  const char* p = strstr(adresse, DAVOR);
  if (!p) return false;
  p += strlen(DAVOR);
  const size_t n = strlen(p);
  if (!n || n > TAG_LAENGE) return false;
  for (size_t i = 0; i < n; ++i)
    if (!isalnum((unsigned char)p[i]) && p[i] != '-' && p[i] != '.') return false;
  strcpy(tag, p);
  return true;
}

// "test-5" wird zu "Test 5"
static inline void versionAusTag(const char* tag, char (&version)[TAG_LAENGE + 1]) {
  snprintf(version, sizeof(version), "%s", tag);
  version[0] = (char)toupper((unsigned char)version[0]);
  for (char* p = version; *p; ++p)
    if (*p == '-') *p = ' ';
}

// Vergleicht die Nummer am Ende. Heisst die Reihe anders ("Fassung 1" statt "Test 9"), gilt sie als neuer.
static inline bool istNeuer(const char* version, const char* installiert) {
  auto nummerAb = [](const char* s) {
    size_t n = strlen(s);
    while (n && isdigit((unsigned char)s[n - 1])) --n;
    return n;
  };
  const size_t a = nummerAb(version), b = nummerAb(installiert);
  if (a != b || strncmp(version, installiert, a)) return true;
  return atoi(version + a) > atoi(installiert + b);
}
