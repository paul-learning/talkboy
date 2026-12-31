// Alles rund um die SD-Karte: erkennen, Fehler einordnen, WAV lesen und schreiben.
#pragma once
#include <M5Unified.h>
#include <SPI.h>
#include <SD.h>
#include <sd_diskio.h>
#include <algorithm>
#include <vector>
#include "wav.h"
#ifdef ARDUINO
#include <ff.h>
// Sonst kaemen Umlaute und Sonderzeichen falsch auf die Karte oder lange Namen gar nicht
static_assert(FF_USE_LFN && FF_LFN_UNICODE == 2 && FF_MAX_LFN >= DATEI_PUFFER, "Dateisystem ohne lange UTF-8-Namen");
#endif

enum class SdStatus : uint8_t { OK, KEINE_KARTE, KEIN_FAT32, WACKLIG, SCHREIBFEHLER, STARTFEHLER };

// Von schnell nach langsam. Lange oder schlechte Kontakte vertragen nur wenig Takt.
static constexpr int TAKTE = 5;
static constexpr uint32_t TAKT_HZ[TAKTE] = {20000000, 10000000, 4000000, 1000000, 400000};
static constexpr const char* TAKT_NAME[TAKTE] = {"20", "10", "4", "1", "0.4"};
static constexpr int PROBEN = 40;  // Lesevorgaenge je Takt

// Was die Karte auf unterster Ebene antwortet, ohne Dateisystem und SD-Bibliothek
struct SdDiagnose {
  uint8_t ruhe = 0;          // Datenleitung ohne Befehl, normal FF
  uint8_t cmd0 = 0xFF;       // 01 = Karte da, FF = keine Antwort, 00 = Leitung haengt auf 0
  uint8_t cmd8 = 0xFF;       // 01 = SDHC/SDXC
  uint8_t start = 0xFF;      // 00 = Karte ist betriebsbereit
  uint32_t ocr = 0;
  char name[6] = "";         // Produktname aus der Karte
  float volt = 0;            // Versorgung der Karte laut Stromchip, 0 = unbekannt
  const char* format = "";   // was in Sektor 0 steht
  int8_t fehler[TAKTE] = {-1, -1, -1, -1, -1};  // Lesefehler je Takt, -1 = nicht getestet, 99 = Start klappt nicht
};

static constexpr const char* ORDNER = "/talkboy";
static constexpr int SD_CS = 4, SD_SCK = 18, SD_MISO = 38, SD_MOSI = 23;

#define SD_LOG(...) Serial.printf(__VA_ARGS__)

class Speicher {
 public:
  SdStatus status = SdStatus::KEINE_KARTE;
  float groesseGB = 0;
  int takt = -1;                  // gewaehlte Stufe aus TAKT_HZ
  bool formatFehler = false;      // letztes Formatieren ist gescheitert
  std::vector<Aufnahme> aufnahmen;  // auf der Karte, nach Nummer sortiert

  SdDiagnose diag;

  bool ok() const { return status == SdStatus::OK; }

  // Auch auf einer vollen Karte lassen sich Aufnahmen anhoeren und loeschen
  bool listeOffen() const { return ok() || !aufnahmen.empty(); }

  SdStatus pruefen() {
    SD.end();
    groesseGB = 0;
    takt = -1;
    formatFehler = false;
    aufnahmen.clear();
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    untersuche();
    if (diag.cmd0 != 1) status = SdStatus::KEINE_KARTE;
    else if (diag.start != 0) status = SdStatus::STARTFEHLER;
    else status = einrichten();
    SD_LOG("[SD] Status %d, %.1f GB, %u Aufnahmen, Takt %s MHz\n", (int)status, groesseGB, (unsigned)aufnahmen.size(),
           takt < 0 ? "-" : TAKT_NAME[takt]);
    return status;
  }

  // Schneller Dauertest: antwortet gerade eine Karte?
  bool antwortet() {
    SPI.beginTransaction(SPISettings(200000, MSBFIRST, SPI_MODE0));
    diag.cmd0 = aufwecken(3);
    SPI.endTransaction();
    return diag.cmd0 == 1;
  }

  // Loescht die Karte! Wird nur nach Rueckfrage auf dem Bildschirm aufgerufen,
  // und wirkt nur auf Karten ohne lesbares Dateisystem.
  SdStatus formatieren() {
    if (takt < 0) return status;
    const int t = takt;
    SD.end();
    bool fertig = SD.begin(SD_CS, SPI, TAKT_HZ[t], "/sd", 5, true);
    SD_LOG("[SD] Formatieren: %s\n", fertig ? "ok" : "fehlgeschlagen");
    pruefen();
    formatFehler = !fertig || status != SdStatus::OK;
    return status;
  }

  bool speichern(const int16_t* d, size_t n) {
    if (!ok()) return false;
    Aufnahme a;
    a.bytes = WAV_KOPF + n * 2;
    char pfad[PFAD_LAENGE];
    int nr = aufnahmen.empty() ? 1 : aufnahmen.back().nummer + 1;
    for (;; ++nr) {  // auch Dateien uebergehen, die nicht in der Liste stehen
      if (nr > MAX_NUMMER) return false;
      a.nummer = nr;
      pfadFuer(a, pfad);
      if (!SD.exists(pfad)) break;
    }
    File f = SD.open(pfad, "wx");  // x: niemals eine vorhandene Datei ueberschreiben
    if (!f) { status = SdStatus::SCHREIBFEHLER; return false; }
    uint8_t kopf[WAV_KOPF];
    wavKopfSchreiben(kopf, n * 2);
    bool gut = f.write(kopf, WAV_KOPF) == WAV_KOPF;
    const uint8_t* p = (const uint8_t*)d;
    size_t rest = n * 2;
    while (gut && rest) {
      size_t k = std::min<size_t>(rest, 8192);
      gut = f.write(p, k) == k;
      p += k; rest -= k;
    }
    f.close();
    if (!gut) { SD.remove(pfad); status = SdStatus::SCHREIBFEHLER; return false; }
    aufnahmen.push_back(a);
    return true;
  }

  bool loeschen(int index) {
    char pfad[PFAD_LAENGE];
    pfadFuer(aufnahmen[index], pfad);
    if (!SD.remove(pfad)) return false;
    aufnahmen.erase(aufnahmen.begin() + index);
    if (!ok() && schreibtest()) status = SdStatus::OK;  // war die Karte nur voll, geht es jetzt wieder
    return true;
  }

  // Leerer Name: die Aufnahme heisst wieder nur nach ihrer Nummer
  bool umbenennen(int index, const char* name) {
    Aufnahme neu = aufnahmen[index];
    snprintf(neu.name, sizeof(neu.name), "%s", name);
    char alt[PFAD_LAENGE], ziel[PFAD_LAENGE];
    pfadFuer(aufnahmen[index], alt);
    pfadFuer(neu, ziel);
    if (strcmp(alt, ziel) && !SD.rename(alt, ziel)) return false;
    aufnahmen[index] = neu;
    return true;
  }

  size_t laden(int index, int16_t* d, size_t max) {
    char pfad[PFAD_LAENGE];
    pfadFuer(aufnahmen[index], pfad);
    File f = SD.open(pfad, FILE_READ);
    if (!f) return 0;
    uint8_t kopf[WAV_KOPF];
    size_t n = 0;
    if (f.read(kopf, WAV_KOPF) == (int)WAV_KOPF && wavKopfPasst(kopf)) {
      size_t bytes = std::min<size_t>(f.size() - WAV_KOPF, max * 2);
      uint8_t* p = (uint8_t*)d;
      while (n < bytes) {
        int g = f.read(p + n, std::min<size_t>(bytes - n, 8192));
        if (g <= 0) break;
        n += g;
      }
    }
    f.close();
    return n / 2;
  }

 private:
  static constexpr size_t PFAD_LAENGE = DATEI_PUFFER + 16;
  static void pfadFuer(const Aufnahme& a, char (&s)[PFAD_LAENGE]) {
    int n = snprintf(s, sizeof(s), "%s/", ORDNER);
    dateiname(a, s + n, sizeof(s) - n);
  }

  // Schickt einen Befehl und liefert die erste Antwort (FF = keine). CS bleibt an.
  static uint8_t befehl(uint8_t cmd, uint32_t arg, uint8_t crc) {
    digitalWrite(SD_CS, HIGH);
    SPI.transfer(0xFF);
    digitalWrite(SD_CS, LOW);
    SPI.transfer(0xFF);
    SPI.transfer(0x40 | cmd);
    for (int i = 24; i >= 0; i -= 8) SPI.transfer(arg >> i);
    SPI.transfer(crc);
    uint8_t a = 0xFF;
    for (int i = 0; i < 10 && (a & 0x80); ++i) a = SPI.transfer(0xFF);
    return a;
  }

  static uint8_t aufwecken(int versuche) {
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    for (int i = 0; i < 20; ++i) SPI.transfer(0xFF);  // mindestens 74 Takte zum Aufwachen
    uint8_t a = 0xFF;
    for (int i = 0; i < versuche && a != 1; ++i) {
      a = befehl(0, 0, 0x95);
      if (a != 1) delay(5);
    }
    digitalWrite(SD_CS, HIGH);
    SPI.transfer(0xFF);
    return a;
  }

  void untersuche() {
    diag = SdDiagnose();
#ifdef ARDUINO
    // AXP192: LDO2 versorgt Display und SD-Karte
    if (M5.In_I2C.readRegister8(0x34, 0x03, 400000) == 0x03 && (M5.In_I2C.readRegister8(0x34, 0x12, 400000) & 0x04))
      diag.volt = 1.8f + 0.1f * (M5.In_I2C.readRegister8(0x34, 0x28, 400000) >> 4);
#endif
    SPI.beginTransaction(SPISettings(200000, MSBFIRST, SPI_MODE0));
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    diag.ruhe = SPI.transfer(0xFF);
    diag.cmd0 = aufwecken(10);
    if (diag.cmd0 == 1) {
      auto lies32 = [] { uint32_t v = 0; for (int i = 0; i < 4; ++i) v = v << 8 | SPI.transfer(0xFF); return v; };
      diag.cmd8 = befehl(8, 0x1AA, 0x87);
      if (diag.cmd8 == 1) lies32();
      uint32_t t0 = millis();
      do {
        befehl(55, 0, 0x65);
        diag.start = befehl(41, diag.cmd8 == 1 ? 0x40000000 : 0, diag.cmd8 == 1 ? 0x77 : 0xE5);
        if (diag.start == 1) delay(10);
      } while (diag.start == 1 && millis() - t0 < 2000);
      if (befehl(58, 0, 0xFD) <= 1) diag.ocr = lies32();
      if (diag.start == 0 && befehl(10, 0, 0x1B) == 0) {
        uint8_t b = 0xFF;
        for (int i = 0; i < 2000 && b == 0xFF; ++i) b = SPI.transfer(0xFF);
        if (b == 0xFE) {
          uint8_t cid[18];
          for (auto& c : cid) c = SPI.transfer(0xFF);
          for (int i = 0; i < 5; ++i) diag.name[i] = isprint(cid[3 + i]) ? cid[3 + i] : ' ';
        }
      }
    }
    digitalWrite(SD_CS, HIGH);
    SPI.transfer(0xFF);
    SPI.endTransaction();
    SD_LOG("[SD] Ruhe %02X CMD0 %02X CMD8 %02X ACMD41 %02X OCR %08X Name '%s' %.1f V\n", diag.ruhe, diag.cmd0,
                  diag.cmd8, diag.start, (unsigned)diag.ocr, diag.name, diag.volt);
  }

  static const char* formatErkennen(const uint8_t* s) {
    if (!memcmp(s + 3, "EXFAT", 5)) return "exFAT";
    if (!memcmp(s + 3, "NTFS", 4)) return "NTFS";
    if (!memcmp(s + 82, "FAT32", 5)) return "FAT32, aber beschaedigt";
    if (s[510] != 0x55 || s[511] != 0xAA) return "leer";
    switch (s[0x1C2]) {
      case 0x07: return "exFAT oder NTFS";
      case 0x0B: case 0x0C: return "FAT32, aber beschaedigt";
      case 0x01: case 0x04: case 0x06: case 0x0E: return "FAT16, aber beschaedigt";
      case 0xEE: return "GPT-Aufteilung";
      case 0x83: return "Linux";
    }
    return "unbekannt";
  }

  // Liest bei jedem Takt viele Sektoren und zaehlt Fehler. Erst wenn das Lesen
  // zuverlaessig klappt, darf ein falsches Dateisystem gemeldet werden.
  int leseFehler(uint32_t hz) {
    static uint8_t a[512], b[512];
    uint8_t nr = sdcard_init(SD_CS, &SPI, hz);
    if (nr == 0xFF) return 99;
    sdcard_type_t typ = CARD_UNKNOWN;
    for (int i = 0; i < 2 && (typ == CARD_UNKNOWN || typ == CARD_NONE); ++i) {
      if (i) { sdcard_unmount(nr); delay(50); }
      sdcard_mount(nr, "/sd", 5, false);  // startet die Karte, Dateisystem ist hier egal
      typ = sdcard_type(nr);
    }
    int f = 99;
    if (typ == CARD_SD || typ == CARD_SDHC || typ == CARD_MMC) {
      uint32_t sektoren = sdcard_num_sectors(nr);
      groesseGB = sektoren * 512.0f / 1e9f;
      f = 0;
      for (int i = 0; i < PROBEN && f < 3; ++i) {
        // jeden Sektor zweimal lesen, beide Male muss dasselbe herauskommen
        uint32_t sektor = i ? (sektoren / PROBEN) * i : 0;
        if (!sd_read_raw(nr, a, sektor) || !sd_read_raw(nr, b, sektor) || memcmp(a, b, 512)) ++f;
        else if (i == 0) diag.format = formatErkennen(a);
      }
    }
    sdcard_unmount(nr);
    sdcard_uninit(nr);
    return f;
  }

  SdStatus einrichten() {
    SdStatus ergebnis = SdStatus::WACKLIG;
    int lesbar = -1;
    for (int t = 0; t < TAKTE; ++t) {
      diag.fehler[t] = leseFehler(TAKT_HZ[t]);
      SD_LOG("[SD] %s MHz: %d Fehler\n", TAKT_NAME[t], diag.fehler[t]);
      if (diag.fehler[t] != 0) continue;
      takt = t;
      bool da = false;
      for (int i = 0; i < 3 && !da; ++i) da = SD.begin(SD_CS, SPI, TAKT_HZ[t]);
      if (!da) return SdStatus::KEIN_FAT32;
      if (schreibtest()) { auflisten(); return SdStatus::OK; }
      SD.end();
      ergebnis = SdStatus::SCHREIBFEHLER;  // vielleicht klappt es langsamer
      if (lesbar < 0) lesbar = t;
    }
    if (lesbar >= 0 && SD.begin(SD_CS, SPI, TAKT_HZ[lesbar])) { takt = lesbar; auflisten(); }
    return ergebnis;
  }

  bool schreibtest() {
    if (!SD.exists(ORDNER) && !SD.mkdir(ORDNER)) return false;
    const char* pfad = "/talkboy/test.tmp";
    File f = SD.open(pfad, FILE_WRITE);
    if (!f) return false;
    static uint8_t block[512], zurueck[512];
    bool gut = true;
    for (int n = 0; n < 32 && gut; ++n) {
      for (int i = 0; i < 512; ++i) block[i] = (uint8_t)(i * 7 + n * 13);
      gut = f.write(block, 512) == 512;
    }
    f.close();
    f = SD.open(pfad, FILE_READ);
    gut = gut && f;
    for (int n = 0; n < 32 && gut; ++n) {
      for (int i = 0; i < 512; ++i) block[i] = (uint8_t)(i * 7 + n * 13);
      gut = f.read(zurueck, 512) == 512 && !memcmp(block, zurueck, 512);
    }
    if (f) f.close();
    SD.remove(pfad);
    return gut;
  }

  void auflisten() {
    File ordner = SD.open(ORDNER);
    if (!ordner) return;
    bool istOrdner = false;
    for (;;) {
      const auto pfad = ordner.getNextFileName(&istOrdner);
      if (!pfad.length()) break;
      Aufnahme a;
      if (istOrdner || !dateinameLesen(strrchr(pfad.c_str(), '/') + 1, a)) continue;
      File f = SD.open(pfad.c_str(), FILE_READ);
      if (f) a.bytes = f.size();  // eine unlesbare Datei steht mit 0 s in der Liste
      f.close();
      aufnahmen.push_back(a);
    }
    std::sort(aufnahmen.begin(), aufnahmen.end(),
              [](const Aufnahme& a, const Aufnahme& b) { return a.nummer < b.nummer; });
  }
};

// Beim Druck auf Reset behaelt die SD-Karte ihren Strom und kann haengen bleiben.
// Deshalb wird sie beim Start einmal kurz stromlos gemacht (nur Stromchip AXP192).
static void sdNeustarten() {
#ifdef ARDUINO
  constexpr int PORT = 1, ADRESSE = 0x34, I2C_HZ = 400000;
  lgfx::i2c::init(PORT, 21, 22);
  auto id = lgfx::i2c::readRegister8(PORT, ADRESSE, 0x03, I2C_HZ);
  if (id.has_value() && id.value() == 0x03) {
    const int leitungen[] = {SD_CS, SD_SCK, SD_MOSI, 5, 15};  // 5 und 15 gehoeren zum Display
    for (int p : leitungen) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
    lgfx::i2c::writeRegister8(PORT, ADRESSE, 0x12, 0x00, (uint8_t)~0x04, I2C_HZ);  // LDO2 aus
    delay(250);
    digitalWrite(SD_CS, HIGH);
    digitalWrite(5, HIGH);
    lgfx::i2c::writeRegister8(PORT, ADRESSE, 0x12, 0x04, 0xFF, I2C_HZ);  // LDO2 an
    delay(50);
  }
  lgfx::i2c::release(PORT);
#endif
}
