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

static inline void dateiname(uint16_t nummer, char* s, size_t len) { snprintf(s, len, "A%04u.wav", nummer); }

// Liefert die Nummer oder 0, wenn die Datei keine Talkboy-Aufnahme ist
static inline uint16_t nummerAusDateiname(const char* name) {
  unsigned nr = 0;
  char soll[16];
  if (sscanf(name, "A%4u.wav", &nr) != 1 || nr == 0) return 0;
  dateiname((uint16_t)nr, soll, sizeof(soll));
  return strcmp(name, soll) ? 0 : (uint16_t)nr;
}
