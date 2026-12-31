// Rechenregeln der Bedienung: Tempo, Lautstaerke, Effektwahl, Blaettern in der Liste. Ohne Hardware, also testbar.
#pragma once
#include <math.h>
#include <stdint.h>
#include "effekte.h"

static constexpr float TEMPO_MIN = 0.5f, TEMPO_MAX = 2.0f;
static constexpr int LAUTSTAERKE_MAX = 10;

// anteil 0..1 auf dem Schieber. Die Mitte ist normales Tempo und rastet ein.
static inline float tempoAusAnteil(float anteil) {
  anteil = anteil < 0 ? 0 : anteil > 1 ? 1 : anteil;
  float t = TEMPO_MIN * powf(TEMPO_MAX / TEMPO_MIN, anteil);
  return fabsf(t - 1.0f) < 0.06f ? 1.0f : t;
}

static inline float anteilAusTempo(float tempo) {
  return log2f(tempo / TEMPO_MIN) / log2f(TEMPO_MAX / TEMPO_MIN);
}

static inline int lauter(int stufe, int schritt) {
  int neu = stufe + schritt;
  return neu < 0 ? 0 : neu > LAUTSTAERKE_MAX ? LAUTSTAERKE_MAX : neu;
}

// Wert fuer M5.Speaker.setVolume (0..255)
static inline uint8_t lautsprecherWert(int stufe) { return (uint8_t)(stufe * 255 / LAUTSTAERKE_MAX); }

// Faktor 0..1 fuer den Bluetooth-Lautsprecher, mit derselben Kurve wie bei M5.Speaker
static inline float bluetoothPegel(int stufe) {
  const float a = (float)stufe / LAUTSTAERKE_MAX;
  return a * a;
}

static inline Effekt naechsterEffekt(Effekt e) { return (Effekt)((e + 1) % FX_ANZAHL); }

// Erste sichtbare Zeile der Liste, damit der Eintrag index zu sehen ist
static inline int listenAnfang(int index, int zeilen) { return index < 0 ? 0 : index / zeilen * zeilen; }

// Eine Bildschirmseite vor oder zurueck, bleibt an den Enden stehen
static inline int listeBlaettern(int anfang, int schritt, int zeilen, int anzahl) {
  int neu = anfang + schritt * zeilen;
  return neu < 0 || neu >= anzahl ? anfang : neu;
}

// Wo ein Eintrag steht, nachdem ein anderer geloescht wurde. -1, wenn er selbst weg ist.
static inline int indexNachLoeschen(int index, int geloescht) {
  return index == geloescht ? -1 : index > geloescht ? index - 1 : index;
}
