// Tests fuer alles, was ohne Core2 laeuft: Klang, Dateiformat, Bedienregeln, Bildschirmaufteilung.
// Start: make -C tests
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <initializer_list>
#include <utility>
#include <vector>
#include "../talkboy/effekte.h"
#include "../talkboy/lautheit.h"
#include "../talkboy/layout.h"
#include "../talkboy/regler.h"
#include "../talkboy/wav.h"

static int fehler = 0, geprueft = 0;
#define PRUEFE(bedingung, ...)                                       \
  do {                                                               \
    ++geprueft;                                                      \
    if (!(bedingung)) {                                              \
      ++fehler;                                                      \
      printf("FEHLER %s:%d: %s  ", __FILE__, __LINE__, #bedingung);  \
      printf(__VA_ARGS__);                                           \
      printf("\n");                                                  \
    }                                                                \
  } while (0)

using Ton = std::vector<int16_t>;

static Ton summton(float hz, float sekunden, float pegel, int obertoene = 1) {
  Ton d((size_t)(RATE * sekunden));
  for (size_t i = 0; i < d.size(); ++i) {
    double s = 0;
    for (int h = 1; h <= obertoene; ++h) s += sin(2 * M_PI * hz * h * i / RATE) / h;
    d[i] = (int16_t)(s * pegel * 32767 / (obertoene > 1 ? 2 : 1));
  }
  return d;
}

static Ton spiele(const Ton& ein, Effekt e, float tempo) {
  static Abspieler p;
  p.effekt = e;
  p.tempo = tempo;
  p.start(ein.data(), ein.size());
  Ton aus;
  int16_t block[256];
  while (p.fuelle(block, 256) && aus.size() < RATE * 60u) aus.insert(aus.end(), block, block + 256);
  return aus;
}

static double effektivwert(const Ton& d, size_t von = 0, size_t bis = SIZE_MAX) {
  bis = std::min(bis, d.size());
  double s = 0;
  for (size_t i = von; i < bis; ++i) s += (double)d[i] * d[i];
  return bis > von ? sqrt(s / (bis - von)) / 32768 : 0;
}

static int spitze(const Ton& d) {
  int m = 0;
  for (int v : d) m = std::max(m, abs(v));
  return m;
}

// Grundton per Autokorrelation
static float grundton(const Ton& d, size_t ab) {
  const int N = 4000;
  double best = 0;
  int bei = 0;
  for (int l = RATE / 700; l < RATE / 60; ++l) {
    double s = 0;
    for (int i = 0; i < N; ++i) s += (double)d[ab + i] * d[ab + i + l];
    if (s > best * 1.03) { best = s; bei = l; }
  }
  return bei ? (float)RATE / bei : 0;
}

// Anteil von allem, was nicht der Sinus selbst ist
static double klirrfaktor(const Ton& d, float hz) {
  double a = 0, b = 0, e = 0;
  const size_t n = RATE, ab = d.size() - n;  // die letzte Sekunde, eingeschwungen
  for (size_t i = ab; i < d.size(); ++i) {
    double w = 2 * M_PI * hz * i / RATE;
    a += d[i] * sin(w); b += d[i] * cos(w); e += (double)d[i] * d[i];
  }
  double ton = 2 * (a * a + b * b) / n;
  return sqrt(fabs(e - ton) / ton);
}

static bool nahe(float a, float b, float anteil) { return fabsf(a - b) <= b * anteil; }

static void testEffekte() {
  const Ton stimme = summton(220, 2, 0.6f, 7);
  float f = grundton(spiele(stimme, FX_NORMAL, 1), 6000);
  PRUEFE(nahe(f, 220, 0.03f), "%.0f Hz", f);
  f = grundton(spiele(stimme, FX_TIEF, 1), 6000);
  PRUEFE(nahe(f, 220 * 0.72f, 0.05f), "%.0f Hz", f);
  f = grundton(spiele(stimme, FX_HOCH, 1), 6000);
  PRUEFE(nahe(f, 220 * 1.55f, 0.05f), "%.0f Hz", f);
  f = grundton(spiele(stimme, FX_NORMAL, 2), 6000);
  PRUEFE(nahe(f, 440, 0.03f), "%.0f Hz", f);

  // Tonhoehe aendern darf die Dauer nicht aendern, das Tempo schon
  for (Effekt e : {FX_NORMAL, FX_TIEF, FX_HOCH, FX_ROBOTER}) {
    float s = spiele(stimme, e, 1).size() / (float)RATE;
    PRUEFE(s > 2.0f && s < 2.2f, "Effekt %d: %.2f s", e, s);
    s = spiele(stimme, e, 0.5f).size() / (float)RATE;
    PRUEFE(s > 4.0f && s < 4.2f, "Effekt %d halbes Tempo: %.2f s", e, s);
  }
  Ton echo = spiele(stimme, FX_ECHO, 1);
  PRUEFE(effektivwert(echo, RATE * 2 + RATE / 10, RATE * 2 + RATE / 2) > 0.02, "Echo klingt nicht nach");

  // Randfaelle: leer, ein Wert, Stille
  for (size_t n : {(size_t)0, (size_t)1, (size_t)100}) {
    for (int e = 0; e < FX_ANZAHL; ++e) {
      Ton aus = spiele(Ton(n, 0), (Effekt)e, 1);
      PRUEFE(aus.size() < RATE * 2u && spitze(aus) == 0, "n=%zu Effekt %d", n, e);
    }
  }
}

static void testAufbereiten() {
  Ton leise = summton(300, 1, 0.08f);
  for (auto& v : leise) v += 1500;  // Gleichanteil vom Mikrofon
  leise[100] = 30000;               // Einschaltknacks
  aufnahmeAufbereiten(leise.data(), leise.size());
  double mittel = 0;
  for (int v : leise) mittel += v;
  mittel /= leise.size();
  PRUEFE(fabs(mittel) < 50, "Gleichanteil %.0f", mittel);
  double e = effektivwert(leise, RATE / 4, RATE * 3 / 4);
  PRUEFE(e > 0.4 && e < 0.7, "Pegel %.2f", e);
  PRUEFE(abs(leise.front()) < 50 && abs(leise.back()) < 50, "Raender nicht ausgeblendet");
  aufnahmeAufbereiten(nullptr, 0);
}

static void testLautheit() {
  auto lauter1 = [](Ton d) {
    static Lautheit l;
    l.start();
    l.verarbeiteBlock(d.data(), d.size());
    return d;
  };
  // Bezug: gleicher Pegel am Verstaerker ohne Bearbeitung
  auto gewinn = [&](const Ton& d) { return effektivwert(lauter1(d), RATE / 2) / (effektivwert(d, RATE / 2) * Lautheit::PEGEL); };

  double leise = gewinn(summton(800, 1, 0.1f)), laut = gewinn(summton(800, 1, 0.8f));
  PRUEFE(leise > 3, "leise Stellen nur x%.1f", leise);
  PRUEFE(laut > 1 && laut < leise, "laute Stellen x%.1f", laut);
  double bass = gewinn(summton(80, 1, 0.1f));
  PRUEFE(bass < leise / 4, "Bass x%.1f", bass);
  double rauschen = gewinn(summton(800, 1, 0.003f));  // etwa -50 dB
  PRUEFE(rauschen < 1, "Rauschen x%.1f", rauschen);
  double k = klirrfaktor(lauter1(summton(500, 2, 0.35f)), 500);
  PRUEFE(k < 0.08, "Klirrfaktor mittel %.0f %%", k * 100);
  k = klirrfaktor(lauter1(summton(500, 2, 0.75f)), 500);
  PRUEFE(k < 0.13, "Klirrfaktor laut %.0f %%", k * 100);
  int s = spitze(lauter1(summton(800, 1, 1.0f)));
  PRUEFE(s <= 32767 * Lautheit::PEGEL + 1, "Spitze %d", s);
  PRUEFE(spitze(lauter1(Ton(RATE, 0))) == 0, "Stille bleibt still");
}

static void testWav() {
  uint8_t k[WAV_KOPF];
  wavKopfSchreiben(k, 32000);
  const uint8_t soll[WAV_KOPF] = {'R', 'I', 'F', 'F', 0x24, 0x7D, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                  16, 0, 0, 0, 1, 0, 1, 0, 0x80, 0x3E, 0, 0, 0, 0x7D, 0, 0, 2, 0, 16, 0,
                                  'd', 'a', 't', 'a', 0, 0x7D, 0, 0};
  PRUEFE(!memcmp(k, soll, WAV_KOPF), "Kopf weicht ab");
  PRUEFE(wavKopfPasst(k), "eigener Kopf abgelehnt");
  for (int i : {0, 22, 24, 34, 36}) {  // RIFF, Kanaele, Abtastrate, Bits, data
    uint8_t falsch[WAV_KOPF];
    memcpy(falsch, k, WAV_KOPF);
    falsch[i] ^= 3;
    PRUEFE(!wavKopfPasst(falsch), "falsches Byte %d angenommen", i);
  }
  char name[16];
  for (int nr : {1, 42, 9999}) {
    dateiname(nr, name, sizeof(name));
    PRUEFE(nummerAusDateiname(name) == nr, "%s", name);
  }
  for (const char* n : {"", "A0000.wav", "A1.wav", "A0001.wav.bak", "test.tmp", "._A0001.wav", "B0001.wav"})
    PRUEFE(nummerAusDateiname(n) == 0, "'%s' angenommen", n);
}

static void testRegler() {
  PRUEFE(tempoAusAnteil(0) == TEMPO_MIN && tempoAusAnteil(-1) == TEMPO_MIN, "unteres Ende");
  PRUEFE(nahe(tempoAusAnteil(1), TEMPO_MAX, 0.001f) && nahe(tempoAusAnteil(9), TEMPO_MAX, 0.001f), "oberes Ende");
  PRUEFE(tempoAusAnteil(0.5f) == 1.0f && tempoAusAnteil(0.52f) == 1.0f, "Mitte rastet nicht ein");
  for (float a : {0.0f, 0.2f, 0.8f, 1.0f}) PRUEFE(fabsf(anteilAusTempo(tempoAusAnteil(a)) - a) < 0.001f, "%.1f", a);
  PRUEFE(lauter(LAUTSTAERKE_MAX, 1) == LAUTSTAERKE_MAX && lauter(0, -1) == 0 && lauter(5, 1) == 6, "Grenzen");
  PRUEFE(lautsprecherWert(0) == 0 && lautsprecherWert(LAUTSTAERKE_MAX) == 255, "Lautsprecherwert");
  Effekt e = FX_NORMAL;
  for (int i = 0; i < FX_ANZAHL; ++i) {
    PRUEFE(e == i, "Reihenfolge");
    e = naechsterEffekt(e);
  }
  PRUEFE(e == FX_NORMAL, "Runde schliesst sich nicht");
}

static void testLayout() {
  std::vector<Feld> haupt = {F_SD, F_ZURUECK, F_INFO, F_VOR, F_TEMPO, F_LEISER, F_LAUTSTAERKE, F_LAUTER, F_REC, F_PLAY};
  for (int i = 0; i < FX_ANZAHL; ++i) haupt.push_back(fxFeld(i));
  for (const auto& seite : {haupt, std::vector<Feld>{F_SD_LINKS, F_SD_RECHTS}}) {
    for (size_t i = 0; i < seite.size(); ++i) {
      const Feld& a = seite[i];
      PRUEFE(a.x >= 0 && a.y >= 0 && a.x + a.w <= BREITE && a.y + a.h <= HOEHE, "Feld %zu ragt hinaus", i);
      for (size_t j = i + 1; j < seite.size(); ++j) {
        const Feld& b = seite[j];
        bool frei = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
        PRUEFE(frei, "Felder %zu und %zu ueberlappen", i, j);
      }
    }
  }
  // Lautstaerke: Trefferflaeche deckt die Taste ab, ist gross genug und stoert keine Nachbarn
  for (auto [taste, flaeche] : {std::pair<Feld, Feld>{F_LEISER, T_LEISER}, {F_LAUTER, T_LAUTER}}) {
    PRUEFE(flaeche.trifft(taste.x, taste.y) && flaeche.trifft(taste.x + taste.w - 1, taste.y + taste.h - 1), "Taste");
    PRUEFE(flaeche.w >= 48 && flaeche.h >= 48, "%d x %d", flaeche.w, flaeche.h);
    PRUEFE(flaeche.x >= F_TEMPO.x + F_TEMPO.w && flaeche.y >= fxFeld(0).y + fxFeld(0).h &&
           flaeche.y + flaeche.h <= F_PLAY.y && flaeche.x + flaeche.w <= BREITE, "Nachbarn");
  }
  PRUEFE(T_LEISER.x + T_LEISER.w <= T_LAUTER.x, "Lautstaerke-Flaechen ueberlappen");
  PRUEFE(F_TEMPO.trifft(TEMPO_X0, TEMPO_Y) && F_TEMPO.trifft(TEMPO_X1, TEMPO_Y), "Schieber liegt ausserhalb");
}

int main() {
  testEffekte();
  testAufbereiten();
  testLautheit();
  testWav();
  testRegler();
  testLayout();
  printf("%d Pruefungen, %d Fehler\n", geprueft, fehler);
  return fehler ? 1 : 0;
}
