// Zeichen in Namen: im Geraet ein Byte je Zeichen (Latin-1), auf Karte und Bildschirm UTF-8. Ohne Hardware, also testbar.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Die Zeichen, die es ueber ASCII hinaus gibt: ae oe ue Ae Oe Ue ss
static constexpr const char* UMLAUTE_KLEIN = "\xE4\xF6\xFC\xDF";
static constexpr const char* UMLAUTE_GROSS = "\xC4\xD6\xDC";

static inline bool istUmlaut(uint16_t u) {
  return u >= 0x80 && u <= 0xFF && (strchr(UMLAUTE_KLEIN, (char)u) || strchr(UMLAUTE_GROSS, (char)u));
}
static inline bool imNamenErlaubt(uint16_t u) { return (u >= 0x20 && u <= 0x7E) || istUmlaut(u); }

// Diese Zeichen verbietet FAT32 in Dateinamen. Dort stehen stattdessen ihre breiten Zwillinge aus Unicode
// (U+FF01 bis U+FF5E), die auch am PC wie das Original aussehen.
static constexpr uint16_t ZWILLING = 0xFEE0;
static inline bool inDateinamenVerboten(uint16_t u) { return u && u < 0x80 && strchr("\\/:*?\"<>|", (char)u); }

// Wandelt in UTF-8 um. Was nicht mehr ganz hineinpasst, faellt weg.
static inline void alsUtf8(const char* latin1, char* s, size_t len, bool fuerDateinamen = false) {
  size_t n = 0;
  for (; *latin1; ++latin1) {
    uint16_t u = (uint8_t)*latin1;
    if (fuerDateinamen && inDateinamenVerboten(u)) u += ZWILLING;
    const size_t k = u < 0x80 ? 1 : u < 0x800 ? 2 : 3;
    if (n + k >= len) break;
    if (k == 1) s[n++] = (char)u;
    else {
      if (k == 2) s[n++] = (char)(0xC0 | u >> 6);
      else { s[n++] = (char)(0xE0 | u >> 12); s[n++] = (char)(0x80 | ((u >> 6) & 0x3F)); }
      s[n++] = (char)(0x80 | (u & 0x3F));
    }
  }
  s[n] = 0;
}

// Holt das naechste Zeichen aus UTF-8 und rueckt p weiter. 0, wenn dort keins steht, das in Namen vorkommt.
static inline char ausDateinamen(const char*& p) {
  const auto folge = [&](int i) { return (uint16_t)(((uint8_t)p[i] & 0xC0) == 0x80 ? (uint8_t)p[i] & 0x3F : 0xFFFF); };
  const uint8_t c = (uint8_t)*p;
  uint16_t u = 0;
  if (c < 0x80) { u = c; p += c ? 1 : 0; }
  else if ((c & 0xE0) == 0xC0) {
    const uint16_t a = folge(1);
    if (a == 0xFFFF) return 0;
    u = (uint16_t)((c & 0x1F) << 6 | a);
    if (!istUmlaut(u)) return 0;
    p += 2;
  } else if ((c & 0xF0) == 0xE0) {
    const uint16_t a = folge(1), b = a == 0xFFFF ? a : folge(2);
    if (b == 0xFFFF) return 0;
    u = (uint16_t)(((c & 0x0F) << 12 | a << 6 | b) - ZWILLING);
    if (!inDateinamenVerboten(u)) return 0;
    p += 3;
  }
  return imNamenErlaubt(u) ? (char)u : 0;
}
