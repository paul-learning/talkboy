// Wo was auf dem Bildschirm (320 x 240) liegt. Anzeige und Touch benutzen dieselben Felder.
#pragma once
#include "effekte.h"
#include "tastatur.h"

struct Feld {
  int x, y, w, h;
  constexpr bool trifft(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

static constexpr int BREITE = 320, HOEHE = 240;

// Hauptseite
static constexpr Feld F_SD{0, 0, 88, 30};
static constexpr Feld F_LISTE{92, 0, 94, 30};  // Knopf "Aufnahmen"
static constexpr Feld F_EINSTELLUNGEN{190, 0, 42, 30};  // Knopf mit dem Zahnrad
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

// SD-Seite und Rueckfragen
static constexpr Feld F_SD_LINKS{4, 190, 154, 46};
static constexpr Feld F_SD_RECHTS{162, 190, 154, 46};

// Seite mit den Aufnahmen
static constexpr int LISTE_ZEILEN = 4;
static constexpr Feld F_LISTE_KOPF{0, 0, 320, 30};
static constexpr Feld listenFeld(int i) { return {4, 32 + i * 38, 256, 36}; }
static constexpr Feld F_HOCH{266, 32, 50, 74};
static constexpr Feld F_RUNTER{266, 108, 50, 74};
static constexpr Feld F_L_ZURUECK{4, 188, 75, 48};
static constexpr Feld F_L_PLAY{83, 188, 75, 48};
static constexpr Feld F_L_NAME{162, 188, 75, 48};
static constexpr Feld F_L_LOESCHEN{241, 188, 75, 48};
// "Ja" liegt links, weit weg von "Loeschen", damit ein Doppeltipp nichts loescht
static constexpr Feld F_LOESCHEN_JA = F_SD_LINKS, F_LOESCHEN_NEIN = F_SD_RECHTS;

// Tastatur
static constexpr Feld F_EINGABE{4, 2, 312, 34};
static constexpr Feld tastenFeld(int i) {
  return {4 + (i % TASTEN_SPALTEN) * 45, 40 + (i / TASTEN_SPALTEN) * 37, 42, 35};
}
static constexpr Feld F_T_ABBRUCH{4, 190, 100, 46};
static constexpr Feld F_T_ZIFFERN{110, 190, 100, 46};
static constexpr Feld F_T_FERTIG{216, 190, 100, 46};

// Passwort: dieselben Tasten, aber vier Knoepfe darunter
static constexpr Feld F_P_ABBRUCH{4, 190, 75, 46};
static constexpr Feld F_P_BUCHSTABEN{83, 190, 75, 46};
static constexpr Feld F_P_ZEICHEN{162, 190, 75, 46};
static constexpr Feld F_P_FERTIG{241, 190, 75, 46};

// Einstellungen
static constexpr Feld F_E_WLAN{192, 34, 124, 46};
static constexpr Feld F_E_BLUETOOTH{192, 86, 124, 46};
static constexpr Feld F_E_UPDATE{192, 138, 124, 46};
static constexpr Feld F_E_ZURUECK = F_SD_LINKS;

// Auswahl von WLAN und Bluetooth: Liste wie bei den Aufnahmen
static constexpr Feld F_W_ZURUECK{4, 188, 100, 48};
static constexpr Feld F_W_SUCHEN{110, 188, 100, 48};
static constexpr Feld F_W_VERGESSEN{216, 188, 100, 48};
