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
static constexpr Feld F_NAME{4, 4, 248, 48};  // aktuelle Aufnahme, oeffnet die Liste
static constexpr Feld F_EINSTELLUNGEN{258, 4, 58, 48};  // Knopf mit dem Zahnrad
static constexpr Feld F_STIMME{4, 58, 96, 74};
static constexpr Feld F_TEMPO{106, 58, 210, 74};
static constexpr Feld F_REC{4, 138, 154, 98};
static constexpr Feld F_PLAY{162, 138, 154, 98};

// Bahn des Tempo-Schiebers innerhalb von F_TEMPO
static constexpr int TEMPO_X0 = 130, TEMPO_X1 = 292, TEMPO_Y = 106, TEMPO_KNOPF = 17;

// Erscheint kurz ueber der Seite, wenn die Kreise die Lautstaerke aendern
static constexpr Feld F_LAUT_FENSTER{30, 62, 260, 112};

// Auswahl der Stimme
static constexpr Feld stimmenFeld(int i) { return {4 + (i % 3) * 106, 4 + (i / 3) * 90, 100, 86}; }
static constexpr Feld F_S_PLAY = stimmenFeld(5);
static constexpr Feld F_S_ZURUECK{4, 186, 312, 50};

// SD-Seite und Rueckfragen
static constexpr Feld F_SD_LINKS{4, 190, 154, 46};
static constexpr Feld F_SD_RECHTS{162, 190, 154, 46};

// Listen von WLAN und Bluetooth
static constexpr int LISTE_ZEILEN = 4;
static constexpr Feld F_LISTE_KOPF{0, 0, 320, 30};
static constexpr Feld listenFeld(int i) { return {4, 32 + i * 38, 256, 36}; }
static constexpr Feld F_HOCH{266, 32, 50, 74};
static constexpr Feld F_RUNTER{266, 108, 50, 74};

// Seite mit den Aufnahmen: groessere Zeilen, dafuer ohne Kopf
static constexpr int AUFNAHMEN_ZEILEN = 3;
static constexpr Feld aufnahmenFeld(int i) { return {4, 4 + i * 59, 250, 55}; }
static constexpr Feld F_L_HOCH{260, 4, 56, 84};
static constexpr Feld F_L_RUNTER{260, 93, 56, 84};
static constexpr Feld F_L_ZURUECK{4, 184, 100, 52};
static constexpr Feld F_L_PLAY{110, 184, 100, 52};
static constexpr Feld F_L_AENDERN{216, 184, 100, 52};
static constexpr Feld F_L_MELDUNG{4, 184, 312, 52};  // verdeckt kurz die Tasten

// Aufnahme aendern
static constexpr Feld F_A_KOPF{4, 4, 312, 52};
static constexpr Feld F_A_NAME{4, 62, 312, 54};
static constexpr Feld F_A_LOESCHEN{4, 122, 312, 54};
static constexpr Feld F_A_ZURUECK{4, 186, 312, 50};
// "Ja" liegt ganz unten, nicht dort, wo eben "Loeschen" war, damit ein Doppeltipp nichts loescht
static constexpr Feld F_LOESCHEN_JA = F_SD_LINKS, F_LOESCHEN_NEIN = F_SD_RECHTS;

// Tastatur fuer Namen und Passwort
static constexpr Feld F_EINGABE{4, 2, 312, 34};
static constexpr Feld tastenFeld(int i, int spalten) {
  return {4 + (i % spalten) * (315 / spalten), 40 + (i / spalten) * 37, 315 / spalten - 3, 35};
}
static constexpr Feld F_T_ABBRUCH{4, 190, 75, 46};
static constexpr Feld F_T_BUCHSTABEN{83, 190, 75, 46};
static constexpr Feld F_T_ZEICHEN{162, 190, 75, 46};
static constexpr Feld F_T_FERTIG{241, 190, 75, 46};

// Einstellungen
static constexpr Feld F_E_LAUT{4, 36, 154, 68};
static constexpr Feld F_E_BLUETOOTH{162, 36, 154, 68};
static constexpr Feld F_E_WLAN{4, 110, 154, 68};
static constexpr Feld F_E_UPDATE{162, 110, 154, 68};
static constexpr Feld F_E_SD{4, 184, 154, 52};
static constexpr Feld F_E_ZURUECK{162, 184, 154, 52};

// Lautstaerke
static constexpr Feld F_V_STAND{30, 40, 260, 80};
static constexpr Feld F_V_LEISER{4, 126, 154, 52};
static constexpr Feld F_V_LAUTER{162, 126, 154, 52};
static constexpr Feld F_V_ZURUECK{4, 184, 154, 52};
static constexpr Feld F_V_PLAY{162, 184, 154, 52};

// Auswahl von WLAN und Bluetooth: Liste wie bei den Aufnahmen
static constexpr Feld F_W_ZURUECK{4, 188, 100, 48};
static constexpr Feld F_W_SUCHEN{110, 188, 100, 48};
static constexpr Feld F_W_VERGESSEN{216, 188, 100, 48};
