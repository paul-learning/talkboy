// Zeichnet alles auf den Bildschirm. Aendert selbst nichts am Zustand.
// Feste Texte ohne Umlaute, weil die eingebauten Schriften keine haben. Namen von Aufnahmen: schrift.h
#pragma once
#include <M5Unified.h>
#include "bluetooth.h"
#include "layout.h"
#include "modell.h"
#include "netz.h"
#include "regler.h"
#include "schrift.h"
#include "speicher.h"
#include "tastatur.h"

static const char* const FX_NAME[FX_ANZAHL] = {"Normal", "Tief", "Hoch", "Robo", "Echo"};

static constexpr uint16_t farbe(uint32_t rgb) {
  return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}
static constexpr uint16_t C_BG = farbe(0x14171C), C_FELD = farbe(0x2A3038), C_TEXT = farbe(0xF2F4F7),
                          C_GRAU = farbe(0x9AA4B2), C_ROT = farbe(0xD92D35), C_ROTHELL = farbe(0xFF6B70),
                          C_GRUEN = farbe(0x1E9E54), C_GELB = farbe(0xFFC83D), C_BLAU = farbe(0x5AA9FF);

class Anzeige {
 public:
  Anzeige(const Modell& modell, const Speicher& speicher, const Netz& netz, const Bluetooth& bt, const char* version)
      : _m(modell), _sd(speicher), _netz(netz), _bt(bt), _version(version) {}

  void startbild() {
    M5.Display.fillScreen(C_BG);
    text("Talkboy", 160, 90, C_GELB, C_BG, &fonts::DejaVu40, middle_center);
    text(_version, 160, 130, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    text("Teste SD-Karte...", 160, 170, C_TEXT, C_BG, &fonts::DejaVu12, middle_center);
  }

  // Ganzer Bildschirm mit einem Satz, z. B. waehrend etwas laenger dauert
  void hinweis(const char* s) {
    M5.Display.fillScreen(C_BG);
    text(s, 160, 120, C_TEXT, C_BG, &fonts::DejaVu18, middle_center);
  }

  void seite() {
    switch (_m.seite) {
      case Seite::HAUPT: hauptseite(); break;
      case Seite::SD: sdSeite(); break;
      case Seite::LISTE: _m.loeschFrage ? loeschFrage() : listenSeite(); break;
      case Seite::TASTATUR: tastatur(); break;
      case Seite::EINSTELLUNGEN: einstellungen(); break;
      case Seite::WLAN: wlanSeite(); break;
      case Seite::PASSWORT: passwortSeite(); break;
      case Seite::UPDATE: updateSeite(); break;
      case Seite::BLUETOOTH: bluetoothSeite(); break;
    }
  }

  // Kurze Meldung an der Stelle, die auf der aktuellen Seite dafuer vorgesehen ist, nullptr raeumt sie weg
  void meldung(const char* s) {
    if (_m.seite == Seite::HAUPT) s ? infoText(s, C_GELB) : info();
    else if (_m.seite == Seite::LISTE && !_m.loeschFrage) listenKopf(s);
    else if (_m.seite == Seite::EINSTELLUNGEN) einstellungenKopf(s);
    else if (_m.seite == Seite::WLAN) wlanKopf(s);
    else if (_m.seite == Seite::BLUETOOTH) bluetoothKopf(s);
    else if (_m.seite == Seite::PASSWORT) s ? knopf(F_EINGABE, s, C_BG, C_GELB, &fonts::DejaVu18) : passwort();
  }

  // Lautsprecher verbunden oder getrennt
  void bluetoothStand() {
    if (_m.seite == Seite::HAUPT) lautstaerke();
    else if (_m.seite == Seite::EINSTELLUNGEN) bluetoothZustand();
    else if (_m.seite == Seite::BLUETOOTH) for (int i = 0; i < LISTE_ZEILEN; ++i) bluetoothZeile(i);
  }

  // Nach Start und Ende des Abspielens
  void abspielStand() {
    if (_m.seite == Seite::HAUPT) { info(); tasten(); }
    else if (_m.seite == Seite::LISTE) { listenZeile(_m.markiert); listenPlay(); }
  }

  void abspielFortschritt(float anteil) {
    if (_m.seite == Seite::HAUPT) { balken(anteil, C_GRUEN); return; }
    const int zeile = _m.markiert - _m.listeAb;
    if (_m.seite != Seite::LISTE || zeile < 0 || zeile >= LISTE_ZEILEN) return;
    const Feld f = listenFeld(zeile);
    M5.Display.fillRect(f.x + 8, f.y + f.h - 6, (int)(constrain(anteil, 0.0f, 1.0f) * (f.w - 16)), 4, C_GRUEN);
  }

  void hauptseite() {
    M5.Display.fillScreen(C_BG);
    kopf(); info(); effekte(); tempo(); lautstaerke(); tasten();
  }

  void kopf() {
    auto& d = M5.Display;
    d.fillRect(0, 0, BREITE, 30, C_BG);
    d.fillCircle(12, 15, 5, _sd.ok() ? C_GRUEN : C_ROT);
    text(_sd.ok() ? "SD ok" : "SD-Fehler", 21, 15, C_TEXT, C_BG, &fonts::DejaVu12, middle_left);
    knopf({F_LISTE.x, F_LISTE.y + 2, F_LISTE.w, F_LISTE.h - 3}, "Aufnahmen", C_FELD, _sd.listeOffen() ? C_TEXT : C_GRAU,
          &fonts::DejaVu12);
    zahnrad({F_EINSTELLUNGEN.x, F_EINSTELLUNGEN.y + 2, F_EINSTELLUNGEN.w, F_EINSTELLUNGEN.h - 3});
    int akku = M5.Power.getBatteryLevel();
    if (akku < 0) return;
    char s[16];
    snprintf(s, sizeof(s), "Akku %d%%", akku);
    text(s, 314, 15, C_GRAU, C_BG, &fonts::DejaVu12, middle_right);
  }

  void info() {
    char s[TITEL_PUFFER + 32];
    if (_m.audioLen == 0) {
      infoText(_m.auswahl < 0 ? "Noch keine Aufnahme" : "Datei nicht lesbar", C_GRAU);
    } else {
      float sek = (float)_m.audioLen / RATE;
      if (_m.auswahl >= 0) {
        char titel[TITEL_PUFFER], rest[32];
        _sd.aufnahmen[_m.auswahl].titel(titel, sizeof(titel));
        snprintf(rest, sizeof(rest), "%d/%d  %.1f s", _m.auswahl + 1, (int)_sd.aufnahmen.size(), sek);
        snprintf(s, sizeof(s), "%s  %s", titel, rest);
        if (breite(s, &NAMEN12) <= F_INFO.w) infoText(s, C_TEXT);
        else {  // lange Namen bekommen eine eigene Zeile
          infoText("", C_TEXT);
          gekuerzt(titel, 160, 41, F_INFO.w, C_TEXT, middle_center);
          text(rest, 160, 55, C_GRAU, C_GRAU, &NAMEN12, middle_center);
        }
      } else {
        snprintf(s, sizeof(s), "Nicht gespeichert, %.1f s", sek);
        infoText(s, C_TEXT);
      }
      balken(0, C_GRUEN);
    }
    bool zurueck = _m.auswahl > 0 || (_m.auswahl < 0 && !_sd.aufnahmen.empty());
    bool vor = _m.auswahl >= 0 && _m.auswahl + 1 < (int)_sd.aufnahmen.size();
    knopf(F_ZURUECK, "<", C_FELD, zurueck ? C_TEXT : C_BG, &fonts::DejaVu18);
    knopf(F_VOR, ">", C_FELD, vor ? C_TEXT : C_BG, &fonts::DejaVu18);
  }

  void infoText(const char* s, uint16_t farbe) {
    M5.Display.fillRect(F_INFO.x, F_INFO.y, F_INFO.w, F_INFO.h, C_BG);
    M5.Display.setClipRect(F_INFO.x, F_INFO.y, F_INFO.w, F_INFO.h);  // lange Namen nicht ueber die Pfeile
    text(s, 160, 48, farbe, C_BG, &NAMEN12, middle_center);
    M5.Display.clearClipRect();
  }

  void balken(float anteil, uint16_t farbe) {
    int w = (int)(constrain(anteil, 0.0f, 1.0f) * 200);
    M5.Display.fillRect(60, 62, w, 6, farbe);
    M5.Display.fillRect(60 + w, 62, 200 - w, 6, C_FELD);
  }

  void aufnahmeStand(float sekunden, int maximum, float pegel) {
    balken(pegel, C_ROT);
    char s[32];
    snprintf(s, sizeof(s), "  Aufnahme %.0f von %d s  ", sekunden, maximum);
    text(s, 160, 48, C_ROTHELL, C_BG, &fonts::DejaVu12, middle_center);
  }

  void effekte() {
    for (int i = 0; i < FX_ANZAHL; ++i) {
      bool an = _m.effekt == i;
      knopf(fxFeld(i), FX_NAME[i], an ? C_GELB : C_FELD, an ? C_BG : C_TEXT, &fonts::DejaVu12);
    }
  }

  void tempo() {
    auto& d = M5.Display;
    const int bahn = TEMPO_X1 - TEMPO_X0;
    auto zuX = [&](float t) { return TEMPO_X0 + (int)(anteilAusTempo(t) * bahn); };
    d.fillRect(F_TEMPO.x, F_TEMPO.y, F_TEMPO.w, F_TEMPO.h, C_BG);
    text("Tempo", 6, 138, C_GRAU, C_BG, &fonts::DejaVu12, middle_left);
    char s[12];
    snprintf(s, sizeof(s), "%.2fx", _m.tempo);
    text(s, 6, 156, C_TEXT, C_BG, &fonts::DejaVu12, middle_left);
    d.fillRoundRect(TEMPO_X0, TEMPO_Y - 3, bahn, 6, 3, C_FELD);
    d.fillRect(zuX(1.0f) - 1, TEMPO_Y - 10, 2, 20, C_GRAU);
    d.fillCircle(zuX(_m.tempo), TEMPO_Y, 12, C_GELB);
  }

  void lautstaerke() {
    knopf(F_LEISER, "-", C_FELD, _m.lautstaerke > 0 ? C_TEXT : C_BG, &fonts::DejaVu24);
    knopf(F_LAUTER, "+", C_FELD, _m.lautstaerke < LAUTSTAERKE_MAX ? C_TEXT : C_BG, &fonts::DejaVu24);
    const Feld& f = F_LAUTSTAERKE;
    M5.Display.fillRect(f.x, f.y, f.w, f.h, C_BG);
    text(_bt.verbunden() ? "BT" : "Vol", f.x + f.w / 2, 137, _bt.verbunden() ? C_BLAU : C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    char s[8];
    snprintf(s, sizeof(s), "%d", _m.lautstaerke);
    text(s, f.x + f.w / 2, 156, C_TEXT, C_BG, &fonts::DejaVu12, middle_center);
  }

  void tasten() {
    bool rec = _m.zustand == Zustand::AUFNAHME, play = _m.zustand == Zustand::ABSPIELEN;
    knopf(F_REC, rec ? "Loslassen" : "REC halten", rec ? C_ROTHELL : C_ROT, rec ? C_BG : C_TEXT, &fonts::DejaVu18);
    knopf(F_PLAY, play ? "STOPP" : "PLAY", play ? C_GELB : (_m.audioLen ? C_GRUEN : C_FELD), play ? C_BG : C_TEXT,
          &fonts::DejaVu18);
  }

  void karteAntwortet() { text("Karte antwortet, teste...", 10, 132, C_GELB, C_BG, &fonts::DejaVu12, top_left); }

  void sdAntwort() {
    static uint8_t punkte = 0;
    char s[48], v[8] = "?";
    if (_sd.diag.volt > 0) snprintf(v, sizeof(v), "%.1f V", _sd.diag.volt);
    punkte = (punkte + 1) % 4;
    snprintf(s, sizeof(s), "Antwort %02X %02X, Strom %s %.*s   ", _sd.diag.ruhe, _sd.diag.cmd0, v, punkte, "...");
    text(s, 10, 132, C_GRAU, C_BG, &fonts::DejaVu12, top_left);
  }

  void sdSeite() {
    auto& d = M5.Display;
    d.fillScreen(C_BG);
    text("SD-Karte", 10, 10, C_TEXT, C_BG, &fonts::DejaVu24, top_left);
    char s[48], s2[64], s3[48];
    const char* titel = "";
    const char* z[4] = {"", "", "", ""};
    snprintf(s, sizeof(s), "Groesse: %.1f GB", _sd.groesseGB);
    bool formatierbar = _sd.status == SdStatus::KEIN_FAT32;
    if (_m.formatFrage) {
      titel = "Wirklich formatieren?";
      z[0] = "Alles, was auf der Karte ist, wird"; z[1] = "geloescht. Dauert bis zu 3 Minuten.";
    } else switch (_sd.status) {
      case SdStatus::OK:
        titel = "Erkannt, alles in Ordnung";
        z[0] = s; snprintf(s3, sizeof(s3), "Schreiben und Lesen ok, %s MHz", TAKT_NAME[_sd.takt]); z[1] = s3;
        snprintf(s2, sizeof(s2), "Kartenname: %s", _sd.diag.name); z[2] = s2;
        break;
      case SdStatus::KEINE_KARTE:
        titel = "Keine Karte gefunden";
        z[0] = "Karte jetzt langsam raus und rein."; z[1] = "Ich suche dabei dauernd weiter.";
        z[3] = "Aufnehmen geht auch ohne Karte.";
        break;
      case SdStatus::KEIN_FAT32:
        titel = "Karte da, aber nicht in FAT32";
        z[0] = s; z[1] = "Der Talkboy kann sie formatieren."; z[2] = "Dabei wird sie geleert.";
        snprintf(s2, sizeof(s2), "Gefunden: %s", _sd.diag.format); z[3] = s2;
        break;
      case SdStatus::WACKLIG:
        titel = "Verbindung wackelt";
        z[0] = "Karte antwortet, aber mit Lesefehlern."; z[1] = "Rausnehmen, neu einstecken, testen.";
        z[2] = "Fehler bei 20/10/4/1/0.4 MHz:";
        snprintf(s2, sizeof(s2), "%d / %d / %d / %d / %d", _sd.diag.fehler[0], _sd.diag.fehler[1], _sd.diag.fehler[2],
                 _sd.diag.fehler[3], _sd.diag.fehler[4]);
        z[3] = s2;
        break;
      case SdStatus::STARTFEHLER:
        titel = "Karte da, startet aber nicht";
        z[0] = "Andere Karte testen. Bitte Foto von:";
        snprintf(s2, sizeof(s2), "%02X %02X %02X %02X %08X", _sd.diag.ruhe, _sd.diag.cmd0, _sd.diag.cmd8, _sd.diag.start,
                 (unsigned)_sd.diag.ocr);
        z[1] = s2; z[2] = _sd.diag.name;
        break;
      case SdStatus::SCHREIBFEHLER:
        titel = "Speichern klappt nicht";
        z[0] = s; z[1] = "Karte voll, schreibgeschuetzt"; z[2] = "oder defekt.";
        if (!_sd.aufnahmen.empty()) z[3] = "Unter Aufnahmen kannst du loeschen.";
        break;
    }
    if (_sd.formatFehler && !_m.formatFrage) titel = "Formatieren hat nicht geklappt";
    text(titel, 10, 50, _sd.ok() ? farbe(0x4CD486) : C_GELB, C_BG, &fonts::DejaVu18, top_left);
    for (int i = 0; i < 4; ++i) text(z[i], 10, 84 + i * 24, C_TEXT, C_BG, &fonts::DejaVu12, top_left);
    if (_sd.status == SdStatus::KEINE_KARTE) sdAntwort();
    if (_m.formatFrage) {
      knopf(F_SD_LINKS, "Abbrechen", C_FELD, C_TEXT, &fonts::DejaVu18);
      knopf(F_SD_RECHTS, "Ja, leeren", C_ROT, C_TEXT, &fonts::DejaVu18);
    } else {
      knopf(F_SD_LINKS, formatierbar ? "Formatieren" : "Neu testen", C_FELD, C_TEXT, &fonts::DejaVu18);
      knopf(F_SD_RECHTS, "Weiter", C_GRUEN, C_TEXT, &fonts::DejaVu18);
    }
  }

  // ---------- Seite mit den Aufnahmen ----------

  void listenSeite() {
    M5.Display.fillScreen(C_BG);
    listenKopf();
    if (_sd.aufnahmen.empty()) text("Noch keine Aufnahmen", 132, 108, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    for (int i = 0; i < LISTE_ZEILEN; ++i) listenZeile(_m.listeAb + i);
    pfeil(F_HOCH, -1, _m.listeAb > 0);
    pfeil(F_RUNTER, 1, _m.listeAb + LISTE_ZEILEN < (int)_sd.aufnahmen.size());
    listenTasten();
  }

  void listenKopf(const char* meldung = nullptr) {
    M5.Display.fillRect(F_LISTE_KOPF.x, F_LISTE_KOPF.y, F_LISTE_KOPF.w, F_LISTE_KOPF.h, C_BG);
    if (meldung) { text(meldung, 10, 15, C_GELB, C_BG, &fonts::DejaVu18, middle_left); return; }
    text("Aufnahmen", 10, 15, C_TEXT, C_BG, &fonts::DejaVu18, middle_left);
    const int anzahl = (int)_sd.aufnahmen.size();
    if (!anzahl) return;
    char s[40];
    snprintf(s, sizeof(s), "%d-%d von %d", _m.listeAb + 1, std::min(_m.listeAb + LISTE_ZEILEN, anzahl), anzahl);
    text(s, 314, 15, C_GRAU, C_BG, &fonts::DejaVu12, middle_right);
  }

  void listenZeile(int index) {
    const int zeile = index - _m.listeAb;
    if (index < 0 || index >= (int)_sd.aufnahmen.size() || zeile < 0 || zeile >= LISTE_ZEILEN) return;
    const Feld f = listenFeld(zeile);
    const bool an = index == _m.markiert;
    const uint16_t bg = an ? C_GELB : C_FELD;
    char titel[TITEL_PUFFER], s[20];
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    _sd.aufnahmen[index].titel(titel, sizeof(titel));
    snprintf(s, sizeof(s), "%.1f s", _sd.aufnahmen[index].sekunden());
    name(titel, f.x + 10, f.y + 16, f.w - 26 - breite(s, &fonts::DejaVu12), an ? C_BG : C_TEXT, middle_left);
    text(s, f.x + f.w - 8, f.y + 16, an ? C_BG : C_GRAU, bg, &fonts::DejaVu12, middle_right);
  }

  void listenPlay() {
    const bool play = _m.zustand == Zustand::ABSPIELEN, an = _m.markiert >= 0;
    knopf(F_L_PLAY, play ? "STOPP" : "PLAY", play ? C_GELB : an ? C_GRUEN : C_FELD, play || !an ? C_BG : C_TEXT,
          &fonts::DejaVu12);
  }

  void listenTasten() {
    const bool an = _m.markiert >= 0;
    knopf(F_L_ZURUECK, "Zurueck", C_FELD, C_TEXT, &fonts::DejaVu12);
    listenPlay();
    knopf(F_L_NAME, "Name", C_FELD, an ? C_TEXT : C_BG, &fonts::DejaVu12);
    knopf(F_L_LOESCHEN, "Loeschen", an ? C_ROT : C_FELD, an ? C_TEXT : C_BG, &fonts::DejaVu12);
  }

  void loeschFrage() {
    const Aufnahme& a = _sd.aufnahmen[_m.markiert];
    char s[TITEL_PUFFER], s2[48];
    a.titel(s, sizeof(s));
    snprintf(s2, sizeof(s2), "Aufnahme %u, %.1f s", a.nummer, a.sekunden());  // unterscheidet gleiche Namen
    M5.Display.fillScreen(C_BG);
    text("Wirklich loeschen?", 160, 50, C_GELB, C_BG, &fonts::DejaVu24, middle_center);
    name(s, 160, 100, 300, C_TEXT, middle_center);
    text(s2, 160, 135, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    knopf(F_LOESCHEN_JA, "Ja, loeschen", C_ROT, C_TEXT, &fonts::DejaVu18);
    knopf(F_LOESCHEN_NEIN, "Behalten", C_FELD, C_TEXT, &fonts::DejaVu18);
  }

  // ---------- Tastatur ----------

  void tastatur() {
    M5.Display.fillScreen(C_BG);
    eingabe();
    knopf(F_T_ABBRUCH, "Abbruch", C_FELD, C_TEXT, &fonts::DejaVu12);
    knopf(F_T_FERTIG, "Fertig", C_GRUEN, C_TEXT, &fonts::DejaVu12);
    namenTasten();
  }

  void namenTasten() {
    const Ebene e = _m.eingabe.ebene;
    tasten(NAME_TASTEN, NAME_SPALTEN, [&](int i) { return namenZeichen(i, e); });
    umschalter(e);
  }

  void eingabe() {
    knopf(F_EINGABE, "", C_TEXT, C_BG, &fonts::DejaVu18);
    getippt(_m.eingabe.text, strlen(_m.eingabe.text) < NAME_LAENGE);
  }

  // ---------- Einstellungen ----------

  void einstellungen() {
    M5.Display.fillScreen(C_BG);
    einstellungenKopf();
    const bool da = _netz.name[0];
    char s[SSID_LAENGE + 1];
    nameAnzeigen(_netz.name, s);
    text("WLAN", 10, 38, C_GRAU, C_BG, &fonts::DejaVu12, top_left);
    textBis(da ? s : "Nicht eingerichtet", 10, 66, F_E_WLAN.x - 16, C_TEXT, C_BG, da ? &fonts::DejaVu18 : &fonts::DejaVu12);
    knopf(F_E_WLAN, da ? "Aendern" : "Einrichten", da ? C_FELD : C_GRUEN, C_TEXT, &fonts::DejaVu12);
    bluetoothZustand();
    knopf(F_E_BLUETOOTH, _bt.gibtEs() ? "Aendern" : "Verbinden", _bt.gibtEs() ? C_FELD : C_GRUEN, C_TEXT, &fonts::DejaVu12);
    text("Version", 10, 142, C_GRAU, C_BG, &fonts::DejaVu12, top_left);
    text(_version, 10, 170, C_TEXT, C_BG, &fonts::DejaVu18, middle_left);
    knopf(F_E_UPDATE, "Update suchen", da ? C_GRUEN : C_FELD, da ? C_TEXT : C_GRAU, &fonts::DejaVu12);
    knopf(F_E_ZURUECK, "Zurueck", C_FELD, C_TEXT, &fonts::DejaVu18);
  }

  void bluetoothZustand() {
    M5.Display.fillRect(0, F_E_BLUETOOTH.y, F_E_BLUETOOTH.x - 4, F_E_BLUETOOTH.h, C_BG);
    const bool an = _bt.verbunden();
    text(an ? "Bluetooth: verbunden" : "Bluetooth", 10, 90, an ? C_BLAU : C_GRAU, C_BG, &fonts::DejaVu12, top_left);
    char s[SSID_LAENGE + 1];
    geraetTitel(_bt.gemerkt(), s);
    const bool da = _bt.gibtEs();
    textBis(da ? s : "Kein Lautsprecher", 10, 118, F_E_BLUETOOTH.x - 16, C_TEXT, C_BG, da ? &fonts::DejaVu18 : &fonts::DejaVu12);
  }

  void bluetoothSeite() {
    M5.Display.fillScreen(C_BG);
    bluetoothKopf();
    if (_bt.geraete.empty()) {
      text("Nichts gefunden. Lautsprecher", 132, 98, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
      text("in den Koppelmodus schalten.", 132, 118, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    }
    for (int i = 0; i < LISTE_ZEILEN; ++i) bluetoothZeile(i);
    pfeil(F_HOCH, -1, _m.btAb > 0);
    pfeil(F_RUNTER, 1, _m.btAb + LISTE_ZEILEN < (int)_bt.geraete.size());
    knopf(F_W_ZURUECK, "Zurueck", C_FELD, C_TEXT, &fonts::DejaVu12);
    knopf(F_W_SUCHEN, "Suchen", C_FELD, C_TEXT, &fonts::DejaVu12);
    knopf(F_W_VERGESSEN, "Vergessen", C_FELD, _bt.gibtEs() ? C_TEXT : C_BG, &fonts::DejaVu12);
  }

  void wlanSeite() {
    M5.Display.fillScreen(C_BG);
    wlanKopf();
    if (_netz.netze.empty()) text("Kein WLAN gefunden", 132, 108, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    for (int i = 0; i < LISTE_ZEILEN; ++i) wlanZeile(i);
    pfeil(F_HOCH, -1, _m.wlanAb > 0);
    pfeil(F_RUNTER, 1, _m.wlanAb + LISTE_ZEILEN < (int)_netz.netze.size());
    knopf(F_W_ZURUECK, "Zurueck", C_FELD, C_TEXT, &fonts::DejaVu12);
    knopf(F_W_SUCHEN, "Neu suchen", C_FELD, C_TEXT, &fonts::DejaVu12);
    knopf(F_W_VERGESSEN, "Vergessen", C_FELD, _netz.name[0] ? C_TEXT : C_BG, &fonts::DejaVu12);
  }

  void passwortSeite() {
    M5.Display.fillScreen(C_BG);
    passwort();
    tasten(TASTEN_ANZAHL, TASTEN_SPALTEN, [&](int i) { return passwortZeichen(i, _m.ebene); });
    knopf(F_T_ABBRUCH, "Abbruch", C_FELD, C_TEXT, &fonts::DejaVu12);
    umschalter(_m.ebene);
  }

  // Eingabefeld und "Fertig", das erst ab der Mindestlaenge gruen wird
  void passwort() {
    const Feld& f = F_EINGABE;
    knopf(f, "", C_TEXT, C_BG, &fonts::DejaVu18);
    if (_m.passwort[0]) {
      getippt(_m.passwort, true);
    } else {
      char name[SSID_LAENGE + 1], s[SSID_LAENGE + 16];
      nameAnzeigen(_netz.netze[_m.wlanWahl].name, name);
      snprintf(s, sizeof(s), "Passwort: %s", name);
      textBis(s, f.x + 8, f.y + f.h / 2, f.x + f.w - 8, C_FELD, C_TEXT, &fonts::DejaVu12);
    }
    const bool lang = strlen(_m.passwort) >= PASSWORT_MIN;
    knopf(F_T_FERTIG, "Fertig", lang ? C_GRUEN : C_FELD, lang ? C_TEXT : C_GRAU, &fonts::DejaVu12);
  }

  void updateSeite() {
    M5.Display.fillScreen(C_BG);
    text("Update", 10, 10, C_TEXT, C_BG, &fonts::DejaVu24, top_left);
    char version[TAG_LAENGE + 1], neu[48], alt[48];
    versionAusTag(_m.neuerTag, version);
    snprintf(neu, sizeof(neu), "%s ist da", version);
    snprintf(alt, sizeof(alt), "Installiert: %s", _version);
    const bool gibtEs = _m.update == UpdateStand::NEU, fehler = _m.update == UpdateStand::FEHLER,
               voraus = _m.update == UpdateStand::VORAUS;
    text(fehler ? _netz.fehler : gibtEs ? neu : voraus ? "Neuer als auf GitHub" : "Alles aktuell", 10, 50, fehler || gibtEs ? C_GELB : farbe(0x4CD486), C_BG,
         &fonts::DejaVu18, top_left);
    text(alt, 10, 84, C_TEXT, C_BG, &fonts::DejaVu12, top_left);
    if (gibtEs) text("Aufnahmen auf der SD-Karte bleiben.", 10, 108, C_TEXT, C_BG, &fonts::DejaVu12, top_left);
    if (_m.audioLen && _m.auswahl < 0 && !fehler && !voraus) {
      text("Achtung: Die letzte Aufnahme ist nicht", 10, 132, C_GELB, C_BG, &fonts::DejaVu12, top_left);
      text("gespeichert und geht dabei verloren.", 10, 152, C_GELB, C_BG, &fonts::DejaVu12, top_left);
    }
    knopf(F_SD_LINKS, "Zurueck", C_FELD, C_TEXT, &fonts::DejaVu18);
    if (voraus) return;  // sonst wuerde "Neu laden" eine aeltere Version holen
    knopf(F_SD_RECHTS, fehler ? "Nochmal" : gibtEs ? "Installieren" : "Neu laden", gibtEs ? C_GRUEN : C_FELD, C_TEXT,
          &fonts::DejaVu18);
  }

  void updateStart() {
    hinweis("Lade Update...");
    text("Bitte nicht ausschalten", 160, 190, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
    updateFortschritt(0);
  }

  void updateFortschritt(int prozent) {
    M5.Display.fillRect(40, 146, prozent * 240 / 100, 12, C_GRUEN);
    M5.Display.fillRect(40 + prozent * 240 / 100, 146, 240 - prozent * 240 / 100, 12, C_FELD);
  }

 private:
  const Modell& _m;
  const Speicher& _sd;
  const Netz& _netz;
  const Bluetooth& _bt;
  const char* _version;

  static void titel(const char* normal, const char* meldung) {
    M5.Display.fillRect(F_LISTE_KOPF.x, F_LISTE_KOPF.y, F_LISTE_KOPF.w, F_LISTE_KOPF.h, C_BG);
    text(meldung ? meldung : normal, 10, 15, meldung ? C_GELB : C_TEXT, C_BG, &fonts::DejaVu18, middle_left);
  }
  static void einstellungenKopf(const char* meldung = nullptr) { titel("Einstellungen", meldung); }
  static void wlanKopf(const char* meldung = nullptr) { titel("WLAN auswaehlen", meldung); }

  static void bluetoothKopf(const char* meldung = nullptr) { titel("Bluetooth-Lautsprecher", meldung); }

  void bluetoothZeile(int zeile) {
    const int index = _m.btAb + zeile;
    if (index >= (int)_bt.geraete.size()) return;
    const BtGeraet& g = _bt.geraete[index];
    const Feld f = listenFeld(zeile);
    const bool gemerkt = _bt.gibtEs() && g.adresse == _bt.gemerkt().adresse, an = gemerkt && _bt.verbunden();
    const uint16_t bg = an ? C_GELB : C_FELD, fg = an ? C_BG : C_TEXT;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    char s[SSID_LAENGE + 1];
    geraetTitel(g, s);
    textBis(s, f.x + 10, f.y + f.h / 2, f.x + f.w - (gemerkt ? 82 : 38), fg, bg, &fonts::DejaVu18);
    if (gemerkt) text(an ? "verbunden" : "getrennt", f.x + f.w - 8, f.y + f.h / 2, an ? C_BG : C_GRAU, bg, &fonts::DejaVu12, middle_right);
    else signal(f, g.signal, fg, C_BG);
  }

  // Vier Balken am rechten Rand einer Zeile
  static void signal(const Feld& f, int dbm, uint16_t an, uint16_t aus) {
    const int balken = signalBalken(dbm);
    for (int i = 0; i < 4; ++i) {
      const int h = 5 + i * 4;
      M5.Display.fillRect(f.x + f.w - 30 + i * 6, f.y + 26 - h, 4, h, i < balken ? an : aus);
    }
  }

  void wlanZeile(int zeile) {
    const int index = _m.wlanAb + zeile;
    if (index >= (int)_netz.netze.size()) return;
    const WlanNetz& n = _netz.netze[index];
    const Feld f = listenFeld(zeile);
    const bool an = !strcmp(n.name, _netz.name);
    const uint16_t bg = an ? C_GELB : C_FELD, fg = an ? C_BG : C_TEXT;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    char s[SSID_LAENGE + 1];
    nameAnzeigen(n.name, s);
    textBis(s, f.x + 10, f.y + f.h / 2, f.x + f.w - (n.offen ? 78 : 38), fg, bg, &fonts::DejaVu18);
    if (n.offen) text("offen", f.x + f.w - 36, f.y + f.h / 2, an ? C_BG : C_GRAU, bg, &fonts::DejaVu12, middle_right);
    signal(f, n.signal, fg, an ? farbe(0xC79A2A) : C_BG);
  }

  // Die Tasten beider Tastaturen. Felder ohne Taste werden leer, damit nichts von der Ebene davor stehen bleibt.
  template <typename Zeichen>
  static void tasten(int anzahl, int spalten, Zeichen zeichen) {
    for (int i = 0; i < anzahl; ++i) {
      const Feld f = tastenFeld(i, spalten);
      const char c = zeichen(i);
      if (!c) { M5.Display.fillRect(f.x, f.y, f.w, f.h, C_BG); continue; }
      const char latin1[2] = {c, 0};
      char s[4];
      alsUtf8(latin1, s, sizeof(s));
      if (c == TASTE_ZURUECK || c == ' ') knopf(f, c == ' ' ? "leer" : "<-", C_FELD, C_TEXT, &fonts::DejaVu12);
      else knopf(f, s, C_FELD, C_TEXT, &NAMEN18);
    }
  }

  static void umschalter(Ebene e) {
    knopf(F_T_BUCHSTABEN, e == Ebene::KLEIN ? "ABC" : "abc", C_FELD, C_TEXT, &fonts::DejaVu18);
    knopf(F_T_ZEICHEN, e == Ebene::ZIFFERN ? "$%<" : "123", C_FELD, C_TEXT, &fonts::DejaVu18);
  }

  // Text im Eingabefeld. Ist er zu lang, zeigt es sein Ende, denn dort wird getippt.
  static void getippt(const char* latin1, bool weiter) {
    const Feld& f = F_EINGABE;
    char s[(PASSWORT_MAX > NAME_LAENGE ? PASSWORT_MAX : NAME_LAENGE) * 2 + 2];
    for (;; ++latin1) {
      alsUtf8(latin1, s, sizeof(s) - 1);
      if (weiter) strcat(s, "_");
      if (!*latin1 || breite(s, &NAMEN18) <= f.w - 16) break;
    }
    text(s, f.x + 8, f.y + f.h / 2, C_BG, C_BG, &NAMEN18, middle_left);
  }

  static int breite(const char* s, const lgfx::IFont* f) {
    M5.Display.setFont(f);
    return M5.Display.textWidth(s);
  }

  // So viele Bytes von s passen in die Breite, ohne ein Zeichen zu zerteilen
  static size_t passt(const char* s, int platz) {
    char teil[TITEL_PUFFER];
    size_t gut = 0;
    for (size_t n = 1; n <= strlen(s) && n < sizeof(teil); ++n) {
      if (((uint8_t)s[n] & 0xC0) == 0x80) continue;
      memcpy(teil, s, n);
      teil[n] = 0;
      if (breite(teil, &NAMEN12) > platz) break;
      gut = n;
    }
    return gut;
  }

  // Eine Zeile in kleiner Schrift, zu lange enden mit "..."
  static void gekuerzt(const char* s, int x, int y, int platz, uint16_t fg, textdatum_t d) {
    char zeile[TITEL_PUFFER + 3];
    size_t n = passt(s, platz);
    const bool ganz = !s[n];
    if (!ganz) n = passt(s, platz - breite("...", &NAMEN12));
    snprintf(zeile, sizeof(zeile), "%.*s%s", (int)n, s, ganz ? "" : "...");
    text(zeile, x, y, fg, fg, &NAMEN12, d);
  }

  // Name einer Aufnahme: gross, wenn er passt, sonst klein, notfalls in zwei Zeilen um y herum.
  // Gleiche Farbe fuer Schrift und Grund heisst durchsichtig, sonst schnitte eine Zeile die andere an.
  static void name(const char* s, int x, int y, int platz, uint16_t fg, textdatum_t d) {
    if (breite(s, &NAMEN18) <= platz) { text(s, x, y, fg, fg, &NAMEN18, d); return; }
    size_t n = passt(s, platz);
    if (!s[n]) { text(s, x, y, fg, fg, &NAMEN12, d); return; }
    size_t wort = n;
    while (wort && s[wort] != ' ') --wort;  // lieber zwischen zwei Woertern trennen
    if (wort && passt(s + wort + 1, platz) == strlen(s + wort + 1)) n = wort;
    char zeile[TITEL_PUFFER];
    snprintf(zeile, sizeof(zeile), "%.*s", (int)n, s);
    text(zeile, x, y - 7, fg, fg, &NAMEN12, d);
    gekuerzt(s + n + (s[n] == ' '), x, y + 7, platz, fg, d);
  }

  static void zahnrad(const Feld& f) {
    auto& d = M5.Display;
    d.fillRoundRect(f.x, f.y, f.w, f.h, 8, C_FELD);
    const int x = f.x + f.w / 2, y = f.y + f.h / 2;
    for (int i = 0; i < 8; ++i) {
      const float w = i * (float)M_PI / 4;
      d.fillCircle(x + (int)lroundf(8 * cosf(w)), y + (int)lroundf(8 * sinf(w)), 2, C_TEXT);
    }
    d.fillCircle(x, y, 7, C_TEXT);
    d.fillCircle(x, y, 3, C_FELD);
  }

  // Linksbuendig und mittig zur Hoehe y, rechts bei xBis abgeschnitten
  static void textBis(const char* s, int x, int y, int xBis, uint16_t fg, uint16_t bg, const lgfx::IFont* f) {
    M5.Display.setClipRect(x, y - 14, xBis - x, 28);
    text(s, x, y, fg, bg, f, middle_left);
    M5.Display.clearClipRect();
  }

  static void text(const char* s, int x, int y, uint16_t fg, uint16_t bg, const lgfx::IFont* f, textdatum_t d) {
    M5.Display.setFont(f);
    M5.Display.setTextColor(fg, bg);
    M5.Display.setTextDatum(d);
    M5.Display.drawString(s, x, y);
  }

  // Knopf mit Dreieck nach oben (-1) oder unten (1)
  static void pfeil(const Feld& f, int richtung, bool an) {
    knopf(f, "", C_FELD, C_TEXT, &fonts::DejaVu12);
    const int x = f.x + f.w / 2, y = f.y + f.h / 2;
    M5.Display.fillTriangle(x - 12, y - 7 * richtung, x + 12, y - 7 * richtung, x, y + 7 * richtung, an ? C_TEXT : C_BG);
  }

  static void knopf(const Feld& f, const char* s, uint16_t bg, uint16_t fg, const lgfx::IFont* font) {
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    text(s, f.x + f.w / 2, f.y + f.h / 2, fg, bg, font, middle_center);
  }
};
