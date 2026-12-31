// Bildschirmtastatur fuer Namen und WLAN-Passwoerter: Belegung und Eingaberegeln. Ohne Hardware, also testbar.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <string.h>
#include "wav.h"
#include "zeichen.h"

static constexpr int TASTEN_ZEILEN = 4;
static constexpr char TASTE_ZURUECK = '\b';

// Beide Tastaturen haben vier Ebenen. Alle zusammen enthalten jedes druckbare ASCII-Zeichen.
enum class Ebene : uint8_t { KLEIN, GROSS, ZIFFERN, ZEICHEN };

static inline bool istBuchstabenEbene(Ebene e) { return e == Ebene::KLEIN || e == Ebene::GROSS; }
static inline Ebene ebeneBuchstaben(Ebene e) { return e == Ebene::KLEIN ? Ebene::GROSS : Ebene::KLEIN; }
static inline Ebene ebeneZeichen(Ebene e) { return e == Ebene::ZIFFERN ? Ebene::ZEICHEN : Ebene::ZIFFERN; }

// Zeichen der Taste i, 0 = Feld ohne Taste. Die letzten beiden sind immer Leertaste und Loeschen.
static inline char taste(int i, int anzahl, const char* belegung) {
  if (i == anzahl - 1) return TASTE_ZURUECK;
  if (i == anzahl - 2) return ' ';
  return i < (int)strlen(belegung) ? belegung[i] : 0;
}

// ---------- Namen der Aufnahmen ----------

static constexpr int NAME_SPALTEN = 8, NAME_TASTEN = NAME_SPALTEN * TASTEN_ZEILEN;

// Hinten stehen die Umlaute und das Eszett in Latin-1, siehe zeichen.h
static inline char namenZeichen(int i, Ebene ebene) {
  return taste(i, NAME_TASTEN,
               ebene == Ebene::KLEIN     ? "abcdefghijklmnopqrstuvwxyz\xE4\xF6\xFC\xDF"
               : ebene == Ebene::GROSS   ? "ABCDEFGHIJKLMNOPQRSTUVWXYZ\xC4\xD6\xDC\xDF"
               : ebene == Ebene::ZIFFERN ? "1234567890.,:;!?\"'-_()+&@#=*/%"
                                         : "$<>[]{}\\^`|~");
}

// Der Name, der gerade getippt wird. Am Wortanfang schaltet die Tastatur selbst auf Grossbuchstaben und
// danach auf kleine. Wer von Hand umschaltet, behaelt seine Wahl bis zum naechsten Leerzeichen.
struct NamensEingabe {
  char text[NAME_LAENGE + 1] = "";
  Ebene ebene = Ebene::GROSS;
  bool vonHand = false;

  void beginnen(const char* name) {
    strcpy(text, name);
    ebene = Ebene::KLEIN;
    vonHand = false;
    ebeneAnpassen();
  }

  void tippen(char c) {
    const size_t n = strlen(text);
    if (c == TASTE_ZURUECK) {
      if (n) text[n - 1] = 0;
    } else {
      if (n == NAME_LAENGE || (c == ' ' && (!n || text[n - 1] == ' '))) return;
      text[n] = c;
      text[n + 1] = 0;
      if (c == ' ') vonHand = false;
    }
    ebeneAnpassen();
  }

  void buchstaben() {
    if (istBuchstabenEbene(ebene)) {
      ebene = ebeneBuchstaben(ebene);
      vonHand = true;
    } else {
      ebene = letzte;
      ebeneAnpassen();
    }
  }
  void zeichen() {
    if (istBuchstabenEbene(ebene)) letzte = ebene;
    ebene = ebeneZeichen(ebene);
  }

  // Ein Leerzeichen am Ende waere im Dateinamen nicht zu sehen
  void abschliessen() {
    for (size_t n = strlen(text); n && text[n - 1] == ' ';) text[--n] = 0;
  }

 private:
  Ebene letzte = Ebene::GROSS;  // Buchstabenebene, zu der es von den Zeichen zurueckgeht

  void ebeneAnpassen() {
    if (vonHand || !istBuchstabenEbene(ebene)) return;
    const size_t n = strlen(text);
    const uint8_t c = n ? (uint8_t)text[n - 1] : ' ';
    const bool imWort = isalnum(c) || istUmlaut(c) || c == '\'';
    ebene = imWort ? Ebene::KLEIN : Ebene::GROSS;
  }
};

// ---------- WLAN-Passwort ----------

static constexpr int TASTEN_SPALTEN = 7, TASTEN_ANZAHL = TASTEN_SPALTEN * TASTEN_ZEILEN;
static constexpr size_t PASSWORT_MIN = 8, PASSWORT_MAX = 63;  // so verlangt es WPA

static inline char passwortZeichen(int i, Ebene ebene) {
  return taste(i, TASTEN_ANZAHL,
               ebene == Ebene::KLEIN     ? "abcdefghijklmnopqrstuvwxyz"
               : ebene == Ebene::GROSS   ? "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
               : ebene == Ebene::ZIFFERN ? "1234567890.,-_!?@#&+*=/:()"
                                         : "\"$%';<>[\\]^`{|}~");
}

// Anders als bei Namen bleibt alles genau so, wie es getippt wurde
static inline void passwortEingeben(char (&passwort)[PASSWORT_MAX + 1], char c) {
  const size_t n = strlen(passwort);
  if (c == TASTE_ZURUECK) {
    if (n) passwort[n - 1] = 0;
  } else if (n < PASSWORT_MAX) {
    passwort[n] = c;
    passwort[n + 1] = 0;
  }
}
