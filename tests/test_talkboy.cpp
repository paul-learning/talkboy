// Tests fuer alles, was ohne Core2 laeuft: Klang, Dateiformat, Bedienregeln, Bildschirmaufteilung.
// Start: make -C tests
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <initializer_list>
#include <utility>
#include <vector>
#include "../talkboy/effekte.h"
#include "../talkboy/geraete.h"
#include "../talkboy/lautheit.h"
#include "../talkboy/layout.h"
#include "../talkboy/regler.h"
#include "../talkboy/tastatur.h"
#include "../talkboy/umrechnen.h"
#include "../talkboy/version.h"
#include "../talkboy/wav.h"
#include "../talkboy/wlan.h"

static int fehler = 0, geprueft = 0;
#define PRUEFE(bedingung, ...)                                       \
  do {                                                               \
    ++geprueft;                                                      \
    if (!(bedingung)) {                                              \
      ++fehler;                                                      \
      printf("FEHLER %s:%d: %s  ", __FILE__, __LINE__, #bedingung);  \
      printf(__VA_ARGS__);                                           \
      printf("\n");                                                  \
    }                                                                \
  } while (0)

using Ton = std::vector<int16_t>;

static Ton summton(float hz, float sekunden, float pegel, int obertoene = 1) {
  Ton d((size_t)(RATE * sekunden));
  for (size_t i = 0; i < d.size(); ++i) {
    double s = 0;
    for (int h = 1; h <= obertoene; ++h) s += sin(2 * M_PI * hz * h * i / RATE) / h;
    d[i] = (int16_t)(s * pegel * 32767 / (obertoene > 1 ? 2 : 1));
  }
  return d;
}

static Ton spiele(const Ton& ein, Effekt e, float tempo) {
  static Abspieler p;
  p.effekt = e;
  p.tempo = tempo;
  p.start(ein.data(), ein.size());
  Ton aus;
  int16_t block[256];
  while (p.fuelle(block, 256) && aus.size() < RATE * 60u) aus.insert(aus.end(), block, block + 256);
  return aus;
}

static double effektivwert(const Ton& d, size_t von = 0, size_t bis = SIZE_MAX) {
  bis = std::min(bis, d.size());
  double s = 0;
  for (size_t i = von; i < bis; ++i) s += (double)d[i] * d[i];
  return bis > von ? sqrt(s / (bis - von)) / 32768 : 0;
}

static int spitze(const Ton& d) {
  int m = 0;
  for (int v : d) m = std::max(m, abs(v));
  return m;
}

// Grundton per Autokorrelation
static float grundton(const Ton& d, size_t ab) {
  const int N = 4000;
  double best = 0;
  int bei = 0;
  for (int l = RATE / 700; l < RATE / 60; ++l) {
    double s = 0;
    for (int i = 0; i < N; ++i) s += (double)d[ab + i] * d[ab + i + l];
    if (s > best * 1.03) { best = s; bei = l; }
  }
  return bei ? (float)RATE / bei : 0;
}

// Anteil von allem, was nicht der Sinus selbst ist
static double klirrfaktor(const Ton& d, float hz) {
  double a = 0, b = 0, e = 0;
  const size_t n = RATE, ab = d.size() - n;  // die letzte Sekunde, eingeschwungen
  for (size_t i = ab; i < d.size(); ++i) {
    double w = 2 * M_PI * hz * i / RATE;
    a += d[i] * sin(w); b += d[i] * cos(w); e += (double)d[i] * d[i];
  }
  double ton = 2 * (a * a + b * b) / n;
  return sqrt(fabs(e - ton) / ton);
}

static bool nahe(float a, float b, float anteil) { return fabsf(a - b) <= b * anteil; }

static void testEffekte() {
  const Ton stimme = summton(220, 2, 0.6f, 7);
  float f = grundton(spiele(stimme, FX_NORMAL, 1), 6000);
  PRUEFE(nahe(f, 220, 0.03f), "%.0f Hz", f);
  f = grundton(spiele(stimme, FX_TIEF, 1), 6000);
  PRUEFE(nahe(f, 220 * 0.72f, 0.05f), "%.0f Hz", f);
  f = grundton(spiele(stimme, FX_HOCH, 1), 6000);
  PRUEFE(nahe(f, 220 * 1.55f, 0.05f), "%.0f Hz", f);
  f = grundton(spiele(stimme, FX_NORMAL, 2), 6000);
  PRUEFE(nahe(f, 440, 0.03f), "%.0f Hz", f);

  // Tonhoehe aendern darf die Dauer nicht aendern, das Tempo schon
  for (Effekt e : {FX_NORMAL, FX_TIEF, FX_HOCH, FX_ROBOTER}) {
    float s = spiele(stimme, e, 1).size() / (float)RATE;
    PRUEFE(s > 2.0f && s < 2.2f, "Effekt %d: %.2f s", e, s);
    s = spiele(stimme, e, 0.5f).size() / (float)RATE;
    PRUEFE(s > 4.0f && s < 4.2f, "Effekt %d halbes Tempo: %.2f s", e, s);
  }
  Ton echo = spiele(stimme, FX_ECHO, 1);
  PRUEFE(effektivwert(echo, RATE * 2 + RATE / 10, RATE * 2 + RATE / 2) > 0.02, "Echo klingt nicht nach");

  // Randfaelle: leer, ein Wert, Stille
  for (size_t n : {(size_t)0, (size_t)1, (size_t)100}) {
    for (int e = 0; e < FX_ANZAHL; ++e) {
      Ton aus = spiele(Ton(n, 0), (Effekt)e, 1);
      PRUEFE(aus.size() < RATE * 2u && spitze(aus) == 0, "n=%zu Effekt %d", n, e);
    }
  }
}

static void testAufbereiten() {
  Ton leise = summton(300, 1, 0.08f);
  for (auto& v : leise) v += 1500;  // Gleichanteil vom Mikrofon
  leise[100] = 30000;               // Einschaltknacks
  aufnahmeAufbereiten(leise.data(), leise.size());
  double mittel = 0;
  for (int v : leise) mittel += v;
  mittel /= leise.size();
  PRUEFE(fabs(mittel) < 50, "Gleichanteil %.0f", mittel);
  double e = effektivwert(leise, RATE / 4, RATE * 3 / 4);
  PRUEFE(e > 0.4 && e < 0.7, "Pegel %.2f", e);
  PRUEFE(abs(leise.front()) < 50 && abs(leise.back()) < 50, "Raender nicht ausgeblendet");
  aufnahmeAufbereiten(nullptr, 0);
}

static void testLautheit() {
  auto lauter1 = [](Ton d) {
    static Lautheit l;
    l.start();
    l.verarbeiteBlock(d.data(), d.size());
    return d;
  };
  // Bezug: gleicher Pegel am Verstaerker ohne Bearbeitung
  auto gewinn = [&](const Ton& d) { return effektivwert(lauter1(d), RATE / 2) / (effektivwert(d, RATE / 2) * Lautheit::PEGEL); };

  double leise = gewinn(summton(800, 1, 0.1f)), laut = gewinn(summton(800, 1, 0.8f));
  PRUEFE(leise > 3, "leise Stellen nur x%.1f", leise);
  PRUEFE(laut > 1 && laut < leise, "laute Stellen x%.1f", laut);
  double bass = gewinn(summton(80, 1, 0.1f));
  PRUEFE(bass < leise / 4, "Bass x%.1f", bass);
  double rauschen = gewinn(summton(800, 1, 0.003f));  // etwa -50 dB
  PRUEFE(rauschen < 1, "Rauschen x%.1f", rauschen);
  double k = klirrfaktor(lauter1(summton(500, 2, 0.35f)), 500);
  PRUEFE(k < 0.08, "Klirrfaktor mittel %.0f %%", k * 100);
  k = klirrfaktor(lauter1(summton(500, 2, 0.75f)), 500);
  PRUEFE(k < 0.13, "Klirrfaktor laut %.0f %%", k * 100);
  int s = spitze(lauter1(summton(800, 1, 1.0f)));
  PRUEFE(s <= 32767 * Lautheit::PEGEL + 1, "Spitze %d", s);
  PRUEFE(spitze(lauter1(Ton(RATE, 0))) == 0, "Stille bleibt still");
}

static void testWav() {
  uint8_t k[WAV_KOPF];
  wavKopfSchreiben(k, 32000);
  const uint8_t soll[WAV_KOPF] = {'R', 'I', 'F', 'F', 0x24, 0x7D, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                  16, 0, 0, 0, 1, 0, 1, 0, 0x80, 0x3E, 0, 0, 0, 0x7D, 0, 0, 2, 0, 16, 0,
                                  'd', 'a', 't', 'a', 0, 0x7D, 0, 0};
  PRUEFE(!memcmp(k, soll, WAV_KOPF), "Kopf weicht ab");
  PRUEFE(wavKopfPasst(k), "eigener Kopf abgelehnt");
  for (int i : {0, 22, 24, 34, 36}) {  // RIFF, Kanaele, Abtastrate, Bits, data
    uint8_t falsch[WAV_KOPF];
    memcpy(falsch, k, WAV_KOPF);
    falsch[i] ^= 3;
    PRUEFE(!wavKopfPasst(falsch), "falsches Byte %d angenommen", i);
  }
}

static void testDateinamen() {
  char datei[DATEI_PUFFER];
  const std::initializer_list<std::pair<Aufnahme, const char*>> paare = {
      {{1, "", 0}, "A0001.wav"}, {{42, "Oma", 0}, "A0042 Oma.wav"}, {{9999, "Lied (2) & x", 0}, "A9999 Lied (2) & x.wav"},
      {{7, "K\xE4se, \xDC" "bung. \xDF", 0}, "A0007 K\u00E4se, \u00DCbung. \u00DF.wav"},
      {{8, "Oma: \"Ja?\"", 0}, "A0008 Oma\uFF1A \uFF02Ja\uFF1F\uFF02.wav"},
      {{9, "1234567890123456789012345678901234567890", 0}, "A0009 1234567890123456789012345678901234567890.wav"}};
  for (const auto& [soll, name] : paare) {
    dateiname(soll, datei, sizeof(datei));
    PRUEFE(!strcmp(datei, name), "%s statt %s", datei, name);
    Aufnahme a;
    PRUEFE(dateinameLesen(name, a) && a.nummer == soll.nummer && !strcmp(a.name, soll.name), "%s", name);
  }
  for (const char* n : {"", ".wav", "A0000.wav", "A1.wav", "A0001.wav.bak", "test.tmp", "._A0001.wav", "B0001.wav",
                        "A0001 .wav", "A0001  Oma.wav", "A0001 Oma .wav", "A0001Oma.wav", "A00012.wav", "A-001.wav",
                        "A0001 12345678901234567890123456789012345678901.wav",
                        "A0001 Caf\u00E9.wav", "A0001 M\xFCller.wav", "A0001 \xC3.wav", "A0001 \xEF\xBC.wav", "A0001 \uFF21.wav"}) {
    Aufnahme a;
    PRUEFE(!dateinameLesen(n, a), "'%s' angenommen", n);
  }
  Aufnahme a{7, "", WAV_KOPF + RATE * 2 * 3};
  char titel[TITEL_PUFFER];
  a.titel(titel, sizeof(titel));
  PRUEFE(!strcmp(titel, "Aufnahme 7") && a.sekunden() == 3, "%s %.1f s", titel, a.sekunden());
  strcpy(a.name, "Oma");
  a.titel(titel, sizeof(titel));
  PRUEFE(!strcmp(titel, "Oma"), "%s", titel);
  // Der laengste Name aus den Zeichen mit den meisten Bytes passt ueberall ganz hinein
  Aufnahme lang{9999, "", 0}, wieder;
  memset(lang.name, '\xE4', NAME_LAENGE);
  lang.titel(titel, sizeof(titel));
  PRUEFE(strlen(titel) == NAME_LAENGE * 2, "%s", titel);
  memset(lang.name, ':', NAME_LAENGE);
  dateiname(lang, datei, sizeof(datei));
  PRUEFE(strlen(datei) == DATEI_PUFFER - 1 && dateinameLesen(datei, wieder) && !strcmp(lang.name, wieder.name), "%s", datei);
  strcpy(a.name, "Oma");
  a.titel(titel, sizeof(titel));
  PRUEFE(!strcmp(titel, "Oma") && Aufnahme().sekunden() == 0, "%s", titel);
}

static void testTastatur() {
  auto tippe = [](const char* tasten) {
    static NamensEingabe e;
    e.beginnen("");
    for (; *tasten; ++tasten) e.tippen(*tasten);
    e.abschliessen();
    return e.text;
  };
  for (auto [tasten, soll] : std::initializer_list<std::pair<const char*, const char*>>{
           {"oMA", "oMA"}, {"  Oma  X", "Oma X"}, {"Oma ", "Oma"}, {"\b", ""}, {"AB\b\b\bC", "C"}, {" ", ""},
           {"\xE4\xF6\b", "\xE4"}, {"1234567890123456789012345678901234567890X", "1234567890123456789012345678901234567890"}})
    PRUEFE(!strcmp(tippe(tasten), soll), "'%s' statt '%s'", tippe(tasten), soll);

  // Jede Taste muss einen Namen ergeben, der sich speichern und wieder lesen laesst
  bool da[256] = {};
  for (Ebene e : {Ebene::KLEIN, Ebene::GROSS, Ebene::ZIFFERN, Ebene::ZEICHEN}) {
    for (int i = 0; i < NAME_TASTEN; ++i) {
      const char c = namenZeichen(i, e);
      if (!c) continue;
      da[(uint8_t)c] = true;
      if (c == TASTE_ZURUECK || c == ' ') continue;
      const char tasten[2] = {c, 0};
      Aufnahme a{5, "", 0}, b;
      strcpy(a.name, tippe(tasten));
      char datei[DATEI_PUFFER];
      dateiname(a, datei, sizeof(datei));
      PRUEFE(a.name[0] == c && dateinameLesen(datei, b) && !strcmp(a.name, b.name), "%s", datei);
      PRUEFE(!strpbrk(datei, "\\/:*?\"<>|"), "'%s' ist in FAT32 verboten", datei);
    }
    PRUEFE(namenZeichen(NAME_TASTEN - 1, e) == TASTE_ZURUECK, "Loeschtaste");
    PRUEFE(namenZeichen(NAME_TASTEN - 2, e) == ' ', "Leertaste");
  }
  for (int c = 0x20; c <= 0x7E; ++c) PRUEFE(da[c], "'%c' fehlt", c);
  for (const char* c = "\xE4\xF6\xFC\xDF\xC4\xD6\xDC"; *c; ++c) PRUEFE(da[(uint8_t)*c], "%02X fehlt", (uint8_t)*c);

  // Gross am Wortanfang, danach klein, und von Hand gilt bis zum Leerzeichen
  NamensEingabe e;
  e.beginnen("");
  PRUEFE(e.ebene == Ebene::GROSS, "Anfang");
  e.tippen('\xD6');
  PRUEFE(e.ebene == Ebene::KLEIN, "im Wort");
  e.buchstaben();
  e.tippen('X');
  PRUEFE(e.ebene == Ebene::GROSS, "von Hand gross");
  e.tippen(' ');
  e.buchstaben();
  e.tippen('v');
  PRUEFE(e.ebene == Ebene::KLEIN, "von Hand klein");
  e.tippen(' ');
  PRUEFE(e.ebene == Ebene::GROSS, "naechstes Wort");
  e.zeichen();
  e.tippen('"');
  PRUEFE(e.ebene == Ebene::ZIFFERN, "Zeichen bleiben stehen");
  e.zeichen();
  PRUEFE(e.ebene == Ebene::ZEICHEN, "zweite Ebene");
  e.buchstaben();
  PRUEFE(e.ebene == Ebene::GROSS && !strcmp(e.text, "\xD6X v \""), "nach Anfuehrungszeichen gross");
  e.beginnen("");
  e.tippen('T');
  e.buchstaben();
  e.zeichen();
  e.tippen('-');
  e.zeichen();
  e.buchstaben();
  PRUEFE(e.ebene == Ebene::GROSS, "von Hand gross ueberlebt den Umweg ueber die Zeichen");
  e.beginnen("Oma");
  PRUEFE(e.ebene == Ebene::KLEIN && !strcmp(e.text, "Oma"), "vorhandener Name");
}

static void testPasswort() {
  char p[PASSWORT_MAX + 1] = "";
  for (const char* c = " aB\b$ 1 "; *c; ++c) passwortEingeben(p, *c);
  PRUEFE(!strcmp(p, " a$ 1 "), "'%s'", p);
  for (int i = 0; i < 100; ++i) passwortEingeben(p, 'x');
  PRUEFE(strlen(p) == PASSWORT_MAX, "%zu", strlen(p));
  for (int i = 0; i < 100; ++i) passwortEingeben(p, TASTE_ZURUECK);
  PRUEFE(!p[0], "nicht leer");

  // Jedes druckbare Zeichen muss erreichbar sein, sonst laesst sich manches WLAN nicht einrichten
  bool da[128] = {};
  Ebene e = Ebene::KLEIN;
  for (Ebene naechste : {ebeneBuchstaben(e), ebeneZeichen(e), ebeneZeichen(ebeneZeichen(e)), e}) {
    for (int i = 0; i < TASTEN_ANZAHL; ++i) da[(int)passwortZeichen(i, naechste)] = true;
    PRUEFE(passwortZeichen(TASTEN_ANZAHL - 1, naechste) == TASTE_ZURUECK, "Loeschtaste");
  }
  for (int c = 0x20; c <= 0x7E; ++c) PRUEFE(da[c], "'%c' fehlt", c);
  PRUEFE(ebeneBuchstaben(Ebene::ZEICHEN) == Ebene::KLEIN && ebeneBuchstaben(Ebene::GROSS) == Ebene::KLEIN, "zurueck");
}

static void testWlan() {
  auto netz = [](const char* name, int signal) {
    WlanNetz n;
    snprintf(n.name, sizeof(n.name), "%s", name);
    n.signal = signal;
    return n;
  };
  std::vector<WlanNetz> l = {netz("Nachbar", -80), netz("Zuhause", -75), netz("", -30), netz("Zuhause", -50)};
  netzeOrdnen(l);
  PRUEFE(l.size() == 2 && !strcmp(l[0].name, "Zuhause") && l[0].signal == -50 && !strcmp(l[1].name, "Nachbar"), "Liste");
  char s[SSID_LAENGE + 1];
  nameAnzeigen("Caf\xC3\xA9 M\xC3\xBCller", s);
  PRUEFE(!strcmp(s, "Caf? M?ller"), "%s", s);
  nameAnzeigen("12345678901234567890123456789012", s);
  PRUEFE(strlen(s) == SSID_LAENGE, "%s", s);
  PRUEFE(signalBalken(-40) == 4 && signalBalken(-75) == 2 && signalBalken(-95) == 1, "Balken");
}

static void testGeraete() {
  auto geraet = [](uint8_t nr, const char* name, int signal) {
    BtGeraet g;
    g.adresse = {0xA0, 0, 0, 0, 0, nr};
    geraetBenennen(g, name, strlen(name));
    g.signal = signal;
    return g;
  };
  // Klassen echter Geraete: Lautsprecher, Kopfhoerer, Handy, Laptop, Tastatur
  PRUEFE(istAudioGeraet(0x240414) && istAudioGeraet(0x240418), "Audio");
  PRUEFE(!istAudioGeraet(0x5A020C) && !istAudioGeraet(0x2A010C) && !istAudioGeraet(0x002540), "kein Audio");

  const std::vector<BtGeraet> gefunden = {geraet(1, "Leise", -80), geraet(2, "", -50), geraet(3, "Box", -70)};
  std::vector<BtGeraet> l = gefunden;
  geraeteOrdnen(l, nullptr);
  PRUEFE(l.size() == 3 && l[0].adresse[5] == 2 && l[1].adresse[5] == 3 && l[2].adresse[5] == 1, "nach Signal");
  l = gefunden;
  BtGeraet gemerkt = geraet(1, "Alt", 0);
  geraeteOrdnen(l, &gemerkt);
  PRUEFE(l.size() == 3 && l[0].adresse[5] == 1 && !strcmp(l[0].name, "Leise") && l[0].signal == -80, "gemerktes oben");
  gemerkt = geraet(2, "Kueche", 0);
  geraeteOrdnen(l, &gemerkt);
  PRUEFE(l.size() == 3 && !strcmp(l[0].name, "Kueche"), "gemerkter Name ersetzt fehlenden");
  gemerkt = geraet(9, "Aus", 0);
  geraeteOrdnen(l, &gemerkt);
  PRUEFE(l.size() == 4 && !strcmp(l[0].name, "Aus"), "gemerktes fehlt in der Suche");
  PRUEFE(geraetFinden(l, gemerkt.adresse) == &l[0] && !geraetFinden(l, geraet(7, "", 0).adresse), "finden");

  char s[SSID_LAENGE + 1];
  geraetTitel(geraet(2, "", 0), s);
  PRUEFE(!strcmp(s, "A0:00:00:00:00:02"), "%s", s);
  geraetTitel(geraet(2, "JBL Caf\xC3\xA9 mit einem viel zu langen Namen", 0), s);
  PRUEFE(!strncmp(s, "JBL Caf? mit", 12) && strlen(s) < SSID_LAENGE, "%s", s);
}

static void testUmrechner() {
  // In ungleichen Bloecken muss dasselbe herauskommen wie am Stueck
  const Ton ein = summton(1000, 1, 0.5f);
  auto rechne = [&](std::initializer_list<size_t> bloecke) {
    Umrechner u;
    Ton aus;
    size_t i = 0;
    while (i < ein.size()) {
      for (size_t n : bloecke) {
        n = std::min(n, ein.size() - i);
        Ton b(Umrechner::maximum(n));
        const size_t m = u.rechne(ein.data() + i, n, b.data());
        PRUEFE(m <= b.size(), "%zu Werte aus %zu", m, n);
        aus.insert(aus.end(), b.begin(), b.begin() + m);
        i += n;
      }
    }
    return aus;
  };
  const Ton aus = rechne({ein.size()});
  PRUEFE(aus.size() == (size_t)BT_RATE, "%zu Werte in einer Sekunde", aus.size());
  PRUEFE(aus == rechne({768}) && aus == rechne({1, 7, 768, 100}), "Bloecke");

  // Der Ton bleibt derselbe: mit einem idealen Sinus vergleichen
  double a = 0, b = 0, e = 0;
  const size_t ab = 1000, n = BT_RATE / 2;
  for (size_t i = ab; i < ab + n; ++i) {
    const double w = 2 * M_PI * 1000 * i / BT_RATE;
    a += aus[i] * sin(w); b += aus[i] * cos(w); e += (double)aus[i] * aus[i];
  }
  const double ton = 2 * (a * a + b * b) / n;
  PRUEFE(sqrt(fabs(e - ton) / ton) < 0.01, "Fehler %.2f %%", 100 * sqrt(fabs(e - ton) / ton));
  PRUEFE(fabs(sqrt(2 * ton / n) / 32767 - 0.5) < 0.01, "Pegel %.3f", sqrt(2 * ton / n) / 32767);

  // Voll ausgesteuertes Rechteck: die Kurve schwingt ueber und darf nicht umschlagen
  Ton eckig(400), raus(Umrechner::maximum(400));
  for (size_t i = 0; i < eckig.size(); ++i) eckig[i] = i / 8 % 2 ? 32767 : -32768;
  Umrechner u;
  raus.resize(u.rechne(eckig.data(), eckig.size(), raus.data()));
  int sprung = 0;
  for (size_t i = 30; i + 1 < raus.size(); ++i) sprung += abs(raus[i + 1] - raus[i]) > 50000;
  PRUEFE(!sprung, "%d Spruenge", sprung);
}

static void testTonpuffer() {
  int16_t speicher[100], d[100], aus[100];
  Tonpuffer p;
  p.einrichten(speicher, 100);
  int16_t rein = 0, raus = 0;
  bool gleich = true;
  for (int runde = 0; runde < 50; ++runde) {  // laeuft dabei oft ueber das Ende
    const size_t n = 10 + runde % 40;
    for (size_t i = 0; i < n; ++i) d[i] = rein + i;
    if (p.schreibe(d, n)) rein += n;
    const size_t m = p.lies(aus, 30);
    for (size_t i = 0; i < m; ++i) gleich &= aus[i] == raus++;
  }
  PRUEFE(gleich, "Reihenfolge");
  p.leeren();
  PRUEFE(p.leer() && p.frei() == 100 && !p.lies(aus, 10), "leer");
  PRUEFE(!p.schreibe(d, 101) && p.leer() && p.schreibe(d, 100) && !p.frei() && !p.schreibe(d, 1), "voll");
}

static void testVersion() {
  char tag[TAG_LAENGE + 1], v[TAG_LAENGE + 1];
  PRUEFE(tagAusAdresse("https://github.com/paul-learning/talkboy/releases/tag/test-5", tag) && !strcmp(tag, "test-5"), "Tag");
  for (const char* a : {"https://github.com/paul-learning/talkboy/releases", "x/releases/tag/", "x/releases/tag/a/../b",
                        "x/releases/tag/viel-zu-langer-name-fuer-das-feld", ""})
    PRUEFE(!tagAusAdresse(a, tag), "%s", a);
  versionAusTag("test-12", v);
  PRUEFE(!strcmp(v, "Test 12"), "%s", v);
  PRUEFE(istNeuer("Test 6", "Test 5") && istNeuer("Test 10", "Test 9"), "neuer");
  PRUEFE(!istNeuer("Test 5", "Test 5") && !istNeuer("Test 4", "Test 5") && !istNeuer("Test 9", "Test 10"), "nicht neuer");
  PRUEFE(istNeuer("Fassung 1", "Test 9"), "andere Reihe");
}

static void testListe() {
  PRUEFE(listenAnfang(-1, 4) == 0 && listenAnfang(3, 4) == 0 && listenAnfang(4, 4) == 4, "Anfang");
  PRUEFE(listeBlaettern(0, -1, 4, 9) == 0 && listeBlaettern(4, -1, 4, 9) == 0, "zurueck");
  PRUEFE(listeBlaettern(4, 1, 4, 9) == 8 && listeBlaettern(8, 1, 4, 9) == 8 && listeBlaettern(0, 1, 4, 4) == 0, "vor");
  PRUEFE(listeBlaettern(0, 1, 4, 0) == 0, "leere Liste");
  PRUEFE(indexNachLoeschen(3, 1) == 2 && indexNachLoeschen(1, 3) == 1 && indexNachLoeschen(2, 2) == -1 &&
         indexNachLoeschen(-1, 0) == -1, "Index nach Loeschen");
}

static void testRegler() {
  PRUEFE(tempoAusAnteil(0) == TEMPO_MIN && tempoAusAnteil(-1) == TEMPO_MIN, "unteres Ende");
  PRUEFE(nahe(tempoAusAnteil(1), TEMPO_MAX, 0.001f) && nahe(tempoAusAnteil(9), TEMPO_MAX, 0.001f), "oberes Ende");
  PRUEFE(tempoAusAnteil(0.5f) == 1.0f && tempoAusAnteil(0.52f) == 1.0f, "Mitte rastet nicht ein");
  for (float a : {0.0f, 0.2f, 0.8f, 1.0f}) PRUEFE(fabsf(anteilAusTempo(tempoAusAnteil(a)) - a) < 0.001f, "%.1f", a);
  PRUEFE(lauter(LAUTSTAERKE_MAX, 1) == LAUTSTAERKE_MAX && lauter(0, -1) == 0 && lauter(5, 1) == 6, "Grenzen");
  PRUEFE(lautsprecherWert(0) == 0 && lautsprecherWert(LAUTSTAERKE_MAX) == 255, "Lautsprecherwert");
  PRUEFE(bluetoothPegel(0) == 0 && bluetoothPegel(LAUTSTAERKE_MAX) == 1 && bluetoothPegel(5) == 0.25f, "Bluetooth-Pegel");
  Effekt e = FX_NORMAL;
  for (int i = 0; i < FX_ANZAHL; ++i) {
    PRUEFE(e == i, "Reihenfolge");
    e = naechsterEffekt(e);
  }
  PRUEFE(e == FX_NORMAL, "Runde schliesst sich nicht");
}

static void testLayout() {
  std::vector<Feld> haupt = {F_SD, F_LISTE, F_EINSTELLUNGEN, F_ZURUECK, F_INFO, F_VOR, F_TEMPO, F_LEISER, F_LAUTSTAERKE, F_LAUTER, F_REC, F_PLAY};
  for (int i = 0; i < FX_ANZAHL; ++i) haupt.push_back(fxFeld(i));
  std::vector<Feld> liste = {F_LISTE_KOPF, F_HOCH, F_RUNTER, F_L_ZURUECK, F_L_PLAY, F_L_NAME, F_L_LOESCHEN};
  std::vector<Feld> wlan = {F_LISTE_KOPF, F_HOCH, F_RUNTER, F_W_ZURUECK, F_W_SUCHEN, F_W_VERGESSEN};
  for (int i = 0; i < LISTE_ZEILEN; ++i) for (auto* s : {&liste, &wlan}) s->push_back(listenFeld(i));
  std::vector<Feld> tastatur = {F_EINGABE, F_T_ABBRUCH, F_T_BUCHSTABEN, F_T_ZEICHEN, F_T_FERTIG}, passwort = tastatur;
  for (int i = 0; i < NAME_TASTEN; ++i) tastatur.push_back(tastenFeld(i, NAME_SPALTEN));
  for (int i = 0; i < TASTEN_ANZAHL; ++i) passwort.push_back(tastenFeld(i, TASTEN_SPALTEN));
  std::vector<Feld> einstellungen = {F_LISTE_KOPF, F_E_WLAN, F_E_BLUETOOTH, F_E_UPDATE, F_E_ZURUECK};
  const Feld &ja = F_LOESCHEN_JA, &weg = F_L_LOESCHEN;
  PRUEFE(ja.x + ja.w < weg.x || weg.x + weg.w < ja.x, "Doppeltipp auf Loeschen wuerde loeschen");
  for (const auto& seite : {haupt, liste, tastatur, wlan, passwort, einstellungen, std::vector<Feld>{F_SD_LINKS, F_SD_RECHTS}}) {
    for (size_t i = 0; i < seite.size(); ++i) {
      const Feld& a = seite[i];
      PRUEFE(a.x >= 0 && a.y >= 0 && a.x + a.w <= BREITE && a.y + a.h <= HOEHE, "Feld %zu ragt hinaus", i);
      for (size_t j = i + 1; j < seite.size(); ++j) {
        const Feld& b = seite[j];
        bool frei = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
        PRUEFE(frei, "Felder %zu und %zu ueberlappen", i, j);
      }
    }
  }
  // Lautstaerke: Trefferflaeche deckt die Taste ab, ist gross genug und stoert keine Nachbarn
  for (auto [taste, flaeche] : {std::pair<Feld, Feld>{F_LEISER, T_LEISER}, {F_LAUTER, T_LAUTER}}) {
    PRUEFE(flaeche.trifft(taste.x, taste.y) && flaeche.trifft(taste.x + taste.w - 1, taste.y + taste.h - 1), "Taste");
    PRUEFE(flaeche.w >= 48 && flaeche.h >= 48, "%d x %d", flaeche.w, flaeche.h);
    PRUEFE(flaeche.x >= F_TEMPO.x + F_TEMPO.w && flaeche.y >= fxFeld(0).y + fxFeld(0).h &&
           flaeche.y + flaeche.h <= F_PLAY.y && flaeche.x + flaeche.w <= BREITE, "Nachbarn");
  }
  PRUEFE(T_LEISER.x + T_LEISER.w <= T_LAUTER.x, "Lautstaerke-Flaechen ueberlappen");
  PRUEFE(F_TEMPO.trifft(TEMPO_X0, TEMPO_Y) && F_TEMPO.trifft(TEMPO_X1, TEMPO_Y), "Schieber liegt ausserhalb");
}

int main() {
  testEffekte();
  testAufbereiten();
  testLautheit();
  testWav();
  testDateinamen();
  testTastatur();
  testPasswort();
  testWlan();
  testGeraete();
  testUmrechner();
  testTonpuffer();
  testVersion();
  testListe();
  testRegler();
  testLayout();
  printf("%d Pruefungen, %d Fehler\n", geprueft, fehler);
  return fehler ? 1 : 0;
}
