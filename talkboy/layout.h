// Wo was auf dem Bildschirm (320 x 240) liegt. Anzeige und Touch benutzen dieselben Felder.
#pragma once
#include "effekte.h"

struct Feld {
  int x, y, w, h;
  constexpr bool trifft(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

static constexpr int BREITE = 320, HOEHE = 240;

// Hauptseite
static constexpr Feld F_SD{0, 0, 200, 30};
static constexpr Feld F_ZURUECK{4, 34, 48, 38};
static constexpr Feld F_INFO{56, 34, 208, 38};
static constexpr Feld F_VOR{268, 34, 48, 38};
static constexpr Feld F_TEMPO{0, 124, 200, 46};
static constexpr Feld F_LEISER{206, 126, 38, 42};
static constexpr Feld F_LAUTSTAERKE{244, 126, 34, 42};
static constexpr Feld F_LAUTER{278, 126, 38, 42};
// Trefferflaechen der Lautstaerke, groesser als die gezeichneten Tasten
static constexpr Feld T_LEISER{202, 122, 58, 50};
static constexpr Feld T_LAUTER{260, 122, 60, 50};
static constexpr Feld F_REC{4, 174, 154, 62};
static constexpr Feld F_PLAY{162, 174, 154, 62};
static constexpr Feld fxFeld(int i) { return {4 + i * 63, 78, 60, 42}; }

// Bahn des Tempo-Schiebers innerhalb von F_TEMPO
static constexpr int TEMPO_X0 = 68, TEMPO_X1 = 184, TEMPO_Y = 147;

// SD-Seite
static constexpr Feld F_SD_LINKS{4, 190, 154, 46};
static constexpr Feld F_SD_RECHTS{162, 190, 154, 46};
