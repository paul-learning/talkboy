// Klang-Teil des Talkboys. Enthaelt nichts Core2-Spezifisches,
// damit er sich auch am Computer testen laesst.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static constexpr int RATE = 16000;  // Abtastrate in Hz

enum Effekt : uint8_t { FX_NORMAL, FX_TIEF, FX_HOCH, FX_ROBOTER, FX_ECHO, FX_ANZAHL };

// Begrenzt weich statt hart zu uebersteuern. Ein- und Ausgang: -1..1
// Bis zum Knie bleibt der Ton unveraendert.
static inline float weichBegrenzen(float x, float knie = 0.7f) {
  float a = fabsf(x);
  if (a <= knie) return x;
  float t = (a - knie) / (1.0f - knie);
  a = knie + (1.0f - knie) * t / (1.0f + t);
  return x < 0 ? -a : a;
}

// Macht eine frische Aufnahme gleichmaessig laut, entfernt Brummen und Knackser.
static void aufnahmeAufbereiten(int16_t* d, size_t n) {
  if (n == 0) return;
  // Hochpass bei ca. 80 Hz
  const float r = 1.0f - 2.0f * (float)M_PI * 80.0f / RATE;
  float x1 = d[0], y1 = 0;
  static uint32_t hist[256];
  memset(hist, 0, sizeof(hist));
  for (size_t i = 0; i < n; ++i) {
    float x = d[i];
    float y = x - x1 + r * y1;
    x1 = x; y1 = y;
    if (y > 32767) y = 32767;
    if (y < -32767) y = -32767;
    d[i] = (int16_t)y;
    if (i > RATE / 20) hist[abs((int)d[i]) >> 7]++;
  }
  // Lautstaerke am 99,8-%-Wert messen, damit ein einzelner Knackser nicht zaehlt
  uint32_t rest = n / 500, summe = 0;
  int b = 255;
  for (; b > 0; --b) { summe += hist[b]; if (summe > rest) break; }
  float gain = 0.75f * 32768.0f / ((b + 1) * 128.0f);
  if (gain > 12.0f) gain = 12.0f;
  if (gain < 1.0f) gain = 1.0f;
  const size_t blende = RATE / 40;  // 25 ms ein- und ausblenden
  for (size_t i = 0; i < n; ++i) {
    float g = gain;
    if (i < blende) g *= (float)i / blende;
    if (n - 1 - i < blende) g *= (float)(n - 1 - i) / blende;
    d[i] = (int16_t)(weichBegrenzen(d[i] / 32768.0f * g) * 32767.0f);
  }
}

class Abspieler {
 public:
  float tempo = 1.0f;          // 0.5 = halb so schnell und tiefer, wie beim Tonband
  Effekt effekt = FX_NORMAL;   // beides darf waehrend des Abspielens wechseln

  void start(const int16_t* daten, size_t laenge) {
    _d = daten; _n = laenge; _pos = 0; _frac = 0; _nachklang = -1;
    _phase = 0; _ringPhase = 0; _w = 0;
    memset(_shift, 0, sizeof(_shift));
    memset(_echo, 0, sizeof(_echo));
    memset(_kamm, 0, sizeof(_kamm));
    _ePos = _kPos = 0;
  }

  size_t position() const { return _pos < _n ? _pos : _n; }

  // Fuellt out mit n Werten. Liefert false, wenn alles (samt Nachklang) vorbei ist.
  bool fuelle(int16_t* out, size_t n) {
    if (_nachklang == 0) return false;
    const float t = tempo;
    const Effekt fx = effekt;
    for (size_t i = 0; i < n; ++i) {
      float x = quelle(t);
      if (_nachklang > 0) --_nachklang;
      switch (fx) {
        case FX_TIEF:    x = tonhoehe(x, 0.72f); break;
        case FX_HOCH:    x = tonhoehe(x, 1.55f); break;
        case FX_ROBOTER: x = roboter(x); break;
        case FX_ECHO:    x = echo(x); break;
        default: break;
      }
      out[i] = (int16_t)(weichBegrenzen(x) * 32767.0f);
    }
    return true;
  }

 private:
  static constexpr int FENSTER = 960;        // 60 ms, Laenge der Schnipsel beim Tonhoehenwechsel
  static constexpr int SHIFT_LEN = 1024;     // Zweierpotenz
  static constexpr int ECHO_LEN = RATE * 28 / 100;
  static constexpr int KAMM_LEN = RATE / 110;

  const int16_t* _d = nullptr;
  size_t _n = 0, _pos = 0;
  float _frac = 0;
  int _nachklang = -1;
  float _shift[SHIFT_LEN];
  int _w = 0;
  float _phase = 0, _ringPhase = 0;
  int16_t _echo[ECHO_LEN];
  float _kamm[KAMM_LEN];
  int _ePos = 0, _kPos = 0;

  float quelle(float schritt) {
    if (_pos + 1 >= _n) {
      if (_nachklang < 0) _nachklang = (effekt == FX_ECHO) ? RATE * 3 / 2 : RATE / 10;
      return 0;
    }
    float x = _d[_pos] + (_d[_pos + 1] - _d[_pos]) * _frac;
    _frac += schritt;
    int g = (int)_frac;
    _pos += g; _frac -= g;
    return x / 32768.0f;
  }

  float abgriff(float verz) const {
    int i = (int)verz;
    float f = verz - i;
    float a = _shift[(_w - 1 - i) & (SHIFT_LEN - 1)];
    float b = _shift[(_w - 2 - i) & (SHIFT_LEN - 1)];
    return a + (b - a) * f;
  }

  // Tonhoehe aendern, ohne die Dauer zu aendern: zwei ueberblendete Lesekoepfe
  float tonhoehe(float x, float faktor) {
    _shift[_w] = x;
    _w = (_w + 1) & (SHIFT_LEN - 1);
    _phase += (1.0f - faktor) / FENSTER;
    if (_phase >= 1.0f) _phase -= 1.0f;
    if (_phase < 0.0f) _phase += 1.0f;
    float p2 = _phase + 0.5f;
    if (p2 >= 1.0f) p2 -= 1.0f;
    float g1 = 1.0f - fabsf(2.0f * _phase - 1.0f);
    g1 = g1 * g1 * (3.0f - 2.0f * g1);
    return abgriff(_phase * FENSTER) * g1 + abgriff(p2 * FENSTER) * (1.0f - g1);
  }

  float roboter(float x) {
    float k = x + 0.72f * _kamm[_kPos];
    _kamm[_kPos] = k;
    if (++_kPos >= KAMM_LEN) _kPos = 0;
    _ringPhase += 55.0f / RATE;
    if (_ringPhase >= 1.0f) _ringPhase -= 1.0f;
    float ring = 1.0f - 4.0f * fabsf(_ringPhase - 0.5f);  // Dreieck -1..1
    return k * 0.6f * (0.45f + 0.55f * ring);
  }

  float echo(float x) {
    float alt = _echo[_ePos] / 32768.0f;
    _echo[_ePos] = (int16_t)(weichBegrenzen(x * 0.8f + alt * 0.5f) * 32767.0f);
    if (++_ePos >= ECHO_LEN) _ePos = 0;
    return x * 0.8f + alt * 0.6f;
  }
};
