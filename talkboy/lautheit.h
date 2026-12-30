// Holt mehr Lautstaerke aus dem kleinen Lautsprecher:
// 1. Baesse absenken, die er ohnehin nicht wiedergibt und die nur Kraft kosten
// 2. leise Stellen anheben, sehr leise (Rauschen) aber in Ruhe lassen
// 3. Spitzen weich begrenzen
#pragma once
#include <math.h>
#include "effekte.h"

class Lautheit {
 public:
  // M5Unified verdoppelt den Pegel bei voller Lautstaerke etwa (16 * 2 * 255^4 / 2^36 = 1.97).
  // Mit halbem Pegel nutzt Stufe 10 den Verstaerker genau aus, ohne zu verzerren.
  static constexpr float PEGEL = 0.5f;

  void start() { *this = Lautheit(); }

  // Ein- und Ausgang -1..1, der Ausgang bleibt innerhalb von +-PEGEL
  float verarbeite(float x) {
    x = hochpass(x);
    float a = fabsf(x);
    _huelle += (a > _huelle ? ANSTIEG : ABFALL) * (a - _huelle);
    if (--_zaehler <= 0) {  // die teure Potenz reicht alle 16 Werte
      _zaehler = 16;
      _ziel = verstaerkung(_huelle);
    }
    _gain += 0.05f * (_ziel - _gain);
    return weichBegrenzen(x * _gain, KNIE) * PEGEL;
  }

  void verarbeiteBlock(int16_t* d, size_t n) {
    for (size_t i = 0; i < n; ++i) d[i] = (int16_t)(verarbeite(d[i] / 32768.0f) * 32767.0f);
  }

  static float verstaerkung(float huelle) {
    if (huelle < RAUSCHEN) return MAX_GAIN * huelle / RAUSCHEN;  // leises Rauschen nicht aufblasen
    float g = ANTRIEB * powf(huelle, -STAERKE);
    return g < MAX_GAIN ? g : MAX_GAIN;
  }

 private:
  // Mehr ANTRIEB macht lauter, aber auch verzerrter. 1.3 haelt einen lauten Dauerton bei
  // hoechstens etwa 12 % Klirrfaktor, uebliche Sprache liegt darunter. Der Test passt darauf auf.
  static constexpr float ANTRIEB = 1.3f;
  static constexpr float STAERKE = 0.8f;    // 0 = Unterschiede bleiben, 1 = alles gleich laut
  static constexpr float KNIE = 0.85f;
  static constexpr float MAX_GAIN = 6.0f;
  static constexpr float RAUSCHEN = 0.03f;  // darunter wird immer weniger angehoben
  static constexpr float ANSTIEG = 1.0f / (0.002f * RATE);  // 2 ms
  static constexpr float ABFALL = 1.0f / (0.080f * RATE);   // 80 ms

  float _huelle = 0, _gain = 1, _ziel = 1;
  int _zaehler = 0;
  float _x1 = 0, _x2 = 0, _y1 = 0, _y2 = 0;

  // Butterworth-Hochpass 2. Ordnung, 250 Hz bei 16 kHz
  float hochpass(float x) {
    constexpr float B = 0.93293216f, A1 = -1.86136115f, A2 = 0.87036748f;
    float y = B * (x - 2 * _x1 + _x2) - A1 * _y1 - A2 * _y2;
    _x2 = _x1; _x1 = x;
    _y2 = _y1; _y1 = y;
    return y;
  }
};
