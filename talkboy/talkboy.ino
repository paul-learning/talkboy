// Talkboy, Testversion 2 fuer M5Stack Core2 (nur Touchscreen, ohne Zusatzteile)
// REC halten = aufnehmen, loslassen = fertig. PLAY = abspielen, nochmal = Stopp.
// Bibliotheken: M5Unified ab 0.2.x mit M5GFX ab 0.2.27 (wegen neuem Display im V1.3)
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <M5Unified.h>
#include "effekte.h"
#include "speicher.h"

static constexpr const char* VERSION = "Test 2";
static constexpr size_t MAX_SEKUNDEN = 60;
static constexpr size_t MAX_N = RATE * MAX_SEKUNDEN;
static constexpr size_t REC_BLOCK = 512;
static constexpr size_t PLAY_BLOCK = 768;

enum class Zustand : uint8_t { BEREIT, AUFNAHME, ABSPIELEN, SD_SEITE };

struct Feld {
  int x, y, w, h;
  bool trifft(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

static constexpr Feld F_SD{0, 0, 200, 30};
static constexpr Feld F_ZURUECK{4, 34, 48, 38};
static constexpr Feld F_VOR{268, 34, 48, 38};
static constexpr Feld F_INFO{56, 34, 208, 38};
static constexpr Feld F_TEMPO{0, 124, 320, 44};
static constexpr Feld F_REC{4, 174, 154, 62};
static constexpr Feld F_PLAY{162, 174, 154, 62};
static constexpr Feld F_SD_LINKS{4, 190, 154, 46};
static constexpr Feld F_SD_RECHTS{162, 190, 154, 46};
static constexpr int TEMPO_X0 = 90, TEMPO_X1 = 306, TEMPO_Y = 146;
static Feld fxFeld(int i) { return {4 + i * 63, 78, 60, 42}; }
static const char* const FX_NAME[FX_ANZAHL] = {"Normal", "Tief", "Hoch", "Robo", "Echo"};

static uint16_t farbe(uint32_t rgb) { return lgfx::color565(rgb >> 16, rgb >> 8, rgb); }
static const uint16_t C_BG = farbe(0x14171C), C_FELD = farbe(0x2A3038), C_TEXT = farbe(0xF2F4F7),
                      C_GRAU = farbe(0x9AA4B2), C_ROT = farbe(0xD92D35), C_ROTHELL = farbe(0xFF6B70),
                      C_GRUEN = farbe(0x1E9E54), C_GELB = farbe(0xFFC83D);

static Speicher sd;
static Abspieler player;
static Zustand zustand = Zustand::BEREIT;
static int16_t* audio = nullptr;  // aktuelle Aufnahme im PSRAM
static int16_t* aufnahme = nullptr;  // hierhin wird aufgenommen, danach wird getauscht
static size_t audioLen = 0;
static size_t recN = 0;
static int auswahl = -1;          // Index in sd.nummern
static int16_t playBuf[3][PLAY_BLOCK];
static int playIdx = 0;
static bool playFertig = false;
static uint8_t lautstaerke = 180;
static float tempo = 1.0f;
static uint32_t letzteBeruehrung = 0, naechsteAnzeige = 0, meldungBis = 0;
static bool tempoZiehen = false, formatFrage = false;

// ---------- Anzeige ----------

static void text(const char* s, int x, int y, uint16_t fg, uint16_t bg, const lgfx::IFont* f, textdatum_t d) {
  M5.Display.setFont(f);
  M5.Display.setTextColor(fg, bg);
  M5.Display.setTextDatum(d);
  M5.Display.drawString(s, x, y);
}

static void knopf(const Feld& f, const char* s, uint16_t bg, uint16_t fg, const lgfx::IFont* font) {
  M5.Display.fillRoundRect(f.x, f.y, f.w, f.h, 8, bg);
  text(s, f.x + f.w / 2, f.y + f.h / 2, fg, bg, font, middle_center);
}

static void zeigeKopf() {
  auto& d = M5.Display;
  d.fillRect(0, 0, 320, 30, C_BG);
  char s[40];
  if (sd.ok()) snprintf(s, sizeof(s), "SD ok  %.0f GB", sd.groesseGB);
  else snprintf(s, sizeof(s), "SD-Fehler: tippen");
  d.fillCircle(12, 15, 5, sd.ok() ? C_GRUEN : C_ROT);
  text(s, 24, 15, C_TEXT, C_BG, &fonts::DejaVu12, middle_left);
  int akku = M5.Power.getBatteryLevel();
  if (akku >= 0) snprintf(s, sizeof(s), "Vol %d  Akku %d%%", lautstaerke * 10 / 255, akku);
  else snprintf(s, sizeof(s), "Vol %d", lautstaerke * 10 / 255);
  text(s, 314, 15, C_GRAU, C_BG, &fonts::DejaVu12, middle_right);
}

static void infoText(const char* s, uint16_t c = 0) {
  M5.Display.fillRect(F_INFO.x, F_INFO.y, F_INFO.w, F_INFO.h, C_BG);
  text(s, 160, 48, c ? c : C_TEXT, C_BG, &fonts::DejaVu12, middle_center);
}

static void balken(float anteil, uint16_t c) {
  int w = (int)(constrain(anteil, 0.0f, 1.0f) * 200);
  M5.Display.fillRect(60, 62, w, 6, c);
  M5.Display.fillRect(60 + w, 62, 200 - w, 6, C_FELD);
}

static void zeigeInfo() {
  char s[48];
  if (audioLen == 0) {
    infoText("Noch keine Aufnahme", C_GRAU);
  } else {
    float sek = (float)audioLen / RATE;
    if (auswahl >= 0) snprintf(s, sizeof(s), "Aufnahme %d von %d, %.1f s", auswahl + 1, (int)sd.nummern.size(), sek);
    else snprintf(s, sizeof(s), "Nicht gespeichert, %.1f s", sek);
    infoText(s);
    balken(0, C_GRUEN);
  }
  bool zurueck = auswahl > 0 || (auswahl < 0 && sd.nummern.size());
  bool vor = auswahl >= 0 && auswahl + 1 < (int)sd.nummern.size();
  knopf(F_ZURUECK, "<", C_FELD, zurueck ? C_TEXT : C_BG, &fonts::DejaVu18);
  knopf(F_VOR, ">", C_FELD, vor ? C_TEXT : C_BG, &fonts::DejaVu18);
}

static void zeigeEffekte() {
  for (int i = 0; i < FX_ANZAHL; ++i) {
    bool an = player.effekt == i;
    knopf(fxFeld(i), FX_NAME[i], an ? C_GELB : C_FELD, an ? C_BG : C_TEXT, &fonts::DejaVu12);
  }
}

static int tempoZuX(float t) { return TEMPO_X0 + (int)((log2f(t) + 1.0f) / 2.0f * (TEMPO_X1 - TEMPO_X0)); }

static void zeigeTempo() {
  auto& d = M5.Display;
  d.fillRect(F_TEMPO.x, F_TEMPO.y, F_TEMPO.w, F_TEMPO.h, C_BG);
  text("Tempo", 6, 137, C_GRAU, C_BG, &fonts::DejaVu12, middle_left);
  char s[12];
  snprintf(s, sizeof(s), "%.2fx", tempo);
  text(s, 6, 155, C_TEXT, C_BG, &fonts::DejaVu12, middle_left);
  d.fillRoundRect(TEMPO_X0, TEMPO_Y - 3, TEMPO_X1 - TEMPO_X0, 6, 3, C_FELD);
  d.fillRect(tempoZuX(1.0f) - 1, TEMPO_Y - 10, 2, 20, C_GRAU);
  d.fillCircle(tempoZuX(tempo), TEMPO_Y, 12, C_GELB);
}

static void zeigeTasten() {
  bool rec = zustand == Zustand::AUFNAHME, play = zustand == Zustand::ABSPIELEN;
  knopf(F_REC, rec ? "Loslassen" : "REC halten", rec ? C_ROTHELL : C_ROT, rec ? C_BG : C_TEXT, &fonts::DejaVu18);
  knopf(F_PLAY, play ? "STOPP" : "PLAY", play ? C_GELB : (audioLen ? C_GRUEN : C_FELD), play ? C_BG : C_TEXT,
        &fonts::DejaVu18);
}

static void zeigeAlles() {
  M5.Display.fillScreen(C_BG);
  zeigeKopf(); zeigeInfo(); zeigeEffekte(); zeigeTempo(); zeigeTasten();
}

static void meldung(const char* s, uint16_t c) {
  infoText(s, c);
  meldungBis = millis() + 2500;
}

static void zeigeSdAntwort() {
  static uint8_t punkte = 0;
  char s[48], v[8] = "?";
  if (sd.diag.volt > 0) snprintf(v, sizeof(v), "%.1f V", sd.diag.volt);
  punkte = (punkte + 1) % 4;
  snprintf(s, sizeof(s), "Antwort %02X %02X, Strom %s %.*s   ", sd.diag.ruhe, sd.diag.cmd0, v, punkte, "...");
  text(s, 10, 132, C_GRAU, C_BG, &fonts::DejaVu12, top_left);
}

static void zeigeSdSeite() {
  auto& d = M5.Display;
  d.fillScreen(C_BG);
  text("SD-Karte", 10, 10, C_TEXT, C_BG, &fonts::DejaVu24, top_left);
  char s[48], s2[64], s3[48];
  const char* titel = "";
  const char* z[4] = {"", "", "", ""};
  snprintf(s, sizeof(s), "Groesse: %.1f GB", sd.groesseGB);
  bool formatierbar = sd.status == SdStatus::KEIN_FAT32;
  if (formatFrage) {
    titel = "Wirklich formatieren?";
    z[0] = "Alles, was auf der Karte ist, wird"; z[1] = "geloescht. Dauert bis zu 3 Minuten.";
  } else switch (sd.status) {
    case SdStatus::OK:
      titel = "Erkannt, alles in Ordnung";
      z[0] = s; snprintf(s3, sizeof(s3), "Schreiben und Lesen ok, %s MHz", TAKT_NAME[sd.takt]); z[1] = s3;
      snprintf(s2, sizeof(s2), "Kartenname: %s", sd.diag.name); z[2] = s2;
      break;
    case SdStatus::KEINE_KARTE:
      titel = "Keine Karte gefunden";
      z[0] = "Karte jetzt langsam raus und rein."; z[1] = "Ich suche dabei dauernd weiter.";
      z[3] = "Aufnehmen geht auch ohne Karte.";
      break;
    case SdStatus::KEIN_FAT32:
      titel = "Karte da, aber nicht in FAT32";
      z[0] = s; z[1] = "Der Talkboy kann sie formatieren."; z[2] = "Dabei wird sie geleert.";
      snprintf(s2, sizeof(s2), "Gefunden: %s", sd.diag.format); z[3] = s2;
      break;
    case SdStatus::WACKLIG:
      titel = "Verbindung wackelt";
      z[0] = "Karte antwortet, aber mit Lesefehlern."; z[1] = "Rausnehmen, neu einstecken, testen.";
      z[2] = "Fehler bei 20/10/4/1/0.4 MHz:";
      snprintf(s2, sizeof(s2), "%d / %d / %d / %d / %d", sd.diag.fehler[0], sd.diag.fehler[1], sd.diag.fehler[2],
               sd.diag.fehler[3], sd.diag.fehler[4]);
      z[3] = s2;
      break;
    case SdStatus::STARTFEHLER:
      titel = "Karte da, startet aber nicht";
      z[0] = "Andere Karte testen. Bitte Foto von:";
      snprintf(s2, sizeof(s2), "%02X %02X %02X %02X %08X", sd.diag.ruhe, sd.diag.cmd0, sd.diag.cmd8, sd.diag.start,
               (unsigned)sd.diag.ocr);
      z[1] = s2; z[2] = sd.diag.name;
      break;
    case SdStatus::SCHREIBFEHLER:
      titel = "Speichern klappt nicht";
      z[0] = s; z[1] = "Karte voll, schreibgeschuetzt"; z[2] = "oder defekt.";
      break;
  }
  if (sd.formatFehler && !formatFrage) titel = "Formatieren hat nicht geklappt";
  text(titel, 10, 50, sd.ok() ? farbe(0x4CD486) : C_GELB, C_BG, &fonts::DejaVu18, top_left);
  for (int i = 0; i < 4; ++i) text(z[i], 10, 84 + i * 24, C_TEXT, C_BG, &fonts::DejaVu12, top_left);
  if (sd.status == SdStatus::KEINE_KARTE) zeigeSdAntwort();
  if (formatFrage) {
    knopf(F_SD_LINKS, "Abbrechen", C_FELD, C_TEXT, &fonts::DejaVu18);
    knopf(F_SD_RECHTS, "Ja, leeren", C_ROT, C_TEXT, &fonts::DejaVu18);
  } else {
    knopf(F_SD_LINKS, formatierbar ? "Formatieren" : "Neu testen", C_FELD, C_TEXT, &fonts::DejaVu18);
    knopf(F_SD_RECHTS, "Weiter", C_GRUEN, C_TEXT, &fonts::DejaVu18);
  }
}

// ---------- Ablauf ----------

static void ladeAuswahl() {
  audioLen = 0;
  if (auswahl >= 0) {
    audioLen = sd.laden(sd.nummern[auswahl], audio, MAX_N);
    if (!audioLen) { zeigeInfo(); meldung("Datei nicht lesbar", C_GELB); zeigeTasten(); return; }
  }
  zeigeInfo(); zeigeTasten();
}

static void stoppe() {
  M5.Speaker.stop();
  zustand = Zustand::BEREIT;
  zeigeInfo(); zeigeTasten();
}

static void starteAbspielen() {
  if (!audioLen) { meldung("Erst etwas aufnehmen", C_GELB); return; }
  player.start(audio, audioLen);
  playFertig = false;
  zustand = Zustand::ABSPIELEN;
  zeigeInfo(); zeigeTasten();
}

static void abspielenLaufend() {
  while (!playFertig && M5.Speaker.isPlaying(0) < 2) {
    int16_t* b = playBuf[playIdx];
    if (!player.fuelle(b, PLAY_BLOCK)) { playFertig = true; break; }
    M5.Speaker.playRaw(b, PLAY_BLOCK, RATE, false, 1, 0);
    playIdx = (playIdx + 1) % 3;
  }
  if (playFertig && !M5.Speaker.isPlaying(0)) { stoppe(); return; }
  if (millis() >= naechsteAnzeige) {
    naechsteAnzeige = millis() + 100;
    if (!meldungBis) balken((float)player.position() / audioLen, C_GRUEN);
  }
}

static void starteAufnahme() {
  // Mikrofon und Lautsprecher teilen sich im Core2 eine Leitung, nur eins darf laufen
  M5.Speaker.stop();
  M5.Speaker.end();
  if (!M5.Mic.begin()) {
    M5.Speaker.begin();
    meldung("Mikrofon startet nicht", C_GELB);
    return;
  }
  recN = 0;
  meldungBis = 0;
  zustand = Zustand::AUFNAHME;
  infoText("Aufnahme laeuft", C_ROTHELL);
  zeigeTasten();
}

static void beendeAufnahme() {
  uint32_t t0 = millis();
  while (M5.Mic.isRecording() && millis() - t0 < 500) delay(1);
  M5.Mic.end();
  M5.Speaker.begin();
  M5.Speaker.setVolume(lautstaerke);
  zustand = Zustand::BEREIT;
  if (recN < RATE * 4 / 10) {  // nur angetippt: vorige Aufnahme bleibt erhalten
    zeigeInfo(); zeigeTasten();
    meldung("REC gedrueckt halten", C_GELB);
    return;
  }
  std::swap(audio, aufnahme);
  audioLen = recN;
  infoText("Speichere...", C_GRAU);
  aufnahmeAufbereiten(audio, audioLen);
  auswahl = -1;
  bool warOk = sd.ok();
  uint16_t nr;
  bool gespeichert = sd.speichern(audio, audioLen, nr);
  if (!gespeichert && warOk && sd.pruefen() == SdStatus::OK) gespeichert = sd.speichern(audio, audioLen, nr);
  if (gespeichert) auswahl = sd.nummern.size() - 1;
  Serial.printf("[REC] %.1f s, gespeichert: %s\n", (float)audioLen / RATE, auswahl >= 0 ? "ja" : "nein");
  if (warOk && !sd.ok()) zeigeKopf();
  zeigeInfo(); zeigeTasten();
}

static void aufnahmeLaufend(bool beruehrt) {
  while (M5.Mic.isRecording() < 2 && recN + REC_BLOCK <= MAX_N) {
    if (!M5.Mic.record(aufnahme + recN, REC_BLOCK, RATE)) break;
    recN += REC_BLOCK;
  }
  if (beruehrt) letzteBeruehrung = millis();
  // 80 ms Toleranz, falls der Touchscreen den Finger kurz verliert
  if (millis() - letzteBeruehrung > 80 || recN + REC_BLOCK > MAX_N) { beendeAufnahme(); return; }
  if (millis() >= naechsteAnzeige && recN > 3 * REC_BLOCK) {
    naechsteAnzeige = millis() + 100;
    const int16_t* b = aufnahme + recN - 3 * REC_BLOCK;
    int32_t mx = 0, mn = 0;
    for (size_t i = 0; i < REC_BLOCK; ++i) { mx = std::max<int32_t>(mx, b[i]); mn = std::min<int32_t>(mn, b[i]); }
    balken(sqrtf((mx - mn) / 20000.0f), C_ROT);  // Pegel
    char s[32];
    snprintf(s, sizeof(s), "  Aufnahme %.0f von %d s  ", (float)recN / RATE, (int)MAX_SEKUNDEN);
    text(s, 160, 48, C_ROTHELL, C_BG, &fonts::DejaVu12, middle_center);
  }
}

static void setzeTempo(int x) {
  float t = powf(2.0f, constrain((float)(x - TEMPO_X0) / (TEMPO_X1 - TEMPO_X0), 0.0f, 1.0f) * 2.0f - 1.0f);
  if (fabsf(t - 1.0f) < 0.06f) t = 1.0f;  // rastet in der Mitte ein
  if (fabsf(t - tempo) < 0.005f) return;
  tempo = t;
  player.tempo = t;
  zeigeTempo();
}

static void sdSeiteTippen(int x, int y) {
  bool links = F_SD_LINKS.trifft(x, y), rechts = F_SD_RECHTS.trifft(x, y);
  if (!links && !rechts) return;
  if (formatFrage) {
    formatFrage = false;
    if (rechts) {
      M5.Display.fillScreen(C_BG);
      text("Formatiere, bitte warten...", 160, 120, C_TEXT, C_BG, &fonts::DejaVu18, middle_center);
      sd.formatieren();
    }
    zeigeSdSeite();
  } else if (links && sd.status == SdStatus::KEIN_FAT32) {
    formatFrage = true;
    zeigeSdSeite();
  } else if (links) {
    M5.Display.fillScreen(C_BG);
    text("Teste SD-Karte...", 160, 120, C_TEXT, C_BG, &fonts::DejaVu18, middle_center);
    sd.pruefen();
    if (auswahl >= (int)sd.nummern.size()) auswahl = -1;  // Karte weg: Aufnahme im Speicher behalten
    zeigeSdSeite();
  } else {
    zustand = Zustand::BEREIT;
    const bool ungespeichert = audioLen && auswahl < 0;
    M5.Display.fillScreen(C_BG);
    uint16_t nr;
    if (ungespeichert) {  // z. B. ohne Karte aufgenommen, Karte jetzt da
      if (sd.speichern(audio, audioLen, nr)) auswahl = (int)sd.nummern.size() - 1;
    } else {
      auswahl = (int)sd.nummern.size() - 1;
      ladeAuswahl();
    }
    zeigeAlles();
  }
}

static void tippen(int x, int y) {
  if (zustand == Zustand::SD_SEITE) { sdSeiteTippen(x, y); return; }
  if (F_REC.trifft(x, y)) { letzteBeruehrung = millis(); starteAufnahme(); return; }
  if (F_PLAY.trifft(x, y)) { zustand == Zustand::ABSPIELEN ? stoppe() : starteAbspielen(); return; }
  for (int i = 0; i < FX_ANZAHL; ++i) {
    if (fxFeld(i).trifft(x, y)) { player.effekt = (Effekt)i; zeigeEffekte(); return; }
  }
  if (F_TEMPO.trifft(x, y)) { tempoZiehen = true; setzeTempo(x); return; }
  int schritt = F_ZURUECK.trifft(x, y) ? -1 : F_VOR.trifft(x, y) ? 1 : 0;
  if (schritt) {
    int neu = (auswahl < 0 && schritt < 0) ? (int)sd.nummern.size() - 1 : auswahl + schritt;
    if (neu < 0 || neu >= (int)sd.nummern.size() || (auswahl < 0 && schritt > 0)) return;
    if (zustand == Zustand::ABSPIELEN) stoppe();
    auswahl = neu;
    ladeAuswahl();
    return;
  }
  if (F_SD.trifft(x, y)) {
    if (zustand == Zustand::ABSPIELEN) stoppe();
    zustand = Zustand::SD_SEITE;
    zeigeSdSeite();
  }
}

// Solange keine Karte da ist, wird auf der SD-Seite laufend weitergesucht
static void sucheKarte() {
  static uint32_t naechste = 0;
  if (sd.status != SdStatus::KEINE_KARTE || formatFrage || millis() < naechste) return;
  if (sd.antwortet()) {
    delay(300);  // Karte erst ganz einrasten lassen
    text("Karte antwortet, teste...", 10, 132, C_GELB, C_BG, &fonts::DejaVu12, top_left);
    sd.pruefen();
    if (auswahl >= (int)sd.nummern.size()) auswahl = -1;
    zeigeSdSeite();
  } else {
    zeigeSdAntwort();
  }
  naechste = millis() + 400;
}

#ifdef ARDUINO
// Beim Druck auf Reset behaelt die SD-Karte ihren Strom und kann haengen bleiben.
// Deshalb wird sie beim Start einmal kurz stromlos gemacht (nur Stromchip AXP192).
static void sdNeustarten() {
  constexpr int PORT = 1, ADRESSE = 0x34, HZ = 400000;
  lgfx::i2c::init(PORT, 21, 22);
  auto id = lgfx::i2c::readRegister8(PORT, ADRESSE, 0x03, HZ);
  if (id.has_value() && id.value() == 0x03) {
    const int leitungen[] = {SD_CS, SD_SCK, SD_MOSI, 5, 15};  // 5 und 15 gehoeren zum Display
    for (int p : leitungen) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
    lgfx::i2c::writeRegister8(PORT, ADRESSE, 0x12, 0x00, (uint8_t)~0x04, HZ);  // LDO2 aus
    delay(250);
    digitalWrite(SD_CS, HIGH);
    digitalWrite(5, HIGH);
    lgfx::i2c::writeRegister8(PORT, ADRESSE, 0x12, 0x04, 0xFF, HZ);  // LDO2 an
    delay(50);
  }
  lgfx::i2c::release(PORT);
}
#endif

static void aendereLautstaerke(int d) {
  lautstaerke = constrain(lautstaerke + d, 0, 255);
  M5.Speaker.setVolume(lautstaerke);
  zeigeKopf();
}

void setup() {
#ifdef ARDUINO
  sdNeustarten();
#endif
  auto cfg = M5.config();
#ifdef ARDUINO
  cfg.serial_baudrate = 115200;
#endif
  M5.begin(cfg);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(M5.Display.getRotation() ^ 1);
  M5.Display.setBrightness(140);
  M5.Speaker.setVolume(lautstaerke);
  M5.Display.fillScreen(C_BG);
  text("Talkboy", 160, 90, C_GELB, C_BG, &fonts::DejaVu40, middle_center);
  text(VERSION, 160, 130, C_GRAU, C_BG, &fonts::DejaVu12, middle_center);
  text("Teste SD-Karte...", 160, 170, C_TEXT, C_BG, &fonts::DejaVu12, middle_center);
  Serial.printf("\nTalkboy %s, Board %d, PSRAM %u\n", VERSION, (int)M5.getBoard(), (unsigned)ESP.getPsramSize());

  audio = (int16_t*)heap_caps_malloc(MAX_N * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  aufnahme = (int16_t*)heap_caps_malloc(MAX_N * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  if (!audio || !aufnahme) {
    M5.Display.fillScreen(C_BG);
    text("Fehler: Speicher (PSRAM) fehlt", 160, 120, C_GELB, C_BG, &fonts::DejaVu12, middle_center);
    Serial.println("[FEHLER] kein PSRAM");
    while (true) delay(1000);
  }

  sd.pruefen();
  delay(600);
  if (sd.ok()) {
    auswahl = (int)sd.nummern.size() - 1;
    if (auswahl >= 0) audioLen = sd.laden(sd.nummern[auswahl], audio, MAX_N);
    zeigeAlles();
  } else {
    zustand = Zustand::SD_SEITE;
    zeigeSdSeite();
  }
}

void loop() {
  M5.update();
  bool beruehrt = M5.Touch.getCount() > 0;
  auto t = M5.Touch.getDetail();

  if (zustand == Zustand::AUFNAHME) {
    aufnahmeLaufend(beruehrt);
    delay(2);
    return;
  }

  if (t.wasPressed() && t.y < 240) tippen(t.x, t.y);
  else if (tempoZiehen && beruehrt) setzeTempo(t.x);
  if (!beruehrt) tempoZiehen = false;

  if (zustand == Zustand::ABSPIELEN) abspielenLaufend();

  if (zustand == Zustand::SD_SEITE) {
    sucheKarte();
  } else {
    // Die drei Punkte unter dem Bildschirm: links leiser, rechts lauter
    if (M5.BtnA.wasPressed()) aendereLautstaerke(-26);
    if (M5.BtnC.wasPressed()) aendereLautstaerke(26);
    if (meldungBis && millis() > meldungBis) {
      meldungBis = 0;
      if (zustand == Zustand::BEREIT) zeigeInfo();
    }
    static uint32_t akkuZeit = 0;
    if (zustand == Zustand::BEREIT && millis() - akkuZeit > 15000) { akkuZeit = millis(); zeigeKopf(); }
  }
  delay(2);
}
