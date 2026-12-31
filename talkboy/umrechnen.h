// Ton fuer Bluetooth: von 16 kHz auf 44,1 kHz umrechnen und zwischenspeichern. Ohne Hardware, also testbar.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <mutex>
#include "effekte.h"

static constexpr int BT_RATE = 44100;

// Rechnet Block fuer Block um und merkt sich dazwischen die letzten vier Werte
class Umrechner {
 public:
  // So viele Werte kommen aus n Eingangswerten hoechstens heraus
  static constexpr size_t maximum(size_t n) { return (n * ZU + VON - 1) / VON + 1; }

  void start() { *this = Umrechner(); }

  size_t rechne(const int16_t* ein, size_t n, int16_t* aus) {
    size_t m = 0;
    for (size_t i = 0; i < n; ++i) {
      _a = _b; _b = _c; _c = _d; _d = ein[i];
      for (; _phase < ZU; _phase += VON) aus[m++] = zwischen((float)_phase / ZU);
      _phase -= ZU;
    }
    return m;
  }

 private:
  static constexpr int VON = 160, ZU = 441;  // 16000 : 44100
  static_assert(RATE / VON == BT_RATE / ZU && RATE % VON == 0 && BT_RATE % ZU == 0, "Verhaeltnis passt nicht");
  float _a = 0, _b = 0, _c = 0, _d = 0;
  int _phase = 0;

  // Weiche Kurve durch _b (t = 0) und _c (t = 1)
  int16_t zwischen(float t) const {
    const float y = _b + 0.5f * t * (_c - _a + t * (2 * _a - 5 * _b + 4 * _c - _d + t * (3 * (_b - _c) + _d - _a)));
    return (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
  }
};

// Ringpuffer zwischen Hauptschleife (schreibt) und Bluetooth (liest)
class Tonpuffer {
 public:
  void einrichten(int16_t* speicher, size_t groesse) { _d = speicher; _groesse = groesse; }

  size_t frei() { std::lock_guard<std::mutex> l(_m); return _groesse - _n; }
  bool leer() { std::lock_guard<std::mutex> l(_m); return !_n; }
  void leeren() { std::lock_guard<std::mutex> l(_m); _n = 0; }

  // Schreibt alles oder nichts
  bool schreibe(const int16_t* d, size_t n) {
    std::lock_guard<std::mutex> l(_m);
    if (n > _groesse - _n) return false;
    const size_t ende = (_ab + _n) % _groesse, erst = std::min(n, _groesse - ende);
    memcpy(_d + ende, d, erst * 2);
    memcpy(_d, d + erst, (n - erst) * 2);
    _n += n;
    return true;
  }

  size_t lies(int16_t* d, size_t n) {
    std::lock_guard<std::mutex> l(_m);
    n = std::min(n, _n);
    if (!n) return 0;
    const size_t erst = std::min(n, _groesse - _ab);
    memcpy(d, _d + _ab, erst * 2);
    memcpy(d + erst, _d, (n - erst) * 2);
    _ab = (_ab + n) % _groesse;
    _n -= n;
    return n;
  }

 private:
  std::mutex _m;
  int16_t* _d = nullptr;
  size_t _groesse = 0, _ab = 0, _n = 0;
};
