// Bildschirmtastatur zum Benennen: Belegung und Eingaberegeln. Ohne Hardware, also testbar.
#pragma once
#include <ctype.h>
#include <string.h>
#include "wav.h"

static constexpr int TASTEN_SPALTEN = 7, TASTEN_ZEILEN = 4, TASTEN_ANZAHL = TASTEN_SPALTEN * TASTEN_ZEILEN;
static constexpr char TASTE_ZURUECK = '\b';

// Zeichen der Taste i, 0 = Feld ohne Taste. Alle Zeichen sind in Dateinamen erlaubt.
static inline char tastenZeichen(int i, bool ziffern) {
  if (i == TASTEN_ANZAHL - 1) return TASTE_ZURUECK;
  if (i == TASTEN_ANZAHL - 2) return ' ';
  const char* belegung = ziffern ? "1234567890-!&+()'_" : "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  return i < (int)strlen(belegung) ? belegung[i] : 0;
}

// Verarbeitet einen Tastendruck. Wortanfaenge werden gross geschrieben, der Rest klein.
static inline void tasteEingeben(char (&name)[NAME_LAENGE + 1], char c) {
  const size_t n = strlen(name);
  if (c == TASTE_ZURUECK) {
    if (n) name[n - 1] = 0;
    return;
  }
  const bool wortanfang = n == 0 || name[n - 1] == ' ';
  if (n == NAME_LAENGE || (c == ' ' && wortanfang)) return;
  name[n] = wortanfang ? c : (char)tolower((unsigned char)c);
  name[n + 1] = 0;
}

// Ein Leerzeichen am Ende waere im Dateinamen nicht zu sehen
static inline void eingabeAbschliessen(char* name) {
  for (size_t n = strlen(name); n && name[n - 1] == ' ';) name[--n] = 0;
}
