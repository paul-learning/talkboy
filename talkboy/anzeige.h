// Zeichnet alles auf den Bildschirm. Aendert selbst nichts am Zustand.
// Umlaute gibt es nur in NAMEN12 und NAMEN18, siehe schrift.h. Die groesseren Schriften haben keine.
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
                          C_GRUEN = farbe(0x1E9E54), C_GELB = farbe(0xFFC83D), C_BLAU = farbe(0x5AA9FF),
                          C_BAHN = farbe(0x4A5360);
static constexpr int AKKU_SCHWACH = 20;  // Prozent

class Anzeige {
 public:
  Anzeige(const Modell& modell, const Speicher& speicher, const Netz& netz, const Bluetooth& bt, const char* version)
      : _m(modell), _sd(speicher), _netz(netz), _bt(bt), _version(version) {}

  // Wird beim Neuzeichnen einer Seite zwischendurch aufgerufen, damit der Ton dabei nicht aussetzt
  void (*nebenbei)() = nullptr;

  void startbild() {
    M5.Display.fillScreen(C_BG);
    text("Talkboy", 160, 90, C_GELB, C_BG, &fonts::DejaVu40, middle_center);
    text(_version, 160, 130, C_GRAU, C_BG, &NAMEN12, middle_center);
    text("Teste SD-Karte...", 160, 170, C_TEXT, C_BG, &NAMEN12, middle_center);
  }

  // Ganzer Bildschirm mit einem Satz, z. B. waehrend etwas laenger dauert
  void hinweis(const char* s) {
    M5.Display.fillScreen(C_BG);
    text(s, 160, 120, C_TEXT, C_BG, &NAMEN18, middle_center);
  }

  void seite() {
    switch (_m.seite) {
      case Seite::HAUPT: hauptseite(); break;
      case Seite::STIMME: stimmenSeite(); break;
      case Seite::SD: sdSeite(); break;
      case Seite::LISTE: _m.loeschFrage ? loeschFrage() : listenSeite(); break;
      case Seite::AENDERN: aendernSeite(); break;
      case Seite::TASTATUR: tastatur(); break;
      case Seite::EINSTELLUNGEN: einstellungen(); break;
      case Seite::LAUTSTAERKE: lautstaerkeSeite(); break;
      case Seite::WLAN: wlanSeite(); break;
      case Seite::PASSWORT: passwortSeite(); break;
      case Seite::UPDATE: updateSeite(); break;
      case Seite::BLUETOOTH: bluetoothSeite(); break;
    }
  }

  // Kurze Meldung an der Stelle, die auf der aktuellen Seite dafuer vorgesehen ist, nullptr raeumt sie weg
  void meldung(const char* s) {
    if (_m.seite == Seite::HAUPT) s ? infoText(s, C_GELB) : info();
    else if (_m.seite == Seite::LISTE && !_m.loeschFrage) listenMeldung(s);
    else if (_m.seite == Seite::STIMME) s ? knopf(F_S_ZURUECK, s, C_BG, C_GELB, &NAMEN18) : zurueck(F_S_ZURUECK);
    else if (_m.seite == Seite::LAUTSTAERKE) lautstaerkeKopf(s);
    else if (_m.seite == Seite::EINSTELLUNGEN) einstellungenKopf(s);
    else if (_m.seite == Seite::WLAN) wlanKopf(s);
    else if (_m.seite == Seite::BLUETOOTH) bluetoothKopf(s);
    else if (_m.seite == Seite::PASSWORT) s ? knopf(F_EINGABE, s, C_BG, C_GELB, &NAMEN18) : passwort();
  }

  // Lautsprecher verbunden oder getrennt
  void bluetoothStand() {
    if (_m.lautFenster) return;  // danach wird ohnehin alles neu gezeichnet
    if (_m.seite == Seite::LAUTSTAERKE) lautstaerkeKopf();
    else if (_m.seite == Seite::EINSTELLUNGEN) bluetoothKachel();
    else if (_m.seite == Seite::BLUETOOTH) for (int i = 0; i < LISTE_ZEILEN; ++i) bluetoothZeile(i);
  }

  // Nach Start und Ende des Abspielens
  void abspielStand() {
    if (_m.lautFenster) return;
    if (_m.seite == Seite::HAUPT) { info(); tasten(); }
    else if (_m.seite == Seite::STIMME) playKnopf(F_S_PLAY, _m.audioLen);
    else if (_m.seite == Seite::LAUTSTAERKE) playKnopf(F_V_PLAY, _m.audioLen);
    else if (_m.seite == Seite::LISTE) { listenZeile(_m.markiert); listenPlay(); }
  }

  void abspielFortschritt(float anteil) {
    if (_m.lautFenster) return;
    if (_m.seite == Seite::HAUPT) { balken(anteil, C_GRUEN); return; }
    const int zeile = _m.markiert - _m.listeAb;
    if (_m.seite != Seite::LISTE || zeile < 0 || zeile >= AUFNAHMEN_ZEILEN) return;
    const Feld f = aufnahmenFeld(zeile);
    M5.Display.fillRect(f.x + 8, f.y + f.h - 7, (int)(constrain(anteil, 0.0f, 1.0f) * (f.w - 16)), 4, C_GRUEN);
  }

  // ---------- Hauptseite ----------

  void hauptseite() {
    leeren();
    _akku = schwacherAkku();
    einstellungenKnopf(); info(); stimme(); tempo(); tasten();
  }

  // Der Akku steht nur auf der Hauptseite, wenn er fast leer ist
  void akku() {
    const int jetzt = schwacherAkku();
    if (_m.seite != Seite::HAUPT || _m.lautFenster || jetzt == _akku) return;
    _akku = jetzt;
    einstellungenKnopf();
    info();
  }

  // Zahnrad, mit rotem Punkt, wenn dahinter etwas nicht stimmt
  void einstellungenKnopf() {
    zahnrad(F_EINSTELLUNGEN);
    if (!_sd.ok() || _akku >= 0) M5.Display.fillCircle(F_EINSTELLUNGEN.x + F_EINSTELLUNGEN.w - 9, F_EINSTELLUNGEN.y + 9, 5, C_ROTHELL);
  }

  void info() {
    const Feld& f = F_NAME;
    const int platz = f.w - 46;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, C_FELD);
    winkel(f.x + f.w - 16, f.y + f.h / 2, 1, C_GRAU);
    char titel[TITEL_PUFFER] = "Nicht gespeichert", unten[40] = "";
    if (!_m.audioLen) strcpy(titel, _m.auswahl < 0 ? "Noch keine Aufnahme" : "Datei nicht lesbar");
    else if (_m.auswahl >= 0) _sd.aufnahmen[_m.auswahl].titel(titel, sizeof(titel));
    const bool warnung = !_sd.ok() || _akku >= 0;
    if (!_sd.ok()) strcpy(unten, _sd.listeOffen() ? "Karte voll? Hier löschen" : "SD-Karte prüfen");
    else if (_akku >= 0) snprintf(unten, sizeof(unten), "Akku nur noch %d%%", _akku);
    else if (_m.audioLen && _m.auswahl >= 0)
      snprintf(unten, sizeof(unten), "%d von %d, %.1f s", _m.auswahl + 1, (int)_sd.aufnahmen.size(), (float)_m.audioLen / RATE);
    else if (_m.audioLen) snprintf(unten, sizeof(unten), "%.1f s", (float)_m.audioLen / RATE);
    const uint16_t titelFarbe = _m.audioLen ? C_TEXT : C_GRAU, farbe = warnung ? C_GELB : C_GRAU;
    if (breite(titel, &NAMEN12) <= platz) name(titel, f.x + 12, unten[0] ? f.y + 15 : f.y + f.h / 2, platz, titelFarbe, middle_left);
    else if (warnung) gekuerzt(titel, f.x + 12, f.y + 15, platz, titelFarbe, middle_left);
    else {  // lange Namen brauchen beide Zeilen, unten bleibt Platz fuer den Balken
      name(titel, f.x + 12, f.y + f.h / 2 - 3, platz, titelFarbe, middle_left);
      return;
    }
    text(unten, f.x + 12, f.y + 34, farbe, farbe, &NAMEN12, middle_left);
  }

  // Meldung anstelle der Aufnahme
  void infoText(const char* s, uint16_t farbe) {
    const Feld& f = F_NAME;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, C_FELD);
    name(s, f.x + 12, f.y + f.h / 2 - 3, f.w - 24, farbe, middle_left);
  }

  // Fortschritt oder Pegel am unteren Rand des Namensfelds
  void balken(float anteil, uint16_t farbe) {
    const int ganz = F_NAME.w - 24, w = (int)(constrain(anteil, 0.0f, 1.0f) * ganz), y = F_NAME.y + F_NAME.h - 6;
    M5.Display.fillRect(F_NAME.x + 12, y, w, 4, farbe);
    M5.Display.fillRect(F_NAME.x + 12 + w, y, ganz - w, 4, C_BAHN);
  }

  void aufnahmeStand(float sekunden, int maximum, float pegel) {
    balken(pegel, C_ROT);
    char s[32];
    snprintf(s, sizeof(s), "Aufnahme %.0f von %d s ", sekunden, maximum);
    text(s, F_NAME.x + 12, F_NAME.y + F_NAME.h / 2 - 3, C_ROTHELL, C_FELD, &NAMEN18, middle_left);
  }

  void stimme() {
    const Feld& f = F_STIMME;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, C_FELD);
    symbol(_m.effekt, f.x + f.w / 2, f.y + 27, 100, C_GELB, C_FELD);
    text(FX_NAME[_m.effekt], f.x + f.w / 2, f.y + 59, C_TEXT, C_FELD, &NAMEN18, middle_center);
  }

  void tempo() {
    M5.Display.fillRoundRect(F_TEMPO.x, F_TEMPO.y, F_TEMPO.w, F_TEMPO.h, 8, C_FELD);
    text("Tempo", F_TEMPO.x + 12, F_TEMPO.y + 15, C_GRAU, C_FELD, &NAMEN12, middle_left);
    tempoStand();
  }

  // Nur was sich beim Ziehen aendert, damit es nicht flackert
  void tempoStand() {
    auto& d = M5.Display;
    const int bahn = TEMPO_X1 - TEMPO_X0, r = TEMPO_KNOPF;
    auto zuX = [&](float t) { return TEMPO_X0 + (int)(anteilAusTempo(t) * bahn); };
    char s[12];
    snprintf(s, sizeof(s), "  %.2fx", _m.tempo);
    text(s, F_TEMPO.x + F_TEMPO.w - 12, F_TEMPO.y + 15, C_TEXT, C_FELD, &NAMEN12, middle_right);
    d.fillRect(TEMPO_X0 - r - 1, TEMPO_Y - r - 2, bahn + 2 * r + 2, 2 * r + 4, C_FELD);
    d.fillRoundRect(TEMPO_X0, TEMPO_Y - 5, bahn, 11, 5, C_BAHN);
    d.fillRect(zuX(1.0f) - 1, TEMPO_Y - r - 2, 2, 2 * r + 4, C_GRAU);
    d.fillCircle(zuX(_m.tempo), TEMPO_Y, r, C_GELB);
  }

  void tasten() {
    const bool rec = _m.zustand == Zustand::AUFNAHME;
    const Feld& f = F_REC;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, rec ? C_ROTHELL : C_ROT);
    M5.Display.fillCircle(f.x + f.w / 2, f.y + f.h / 2 - 14, 14, rec ? C_BG : C_TEXT);
    text(rec ? "Loslassen" : "REC halten", f.x + f.w / 2, f.y + f.h / 2 + 20, rec ? C_BG : C_TEXT, rec ? C_ROTHELL : C_ROT, &NAMEN18, middle_center);
    playKnopf(F_PLAY, _m.audioLen);
  }

  // ---------- Stimme ----------

  void stimmenSeite() {
    leeren();
    stimmen();
    playKnopf(F_S_PLAY, _m.audioLen);
    zurueck(F_S_ZURUECK);
  }

  void stimmen() {
    for (int i = 0; i < FX_ANZAHL; ++i) {
      const Feld f = stimmenFeld(i);
      const bool an = _m.effekt == i;
      const uint16_t bg = an ? C_GELB : C_FELD, fg = an ? C_BG : C_TEXT;
      M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
      symbol((Effekt)i, f.x + f.w / 2, f.y + 31, 115, fg, bg);
      text(FX_NAME[i], f.x + f.w / 2, f.y + f.h - 17, fg, bg, &NAMEN18, middle_center);
    }
  }

  // ---------- Lautstaerke ----------

  void lautstaerkeSeite() {
    leeren();
    lautstaerkeKopf();
    lautstaerke();
    playKnopf(F_V_PLAY, _m.audioLen);
    zurueck(F_V_ZURUECK);
  }

  void lautstaerke() {
    M5.Display.fillRect(F_V_STAND.x, F_V_STAND.y, F_V_STAND.w, F_V_STAND.h, C_BG);
    lautstaerkeStand(68, 98, &fonts::DejaVu40, C_BG);
    knopf(F_V_LEISER, "-", C_FELD, _m.lautstaerke > 0 ? C_TEXT : C_BG, &fonts::DejaVu40);
    knopf(F_V_LAUTER, "+", C_FELD, _m.lautstaerke < LAUTSTAERKE_MAX ? C_TEXT : C_BG, &fonts::DejaVu40);
  }

  void lautFenster() {
    const Feld& f = F_LAUT_FENSTER;
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 12, C_FELD);
    M5.Display.drawRoundRect(f.x, f.y, f.w, f.h, 12, C_GRAU);
    text("Lautstärke", 160, f.y + 22, C_TEXT, C_FELD, &NAMEN18, middle_center);
    lautstaerkeStand(f.y + 54, f.y + 80, &fonts::DejaVu24, C_FELD);
  }

  // ---------- SD-Karte ----------

  void karteAntwortet() { text("Karte antwortet, teste...", 10, 132, C_GELB, C_BG, &NAMEN12, top_left); }

  void sdAntwort() {
    static uint8_t punkte = 0;
    char s[48], v[8] = "?";
    if (_sd.diag.volt > 0) snprintf(v, sizeof(v), "%.1f V", _sd.diag.volt);
    punkte = (punkte + 1) % 4;
    snprintf(s, sizeof(s), "Antwort %02X %02X, Strom %s %.*s   ", _sd.diag.ruhe, _sd.diag.cmd0, v, punkte, "...");
    text(s, 10, 132, C_GRAU, C_BG, &NAMEN12, top_left);
  }

  void sdSeite() {
    auto& d = M5.Display;
    d.fillScreen(C_BG);
    text("SD-Karte", 10, 10, C_TEXT, C_BG, &fonts::DejaVu24, top_left);
    char s[48], s2[64], s3[48];
    const char* titel = "";
    const char* z[4] = {"", "", "", ""};
    snprintf(s, sizeof(s), "Größe: %.1f GB", _sd.groesseGB);
    bool formatierbar = _sd.status == SdStatus::KEIN_FAT32;
    if (_m.formatFrage) {
      titel = "Wirklich formatieren?";
      z[0] = "Alles, was auf der Karte ist, wird"; z[1] = "gelöscht. Dauert bis zu 3 Minuten.";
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
        z[0] = s; z[1] = "Karte voll, schreibgeschützt"; z[2] = "oder defekt.";
        if (!_sd.aufnahmen.empty()) z[3] = "Löschen: vorn auf den Namen tippen.";
        break;
    }
    if (_sd.formatFehler && !_m.formatFrage) titel = "Formatieren hat nicht geklappt";
    text(titel, 10, 50, _sd.ok() ? farbe(0x4CD486) : C_GELB, C_BG, &NAMEN18, top_left);
    for (int i = 0; i < 4; ++i) text(z[i], 10, 84 + i * 24, C_TEXT, C_BG, &NAMEN12, top_left);
    if (_sd.status == SdStatus::KEINE_KARTE) sdAntwort();
    if (_m.formatFrage) {
      knopf(F_SD_LINKS, "Abbrechen", C_FELD, C_TEXT, &NAMEN18);
      knopf(F_SD_RECHTS, "Ja, leeren", C_ROT, C_TEXT, &NAMEN18);
    } else {
      knopf(F_SD_LINKS, formatierbar ? "Formatieren" : "Neu testen", C_FELD, C_TEXT, &NAMEN18);
      knopf(F_SD_RECHTS, "Weiter", C_GRUEN, C_TEXT, &NAMEN18);
    }
  }

  // ---------- Seite mit den Aufnahmen ----------

  void listenSeite() {
    leeren();
    if (_sd.aufnahmen.empty()) text("Noch keine Aufnahmen", 129, 90, C_GRAU, C_BG, &NAMEN18, middle_center);
    for (int i = 0; i < AUFNAHMEN_ZEILEN; ++i) listenZeile(_m.listeAb + i);
    pfeil(F_L_HOCH, -1, _m.listeAb > 0);
    pfeil(F_L_RUNTER, 1, _m.listeAb + AUFNAHMEN_ZEILEN < (int)_sd.aufnahmen.size());
    listenTasten();
  }

  // Steht kurz anstelle der Tasten, nullptr bringt sie zurueck
  void listenMeldung(const char* s) {
    const Feld& f = F_L_MELDUNG;
    M5.Display.fillRect(f.x, f.y, f.w, f.h, C_BG);
    if (s) text(s, f.x + f.w / 2, f.y + f.h / 2, C_GELB, C_BG, &NAMEN18, middle_center);
    else listenTasten();
  }

  void listenZeile(int index) {
    const int zeile = index - _m.listeAb;
    if (index < 0 || index >= (int)_sd.aufnahmen.size() || zeile < 0 || zeile >= AUFNAHMEN_ZEILEN) return;
    const Feld f = aufnahmenFeld(zeile);
    const bool an = index == _m.markiert;
    const uint16_t bg = an ? C_GELB : C_FELD;
    char titel[TITEL_PUFFER], s[20];
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    _sd.aufnahmen[index].titel(titel, sizeof(titel));
    snprintf(s, sizeof(s), "%.1f s", _sd.aufnahmen[index].sekunden());
    name(titel, f.x + 12, f.y + 26, f.w - 30 - breite(s, &NAMEN12), an ? C_BG : C_TEXT, middle_left);
    text(s, f.x + f.w - 10, f.y + 26, an ? C_BG : C_GRAU, bg, &NAMEN12, middle_right);
  }

  void listenPlay() { playKnopf(F_L_PLAY, _m.markiert >= 0); }

  void listenTasten() {
    knopf(F_L_ZURUECK, "Zurück", C_FELD, C_TEXT, &NAMEN18);
    listenPlay();
    knopf(F_L_AENDERN, "Ändern", C_FELD, _m.markiert >= 0 ? C_TEXT : C_GRAU, &NAMEN18);
  }

  void aendernSeite() {
    char s[TITEL_PUFFER];
    _sd.aufnahmen[_m.markiert].titel(s, sizeof(s));
    leeren();
    name(s, 160, F_A_KOPF.y + F_A_KOPF.h / 2, F_A_KOPF.w - 12, C_TEXT, middle_center);
    knopf(F_A_NAME, "Umbenennen", C_FELD, C_TEXT, &NAMEN18);
    knopf(F_A_LOESCHEN, "Löschen", C_ROT, C_TEXT, &NAMEN18);
    zurueck(F_A_ZURUECK);
  }

  void loeschFrage() {
    const Aufnahme& a = _sd.aufnahmen[_m.markiert];
    char s[TITEL_PUFFER], s2[48];
    a.titel(s, sizeof(s));
    snprintf(s2, sizeof(s2), "Aufnahme %u, %.1f s", a.nummer, a.sekunden());  // unterscheidet gleiche Namen
    leeren();
    text("Wirklich löschen?", 160, 50, C_GELB, C_BG, &NAMEN18, middle_center);
    name(s, 160, 100, 300, C_TEXT, middle_center);
    text(s2, 160, 135, C_GRAU, C_BG, &NAMEN12, middle_center);
    knopf(F_LOESCHEN_JA, "Ja, löschen", C_ROT, C_TEXT, &NAMEN18);
    knopf(F_LOESCHEN_NEIN, "Behalten", C_FELD, C_TEXT, &NAMEN18);
  }

  // ---------- Tastatur ----------

  void tastatur() {
    leeren();
    eingabe();
    knopf(F_T_ABBRUCH, "Abbruch", C_FELD, C_TEXT, &NAMEN12);
    knopf(F_T_FERTIG, "Fertig", C_GRUEN, C_TEXT, &NAMEN12);
    namenTasten();
  }

  void namenTasten() {
    const Ebene e = _m.eingabe.ebene;
    tasten(NAME_TASTEN, NAME_SPALTEN, [&](int i) { return namenZeichen(i, e); });
    umschalter(e);
  }

  void eingabe() {
    knopf(F_EINGABE, "", C_TEXT, C_BG, &NAMEN18);
    getippt(_m.eingabe.text, strlen(_m.eingabe.text) < NAME_LAENGE);
  }

  // ---------- Einstellungen ----------

  void einstellungen() {
    leeren();
    einstellungenKopf();
    char s[SSID_LAENGE + 1];
    snprintf(s, sizeof(s), "%d von %d", _m.lautstaerke, LAUTSTAERKE_MAX);
    kachel(F_E_LAUT, "Lautstärke", s);
    bluetoothKachel();
    const bool da = _netz.name[0];
    nameAnzeigen(_netz.name, s);
    kachel(F_E_WLAN, "WLAN", da ? s : "Einrichten");
    kachel(F_E_UPDATE, "Update", _version, C_GRAU, da ? C_TEXT : C_GRAU);
    const Feld& f = F_E_SD;
    knopf(f, "", C_FELD, C_TEXT, &NAMEN18);
    text("SD-Karte", f.x + 12, f.y + f.h / 2, C_TEXT, C_FELD, &NAMEN18, middle_left);
    M5.Display.fillCircle(f.x + f.w - 18, f.y + f.h / 2, 6, _sd.ok() ? C_GRUEN : C_ROTHELL);
    zurueck(F_E_ZURUECK);
  }

  void bluetoothKachel() {
    char s[SSID_LAENGE + 1];
    geraetTitel(_bt.gemerkt(), s);
    kachel(F_E_BLUETOOTH, "Bluetooth", _bt.gibtEs() ? s : "Verbinden", _bt.verbunden() ? C_BLAU : C_GRAU);
  }

  void bluetoothSeite() {
    leeren();
    bluetoothKopf();
    if (_bt.geraete.empty()) {
      text("Nichts gefunden. Lautsprecher", 132, 98, C_GRAU, C_BG, &NAMEN12, middle_center);
      text("in den Koppelmodus schalten.", 132, 118, C_GRAU, C_BG, &NAMEN12, middle_center);
    }
    for (int i = 0; i < LISTE_ZEILEN; ++i) bluetoothZeile(i);
    pfeil(F_HOCH, -1, _m.btAb > 0);
    pfeil(F_RUNTER, 1, _m.btAb + LISTE_ZEILEN < (int)_bt.geraete.size());
    knopf(F_W_ZURUECK, "Zurück", C_FELD, C_TEXT, &NAMEN12);
    knopf(F_W_SUCHEN, "Suchen", C_FELD, C_TEXT, &NAMEN12);
    knopf(F_W_VERGESSEN, "Vergessen", C_FELD, _bt.gibtEs() ? C_TEXT : C_BG, &NAMEN12);
  }

  void wlanSeite() {
    leeren();
    wlanKopf();
    if (_netz.netze.empty()) text("Kein WLAN gefunden", 132, 108, C_GRAU, C_BG, &NAMEN12, middle_center);
    for (int i = 0; i < LISTE_ZEILEN; ++i) wlanZeile(i);
    pfeil(F_HOCH, -1, _m.wlanAb > 0);
    pfeil(F_RUNTER, 1, _m.wlanAb + LISTE_ZEILEN < (int)_netz.netze.size());
    knopf(F_W_ZURUECK, "Zurück", C_FELD, C_TEXT, &NAMEN12);
    knopf(F_W_SUCHEN, "Neu suchen", C_FELD, C_TEXT, &NAMEN12);
    knopf(F_W_VERGESSEN, "Vergessen", C_FELD, _netz.name[0] ? C_TEXT : C_BG, &NAMEN12);
  }

  void passwortSeite() {
    leeren();
    passwort();
    tasten(TASTEN_ANZAHL, TASTEN_SPALTEN, [&](int i) { return passwortZeichen(i, _m.ebene); });
    knopf(F_T_ABBRUCH, "Abbruch", C_FELD, C_TEXT, &NAMEN12);
    umschalter(_m.ebene);
  }

  // Eingabefeld und "Fertig", das erst ab der Mindestlaenge gruen wird
  void passwort() {
    const Feld& f = F_EINGABE;
    knopf(f, "", C_TEXT, C_BG, &NAMEN18);
    if (_m.passwort[0]) {
      getippt(_m.passwort, true);
    } else {
      char name[SSID_LAENGE + 1], s[SSID_LAENGE + 16];
      nameAnzeigen(_netz.netze[_m.wlanWahl].name, name);
      snprintf(s, sizeof(s), "Passwort: %s", name);
      textBis(s, f.x + 8, f.y + f.h / 2, f.x + f.w - 8, C_FELD, C_TEXT, &NAMEN12);
    }
    const bool lang = strlen(_m.passwort) >= PASSWORT_MIN;
    knopf(F_T_FERTIG, "Fertig", lang ? C_GRUEN : C_FELD, lang ? C_TEXT : C_GRAU, &NAMEN12);
  }

  void updateSeite() {
    leeren();
    text("Update", 10, 10, C_TEXT, C_BG, &fonts::DejaVu24, top_left);
    char version[TAG_LAENGE + 1], neu[48], alt[48];
    versionAusTag(_m.neuerTag, version);
    snprintf(neu, sizeof(neu), "%s ist da", version);
    snprintf(alt, sizeof(alt), "Installiert: %s", _version);
    const bool gibtEs = _m.update == UpdateStand::NEU, fehler = _m.update == UpdateStand::FEHLER,
               voraus = _m.update == UpdateStand::VORAUS;
    text(fehler ? _netz.fehler : gibtEs ? neu : voraus ? "Neuer als auf GitHub" : "Alles aktuell", 10, 50, fehler || gibtEs ? C_GELB : farbe(0x4CD486), C_BG,
         &NAMEN18, top_left);
    text(alt, 10, 84, C_TEXT, C_BG, &NAMEN12, top_left);
    if (gibtEs) text("Aufnahmen auf der SD-Karte bleiben.", 10, 108, C_TEXT, C_BG, &NAMEN12, top_left);
    if (_m.audioLen && _m.auswahl < 0 && !fehler && !voraus) {
      text("Achtung: Die letzte Aufnahme ist nicht", 10, 132, C_GELB, C_BG, &NAMEN12, top_left);
      text("gespeichert und geht dabei verloren.", 10, 152, C_GELB, C_BG, &NAMEN12, top_left);
    }
    knopf(F_SD_LINKS, "Zurück", C_FELD, C_TEXT, &NAMEN18);
    if (voraus) return;  // sonst wuerde "Neu laden" eine aeltere Version holen
    knopf(F_SD_RECHTS, fehler ? "Nochmal" : gibtEs ? "Installieren" : "Neu laden", gibtEs ? C_GRUEN : C_FELD, C_TEXT,
          &NAMEN18);
  }

  void updateStart() {
    hinweis("Lade Update...");
    text("Bitte nicht ausschalten", 160, 190, C_GRAU, C_BG, &NAMEN12, middle_center);
    updateFortschritt(0);
  }

  void updateFortschritt(int prozent) {
    M5.Display.fillRect(40, 146, prozent * 240 / 100, 12, C_GRUEN);
    M5.Display.fillRect(40 + prozent * 240 / 100, 146, 240 - prozent * 240 / 100, 12, C_FELD);
  }

 private:
  void leeren() const {
    M5.Display.fillScreen(C_BG);
    if (nebenbei) nebenbei();
  }

  const Modell& _m;
  const Speicher& _sd;
  const Netz& _netz;
  const Bluetooth& _bt;
  const char* _version;
  int _akku = -1;  // Stand in Prozent, solange er auf der Hauptseite steht, sonst -1

  static void titel(const char* normal, const char* meldung) {
    M5.Display.fillRect(F_LISTE_KOPF.x, F_LISTE_KOPF.y, F_LISTE_KOPF.w, F_LISTE_KOPF.h, C_BG);
    text(meldung ? meldung : normal, 10, 15, meldung ? C_GELB : C_TEXT, C_BG, &NAMEN18, middle_left);
  }
  static void einstellungenKopf(const char* meldung = nullptr) {
    titel("Einstellungen", meldung);
    const int akku = M5.Power.getBatteryLevel();
    if (meldung || akku < 0) return;
    char s[16];
    snprintf(s, sizeof(s), "Akku %d%%", akku);
    text(s, 310, 15, akku < AKKU_SCHWACH ? C_GELB : C_GRAU, C_BG, &NAMEN12, middle_right);
  }
  void lautstaerkeKopf(const char* meldung = nullptr) const {
    titel("Lautstärke", meldung);
    if (!meldung && _bt.verbunden()) text("Bluetooth", 310, 15, C_BLAU, C_BG, &NAMEN12, middle_right);
  }

  static int schwacherAkku() {
    const int akku = M5.Power.getBatteryLevel();
    return akku < AKKU_SCHWACH && !M5.Power.isCharging() ? akku : -1;
  }

  // Zahl und Balken, mittig auf den Hoehen yZahl und yBalken
  void lautstaerkeStand(int yZahl, int yBalken, const lgfx::IFont* schrift, uint16_t bg) const {
    char s[8];
    snprintf(s, sizeof(s), "%d", _m.lautstaerke);
    text(s, 160, yZahl, C_TEXT, bg, schrift, middle_center);
    for (int i = 0; i < LAUTSTAERKE_MAX; ++i)
      M5.Display.fillRoundRect(160 + (2 * i - LAUTSTAERKE_MAX) * 11 + 1, yBalken, 20, 16, 2, i < _m.lautstaerke ? C_GELB : C_BAHN);
  }

  // Kachel in den Einstellungen: gross der Titel, darunter klein der Stand
  static void kachel(const Feld& f, const char* titel, const char* stand, uint16_t farbe = C_GRAU, uint16_t titelFarbe = C_TEXT) {
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, C_FELD);
    text(titel, f.x + 12, f.y + 23, titelFarbe, C_FELD, &NAMEN18, middle_left);
    textBis(stand, f.x + 12, f.y + 48, f.x + f.w - 24, farbe, C_FELD, &NAMEN12);
    winkel(f.x + f.w - 14, f.y + 48, 1, C_GRAU);
  }

  // Spitze Klammer nach links (-1) oder rechts (1)
  static void winkel(int x, int y, int richtung, uint16_t farbe) {
    for (int i = -1; i <= 1; ++i) {
      M5.Display.drawLine(x - 3 * richtung + i, y - 7, x + 4 * richtung + i, y, farbe);
      M5.Display.drawLine(x + 4 * richtung + i, y, x - 3 * richtung + i, y + 7, farbe);
    }
  }

  static void zurueck(const Feld& f) {
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, C_FELD);
    winkel(f.x + f.w / 2 - 42, f.y + f.h / 2, -1, C_TEXT);
    text("Zurück", f.x + f.w / 2 + 8, f.y + f.h / 2, C_TEXT, C_FELD, &NAMEN18, middle_center);
  }

  // PLAY oder STOPP. Das Zeichen steht ueber dem Wort, in flachen Tasten davor, in schmalen fehlt es.
  void playKnopf(const Feld& f, bool an) const {
    auto& d = M5.Display;
    const bool play = _m.zustand == Zustand::ABSPIELEN, hoch = f.h >= 80;
    const uint16_t bg = play ? C_GELB : an ? C_GRUEN : C_FELD, fg = play ? C_BG : an ? C_TEXT : C_GRAU;
    const int mx = f.x + f.w / 2, my = f.y + f.h / 2;
    d.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    const bool zeichen = hoch || f.w >= 150;
    text(play ? "STOPP" : "PLAY", zeichen && !hoch ? mx + 16 : mx, hoch ? my + 20 : my, fg, bg, &NAMEN18, middle_center);
    if (!zeichen) return;
    const int r = hoch ? 14 : 10, x = hoch ? mx : mx - 34, y = hoch ? my - 14 : my;
    if (play) d.fillRect(x - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, fg);
    else d.fillTriangle(x - r * 2 / 3, y - r, x - r * 2 / 3, y + r, x + r, y, fg);
  }

  // Zeichen einer Stimme um (x, y), bei 100 Prozent etwa 36 Punkte breit. bg ist die Farbe der Flaeche dahinter.
  static void symbol(Effekt e, int x, int y, int prozent, uint16_t fg, uint16_t bg) {
    auto& d = M5.Display;
    auto m = [&](float v) { return (int)lroundf(v * prozent / 100); };
    auto kreis = [&](float dx, float dy, float r, uint16_t c) { d.fillCircle(x + m(dx), y + m(dy), m(r), c); };
    auto kasten = [&](float dx, float dy, float w, float h, int r, uint16_t c) {
      d.fillRoundRect(x + m(dx), y + m(dy), m(w), m(h), r, c);
    };
    auto bogen = [&](float dx, float dy, float r, int von, int bis, uint16_t c) {
      d.fillArc(x + m(dx), y + m(dy), m(r), m(r) - 3, von, bis, c);
    };
    switch (e) {
      case FX_TIEF:  // Baer
        kreis(-11, -11, 6, fg); kreis(11, -11, 6, fg); kreis(0, 0, 15, fg);
        kreis(-6, -4, 2, bg); kreis(6, -4, 2, bg);
        d.fillEllipse(x, y + m(5), m(7), m(5.5f), bg);
        kreis(0, 3, 2, fg);
        break;
      case FX_HOCH:  // Maus
        kreis(-12, -9, 8, fg); kreis(12, -9, 8, fg); kreis(-12, -9, 4, bg); kreis(12, -9, 4, bg);
        kreis(0, 1, 11, fg);
        d.fillTriangle(x - m(10), y + m(5), x + m(10), y + m(5), x, y + m(17), fg);
        kreis(-4.5f, -1, 2, bg); kreis(4.5f, -1, 2, bg); kreis(0, 11, 2, bg);
        break;
      case FX_ROBOTER:
        kasten(-1, -16, 3, 8, 0, fg); kreis(0, -16, 3, fg);
        kasten(-18, -2, 36, 9, 1, fg); kasten(-15, -9, 30, 23, 4, bg); kasten(-14, -9, 28, 23, 4, fg);
        kasten(-9, -4, 6, 6, 1, bg); kasten(3, -4, 6, 6, 1, bg); kasten(-7, 6, 14, 3, 0, bg);
        break;
      case FX_ECHO:
        kreis(-13, 0, 5, fg);
        bogen(-13, 0, 15, 320, 40, fg); bogen(-13, 0, 23, 320, 40, fg); bogen(-13, 0, 31, 320, 40, fg);
        break;
      default:  // lachendes Gesicht
        kreis(0, 0, 15, fg); kreis(-5, -3, 2, bg); kreis(5, -3, 2, bg);
        bogen(0, 0, 10, 30, 150, bg);
        break;
    }
  }
  static void wlanKopf(const char* meldung = nullptr) { titel("WLAN auswählen", meldung); }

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
    textBis(s, f.x + 10, f.y + f.h / 2, f.x + f.w - (gemerkt ? 82 : 38), fg, bg, &NAMEN18);
    if (gemerkt) text(an ? "verbunden" : "getrennt", f.x + f.w - 8, f.y + f.h / 2, an ? C_BG : C_GRAU, bg, &NAMEN12, middle_right);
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
    textBis(s, f.x + 10, f.y + f.h / 2, f.x + f.w - (n.offen ? 78 : 38), fg, bg, &NAMEN18);
    if (n.offen) text("offen", f.x + f.w - 36, f.y + f.h / 2, an ? C_BG : C_GRAU, bg, &NAMEN12, middle_right);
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
      if (c == TASTE_ZURUECK || c == ' ') knopf(f, c == ' ' ? "leer" : "<-", C_FELD, C_TEXT, &NAMEN12);
      else knopf(f, s, C_FELD, C_TEXT, &NAMEN18);
    }
  }

  static void umschalter(Ebene e) {
    knopf(F_T_BUCHSTABEN, e == Ebene::KLEIN ? "ABC" : "abc", C_FELD, C_TEXT, &NAMEN18);
    knopf(F_T_ZEICHEN, e == Ebene::ZIFFERN ? "$%<" : "123", C_FELD, C_TEXT, &NAMEN18);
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
      d.fillCircle(x + (int)lroundf(12 * cosf(w)), y + (int)lroundf(12 * sinf(w)), 3, C_TEXT);
    }
    d.fillCircle(x, y, 11, C_TEXT);
    d.fillCircle(x, y, 5, C_FELD);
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
    knopf(f, "", C_FELD, C_TEXT, &NAMEN12);
    const int x = f.x + f.w / 2, y = f.y + f.h / 2;
    M5.Display.fillTriangle(x - 12, y - 7 * richtung, x + 12, y - 7 * richtung, x, y + 7 * richtung, an ? C_TEXT : C_BG);
  }

  static void knopf(const Feld& f, const char* s, uint16_t bg, uint16_t fg, const lgfx::IFont* font) {
    M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
    text(s, f.x + f.w / 2, f.y + f.h / 2, fg, bg, font, middle_center);
  }
};
