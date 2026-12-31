// WAV-Kopf und Dateinamen der Aufnahmen. Ohne Hardware, also testbar.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "effekte.h"

static constexpr size_t WAV_KOPF = 44;
static constexpr uint16_t MAX_NUMMER = 9999;

// Kopf fuer 16 kHz, mono, 16 Bit
static inline void wavKopfSchreiben(uint8_t* k, uint32_t datenBytes) {
  auto u32 = [&](int o, uint32_t v) { for (int i = 0; i < 4; ++i) k[o + i] = (uint8_t)(v >> (8 * i)); };
  auto u16 = [&](int o, uint16_t v) { k[o] = (uint8_t)v; k[o + 1] = (uint8_t)(v >> 8); };
  memcpy(k, "RIFF", 4); u32(4, 36 + datenBytes); memcpy(k + 8, "WAVEfmt ", 8);
  u32(16, 16); u16(20, 1); u16(22, 1); u32(24, RATE); u32(28, RATE * 2); u16(32, 2); u16(34, 16);
  memcpy(k + 36, "data", 4); u32(40, datenBytes);
}

// Nur Dateien, die der Talkboy selbst geschrieben hat
static inline bool wavKopfPasst(const uint8_t* k) {
  uint8_t soll[WAV_KOPF];
  wavKopfSchreiben(soll, 0);
  return !memcmp(k, soll, 4) && !memcmp(k + 8, soll + 8, 32);  // Laengenfelder duerfen abweichen
}

// Eine Aufnahme auf der Karte. Die Nummer bleibt immer im Dateinamen, der Name ist freiwillig:
// "A0007.wav" oder "A0007 Oma.wav"
static constexpr size_t NAME_LAENGE = 12;
struct Aufnahme {
  uint16_t nummer = 0;
  char name[NAME_LAENGE + 1] = "";
  uint32_t bytes = 0;  // Groesse der Datei

  float sekunden() const { return bytes > WAV_KOPF ? (float)(bytes - WAV_KOPF) / (RATE * 2) : 0; }
  // So heisst die Aufnahme auf dem Bildschirm
  void titel(char* s, size_t len) const {
    if (name[0]) snprintf(s, len, "%s", name);
    else snprintf(s, len, "Aufnahme %u", nummer);
  }
};

static inline void dateiname(const Aufnahme& a, char* s, size_t len) {
  snprintf(s, len, a.name[0] ? "A%04u %s.wav" : "A%04u%s.wav", a.nummer, a.name);
}

// Liest Nummer und Name. false, wenn die Datei keine Talkboy-Aufnahme ist
// oder der Bildschirm ihren Namen nicht darstellen kann.
static inline bool dateinameLesen(const char* datei, Aufnahme& a) {
  const size_t len = strlen(datei);
  if (len < 9 || datei[0] != 'A' || strcmp(datei + len - 4, ".wav")) return false;
  unsigned nr = 0;
  for (int i = 1; i <= 4; ++i) {
    if (datei[i] < '0' || datei[i] > '9') return false;
    nr = nr * 10 + (datei[i] - '0');
  }
  const char* name = datei + 5;
  size_t n = len - 9;
  if (n) {
    if (*name++ != ' ') return false;
    --n;
    if (!n || n > NAME_LAENGE || name[0] == ' ' || name[n - 1] == ' ') return false;
    for (size_t i = 0; i < n; ++i)
      if (name[i] < 0x20 || name[i] > 0x7E) return false;
  }
  if (!nr) return false;
  a.nummer = (uint16_t)nr;
  memcpy(a.name, name, n);
  a.name[n] = 0;
  return true;
}
