// Talkboy, Testversion 8 fuer M5Stack Core2 (nur Touchscreen, ohne Zusatzteile)
//
// Diese Datei steuert den Ablauf. Der Rest ist aufgeteilt:
//   modell.h    Zustand            regler.h    Rechenregeln der Bedienung
//   anzeige.h   Zeichnen           layout.h    Lage der Tasten
//   speicher.h  SD-Karte           wav.h       Dateiformat
//   effekte.h   Klangeffekte       lautheit.h  lauterer Klang
//   tastatur.h  Eingabe von Text    netz.h      WLAN und Updates
//   wlan.h      gefundene WLANs     version.h   Versionen vergleichen
//   bluetooth.h Lautsprecher        geraete.h   gefundene Bluetooth-Geraete
//   umrechnen.h Ton fuer Bluetooth
//   zeichen.h   Umlaute in Namen  schrift.h   Schrift mit Umlauten
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <M5Unified.h>
#include "anzeige.h"
#include "bluetooth.h"
#include "effekte.h"
#include "lautheit.h"
#include "layout.h"
#include "modell.h"
#include "netz.h"
#include "regler.h"
#include "speicher.h"
#include "tastatur.h"

static constexpr const char* VERSION = "Test 8";
static constexpr size_t MAX_SEKUNDEN = 60;
static constexpr size_t MAX_N = RATE * MAX_SEKUNDEN;
static constexpr size_t MIN_N = RATE * 4 / 10;  // kuerzer gilt als "nur angetippt"
static constexpr size_t REC_BLOCK = 512;
static constexpr size_t PLAY_BLOCK = 768;
static_assert(PLAY_BLOCK <= Bluetooth::TON_BLOCK, "Block passt nicht");

// TLS braucht mehr Stapel als die ueblichen 8 KB
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
// Ein Update gilt erst als gut, wenn setup() durchgelaufen ist, siehe updateBestaetigen()
extern "C" bool verifyRollbackLater() { return true; }

static Modell m;
static Speicher sd;
static Netz netz;
static Bluetooth bt;
static Anzeige anzeige(m, sd, netz, bt, VERSION);
static Abspieler player;
static Lautheit lautheit;

static int16_t* audio = nullptr;     // aktuelle Aufnahme im PSRAM
static int16_t* aufnahme = nullptr;  // hierhin wird aufgenommen, danach wird getauscht
static size_t recN = 0;
static size_t ungesichertN = 0;  // Laenge der ungespeicherten Aufnahme, solange sie in "aufnahme" geparkt ist
static int16_t playBuf[3][PLAY_BLOCK];
static int playIdx = 0;
static bool playFertig = false;
static bool tempoZiehen = false;
static uint32_t letzteBeruehrung = 0, naechsteAnzeige = 0, meldungBis = 0, lautFensterBis = 0, seitenWechsel = 0;
static const char* meldungText = nullptr;  // steht bis meldungBis auf der Seite

static void meldung(const char* s) {
  anzeige.meldung(s);
  meldungText = s;
  meldungBis = millis() + 2500;
}

static void zeigeSeite(Seite s) {
  const bool neu = m.seite != s;
  m.seite = s;
  m.lautFenster = false;
  meldungBis = 0;
  anzeige.seite();
  if (neu) seitenWechsel = millis();
}

static void schliesseLautFenster() {
  if (!m.lautFenster) return;
  m.lautFenster = false;
  anzeige.seite();
  if (meldungBis) anzeige.meldung(meldungText);
}

// ---------- Regler ----------

static void setzeEffekt(Effekt e) {
  m.effekt = player.effekt = e;
  if (m.lautFenster) return;  // danach wird ohnehin alles neu gezeichnet
  if (m.seite == Seite::HAUPT) anzeige.stimme();
  else if (m.seite == Seite::STIMME) anzeige.stimmen();
}

static void setzeTempo(int x) {
  float t = tempoAusAnteil((float)(x - TEMPO_X0) / (TEMPO_X1 - TEMPO_X0));
  if (fabsf(t - m.tempo) < 0.005f) return;
  m.tempo = player.tempo = t;
  if (!m.lautFenster) anzeige.tempoStand();
}

static void aendereLautstaerke(int schritt) {
  m.lautstaerke = lauter(m.lautstaerke, schritt);
  M5.Speaker.setVolume(lautsprecherWert(m.lautstaerke));
  bt.lautstaerke(bluetoothPegel(m.lautstaerke));
  if (m.seite == Seite::LAUTSTAERKE) anzeige.lautstaerke();
}

// Ueber die Kreise unter dem Bildschirm, also auch auf fast allen anderen Seiten
static void lautstaerkeKreis(int schritt) {
  aendereLautstaerke(schritt);
  if (m.seite == Seite::LAUTSTAERKE) return;
  m.lautFenster = true;
  lautFensterBis = millis() + 1500;
  anzeige.lautFenster();
}

// ---------- Abspielen ----------

static void ladeDaten() { m.audioLen = m.auswahl >= 0 ? sd.laden(m.auswahl, audio, MAX_N) : 0; }

static void stoppe() {
  if (m.ueberBluetooth) bt.tonStopp();
  else M5.Speaker.stop();
  m.zustand = Zustand::BEREIT;
  anzeige.abspielStand();
}

static void starteAbspielen() {
  if (!m.audioLen) ladeDaten();  // nach einem Lesefehler noch einmal versuchen
  if (!m.audioLen) { meldung(m.auswahl < 0 ? "Erst etwas aufnehmen" : "Datei nicht lesbar"); return; }
  player.start(audio, m.audioLen);
  m.ueberBluetooth = bt.verbunden();
  if (m.ueberBluetooth) bt.tonStart();
  lautheit.start();
  playFertig = false;
  m.zustand = Zustand::ABSPIELEN;
  anzeige.abspielStand();
}

// Der Bluetooth-Lautsprecher bekommt den Ton ohne die Anhebung fuer den kleinen eingebauten
static bool sendeBluetooth() {
  if (!bt.verbunden()) { stoppe(); meldung("Lautsprecher getrennt"); return false; }
  if (bt.haengt()) { stoppe(); meldung("Lautsprecher antwortet nicht"); return false; }
  while (!playFertig && bt.platzFuer(PLAY_BLOCK)) {
    if (player.fuelle(playBuf[0], PLAY_BLOCK)) bt.schreibe(playBuf[0], PLAY_BLOCK);
    else playFertig = true;
  }
  return true;
}

// Haelt den eingebauten Lautsprecher in Gang, auch waehrend eine Seite neu gezeichnet wird
static void fuelleLautsprecher() {
  if (m.zustand != Zustand::ABSPIELEN || m.ueberBluetooth) return;
  while (!playFertig && M5.Speaker.isPlaying(0) < 2) {
    int16_t* b = playBuf[playIdx];
    if (!player.fuelle(b, PLAY_BLOCK)) { playFertig = true; break; }
    lautheit.verarbeiteBlock(b, PLAY_BLOCK);
    M5.Speaker.playRaw(b, PLAY_BLOCK, RATE, false, 1, 0);
    playIdx = (playIdx + 1) % 3;
  }
}

static void abspielenLaufend() {
  if (m.ueberBluetooth && !sendeBluetooth()) return;
  fuelleLautsprecher();
  if (playFertig && (m.ueberBluetooth ? bt.allesGespielt() : !M5.Speaker.isPlaying(0))) { stoppe(); return; }
  if (millis() >= naechsteAnzeige) {
    naechsteAnzeige = millis() + 100;
    if (!meldungBis || m.seite != Seite::HAUPT) anzeige.abspielFortschritt((float)player.position() / m.audioLen);
  }
}

// ---------- Aufnehmen ----------

static void starteAufnahme() {
  // Mikrofon und Lautsprecher teilen sich im Core2 eine Leitung, nur eins darf laufen
  if (m.ueberBluetooth) bt.tonStopp();  // sonst waere der Rest der Wiedergabe mit auf der Aufnahme
  M5.Speaker.stop();
  M5.Speaker.end();
  if (!M5.Mic.begin()) {
    M5.Speaker.begin();
    meldung("Mikrofon startet nicht");
    return;
  }
  recN = 0;
  meldungBis = 0;
  letzteBeruehrung = millis();
  m.zustand = Zustand::AUFNAHME;
  anzeige.infoText("Aufnahme läuft", C_ROTHELL);
  anzeige.tasten();
}

static bool speichereAufnahme() {
  if (!sd.ok()) return false;
  if (sd.speichern(audio, m.audioLen)) return true;
  // Karte neu starten und einmal wiederholen
  return sd.pruefen() == SdStatus::OK && sd.speichern(audio, m.audioLen);
}

static void beendeAufnahme() {
  uint32_t t0 = millis();
  while (M5.Mic.isRecording() && millis() - t0 < 500) delay(1);
  M5.Mic.end();
  M5.Speaker.begin();
  M5.Speaker.setVolume(lautsprecherWert(m.lautstaerke));
  m.zustand = Zustand::BEREIT;
  if (recN < MIN_N) {  // vorige Aufnahme bleibt erhalten
    anzeige.info();
    anzeige.tasten();
    meldung("REC gedrückt halten");
    return;
  }
  std::swap(audio, aufnahme);
  m.audioLen = recN;
  anzeige.infoText("Speichere...", C_GRAU);
  aufnahmeAufbereiten(audio, m.audioLen);
  m.auswahl = speichereAufnahme() ? (int)sd.aufnahmen.size() - 1 : -1;
  Serial.printf("[REC] %.1f s, gespeichert: %s\n", (float)m.audioLen / RATE, m.auswahl >= 0 ? "ja" : "nein");
  anzeige.einstellungenKnopf();
  anzeige.info();
  anzeige.tasten();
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
    const int16_t* b = aufnahme + recN - 3 * REC_BLOCK;  // letzter sicher fertiger Block
    auto mm = std::minmax_element(b, b + REC_BLOCK);
    anzeige.aufnahmeStand((float)recN / RATE, MAX_SEKUNDEN, sqrtf((*mm.second - *mm.first) / 20000.0f));
  }
}

// ---------- SD-Seite ----------

static bool karteGeprueft = true;         // seit dem Oeffnen der Seite, dann kann sich die Liste geaendert haben
static Seite nachSdSeite = Seite::HAUPT;  // dorthin fuehrt "Weiter"

static void oeffneSdSeite() {
  karteGeprueft = false;
  nachSdSeite = m.seite;
  zeigeSeite(Seite::SD);
}

static void pruefeKarte() {
  karteGeprueft = true;
  sd.pruefen();
  if (m.auswahl >= (int)sd.aufnahmen.size()) m.auswahl = -1;  // Karte weg: Aufnahme bleibt im Speicher
  anzeige.sdSeite();
}

// Solange keine Karte da ist, wird auf der SD-Seite laufend weitergesucht
static void sucheKarte() {
  static uint32_t naechste = 0;
  if (sd.status != SdStatus::KEINE_KARTE || m.formatFrage || millis() < naechste) return;
  if (sd.antwortet()) {
    delay(300);  // Karte erst ganz einrasten lassen
    anzeige.karteAntwortet();
    pruefeKarte();
  } else {
    anzeige.sdAntwort();
  }
  naechste = millis() + 400;
}

static void verlasseSdSeite() {
  anzeige.hinweis("Einen Moment...");
  if (m.audioLen && m.auswahl < 0) {  // ohne Karte aufgenommen, jetzt vielleicht eine da
    if (speichereAufnahme()) m.auswahl = (int)sd.aufnahmen.size() - 1;
  } else if (karteGeprueft) {
    m.auswahl = (int)sd.aufnahmen.size() - 1;
    ladeDaten();
  }
  zeigeSeite(nachSdSeite);
}

static void sdSeiteTippen(int x, int y) {
  bool links = F_SD_LINKS.trifft(x, y), rechts = F_SD_RECHTS.trifft(x, y);
  if (!links && !rechts) return;
  if (m.formatFrage) {
    m.formatFrage = false;
    if (rechts) {
      anzeige.hinweis("Formatiere, bitte warten...");
      sd.formatieren();
      karteGeprueft = true;
      if (m.auswahl >= (int)sd.aufnahmen.size()) m.auswahl = -1;
    }
    anzeige.sdSeite();
  } else if (links && sd.status == SdStatus::KEIN_FAT32) {
    m.formatFrage = true;
    anzeige.sdSeite();
  } else if (links) {
    anzeige.hinweis("Teste SD-Karte...");
    pruefeKarte();
  } else {
    verlasseSdSeite();
  }
}

// ---------- Seite mit den Aufnahmen ----------

static void oeffneListe() {
  if (m.zustand == Zustand::ABSPIELEN) stoppe();
  if (!sd.listeOffen()) { oeffneSdSeite(); return; }  // dort steht, was mit der Karte los ist
  m.markiert = m.auswahl;
  m.listeAb = listenAnfang(m.markiert, AUFNAHMEN_ZEILEN);
  zeigeSeite(Seite::LISTE);
}

static bool markierteGeladen() { return m.markiert == m.auswahl && m.audioLen; }

// Die markierte Aufnahme wird zur aktuellen, geladen wird nur wenn noetig.
// Eine ungespeicherte Aufnahme wird so lange geparkt, bis die Liste sie zurueckholt.
static void ladeMarkierte() {
  if (m.markiert < 0 || markierteGeladen()) return;
  if (m.auswahl < 0 && m.audioLen) {
    std::swap(audio, aufnahme);
    ungesichertN = m.audioLen;
  }
  m.auswahl = m.markiert;
  ladeDaten();
}

// Holt eine geparkte Aufnahme zurueck. true, wenn die aktuelle Aufnahme nicht gespeichert ist.
static bool holeUngesicherte() {
  if (ungesichertN) {
    std::swap(audio, aufnahme);
    m.audioLen = ungesichertN;
    m.auswahl = -1;
    ungesichertN = 0;
  }
  return m.auswahl < 0 && m.audioLen;
}

static void verlasseListe() {
  if (m.zustand == Zustand::ABSPIELEN) stoppe();
  const int gewaehlt = m.markiert;
  const bool ungesichert = holeUngesicherte();
  if (!ungesichert && m.markiert >= 0 && !markierteGeladen()) {
    anzeige.hinweis("Einen Moment...");
    ladeMarkierte();
  }
  zeigeSeite(Seite::HAUPT);
  if (ungesichert && gewaehlt >= 0) meldung("Neue ist nicht gespeichert");  // sie bleibt geladen, nicht die gewaehlte
  else if (m.auswahl >= 0 && !m.audioLen) meldung("Datei nicht lesbar");
}

static void listePlay() {
  if (m.zustand == Zustand::ABSPIELEN) { stoppe(); return; }
  if (!markierteGeladen()) anzeige.listenMeldung("Lade...");
  ladeMarkierte();
  if (!m.audioLen) { meldung("Datei nicht lesbar"); return; }
  anzeige.listenMeldung(nullptr);
  starteAbspielen();
}

static void loescheMarkierte() {
  const int weg = m.markiert;
  m.loeschFrage = false;
  const bool gut = sd.loeschen(weg);
  const char* text = gut ? nullptr : "Löschen klappt nicht";
  if (gut) {
    if (m.auswahl == weg) m.audioLen = 0;
    m.auswahl = indexNachLoeschen(m.auswahl, weg);
    m.markiert = std::min(weg, (int)sd.aufnahmen.size() - 1);
    if (holeUngesicherte()) {  // jetzt ist vielleicht Platz fuer sie
      anzeige.hinweis("Einen Moment...");
      const bool gesichert = sd.speichern(audio, m.audioLen);
      if (gesichert) m.markiert = m.auswahl = (int)sd.aufnahmen.size() - 1;
      text = gesichert ? "Neue Aufnahme gesichert" : "Noch zu wenig Platz";
    }
    m.listeAb = listenAnfang(m.markiert, AUFNAHMEN_ZEILEN);
  }
  zeigeSeite(Seite::LISTE);
  seitenWechsel = millis();  // auch hier soll ein Doppeltipp nichts treffen
  if (text) meldung(text);
}

static void listeTippen(int x, int y) {
  if (m.loeschFrage) {
    if (F_LOESCHEN_JA.trifft(x, y)) loescheMarkierte();
    else if (F_LOESCHEN_NEIN.trifft(x, y)) { m.loeschFrage = false; zeigeSeite(Seite::LISTE); seitenWechsel = millis(); }
    return;
  }
  if (F_L_ZURUECK.trifft(x, y)) { verlasseListe(); return; }
  const int anzahl = (int)sd.aufnahmen.size();
  for (int i = 0; i < AUFNAHMEN_ZEILEN; ++i) {
    const int index = m.listeAb + i, vorher = m.markiert;
    if (!aufnahmenFeld(i).trifft(x, y) || index >= anzahl || index == vorher) continue;
    if (m.zustand == Zustand::ABSPIELEN) stoppe();
    m.markiert = index;
    anzeige.listenZeile(vorher);
    anzeige.listenZeile(index);
    meldungBis = 0;
    anzeige.listenMeldung(nullptr);
    return;
  }
  const int schritt = F_L_HOCH.trifft(x, y) ? -1 : F_L_RUNTER.trifft(x, y) ? 1 : 0;
  if (schritt) {
    const int neu = listeBlaettern(m.listeAb, schritt, AUFNAHMEN_ZEILEN, anzahl);
    if (neu != m.listeAb) {
      if (m.zustand == Zustand::ABSPIELEN) stoppe();
      m.markiert = m.listeAb = neu;  // die markierte Zeile ist immer sichtbar
      zeigeSeite(Seite::LISTE);
    }
    return;
  }
  if (m.markiert < 0) return;
  if (F_L_PLAY.trifft(x, y)) { listePlay(); return; }
  if (!F_L_AENDERN.trifft(x, y)) return;
  if (m.zustand == Zustand::ABSPIELEN) stoppe();
  zeigeSeite(Seite::AENDERN);
}

static void aendernTippen(int x, int y) {
  if (F_A_ZURUECK.trifft(x, y)) {
    zeigeSeite(Seite::LISTE);
  } else if (F_A_NAME.trifft(x, y)) {
    m.eingabe.beginnen(sd.aufnahmen[m.markiert].name);
    zeigeSeite(Seite::TASTATUR);
  } else if (F_A_LOESCHEN.trifft(x, y)) {
    m.loeschFrage = true;
    zeigeSeite(Seite::LISTE);
  }
}

static void tastaturTippen(int x, int y) {
  if (F_T_ABBRUCH.trifft(x, y)) { zeigeSeite(Seite::LISTE); return; }
  if (F_T_BUCHSTABEN.trifft(x, y)) { m.eingabe.buchstaben(); anzeige.namenTasten(); return; }
  if (F_T_ZEICHEN.trifft(x, y)) { m.eingabe.zeichen(); anzeige.namenTasten(); return; }
  if (F_T_FERTIG.trifft(x, y)) {
    m.eingabe.abschliessen();
    const bool gut = sd.umbenennen(m.markiert, m.eingabe.text);
    zeigeSeite(Seite::LISTE);
    if (!gut) meldung("Umbenennen klappt nicht");
    return;
  }
  for (int i = 0; i < NAME_TASTEN; ++i) {
    const Ebene vorher = m.eingabe.ebene;
    const char c = namenZeichen(i, vorher);
    if (!c || !tastenFeld(i, NAME_SPALTEN).trifft(x, y)) continue;
    m.eingabe.tippen(c);
    anzeige.eingabe();
    if (m.eingabe.ebene != vorher) anzeige.namenTasten();
    return;
  }
}

// ---------- Einstellungen ----------

static void oeffneEinstellungen() {
  if (m.zustand == Zustand::ABSPIELEN) stoppe();
  zeigeSeite(Seite::EINSTELLUNGEN);
}

// WLAN und Bluetooth sind nie gleichzeitig an, siehe bluetooth.h
static void beendeWlan() {
  netz.aus();
  bt.start();
}

static void sucheWlan() {
  anzeige.hinweis("Suche WLAN...");
  bt.aus();
  const bool gut = netz.suchen();
  m.wlanAb = 0;
  zeigeSeite(Seite::WLAN);
  if (!gut) meldung("Suche klappt nicht");
}

static void richteWlanEin() {
  anzeige.hinweis("Verbinde...");
  const bool offen = netz.netze[m.wlanWahl].offen;
  if (netz.einrichten(netz.netze[m.wlanWahl].name, offen ? "" : m.passwort)) {
    beendeWlan();
    m.passwort[0] = 0;
    zeigeSeite(Seite::EINSTELLUNGEN);
    meldung("WLAN eingerichtet");
  } else {
    zeigeSeite(offen ? Seite::WLAN : Seite::PASSWORT);  // das Passwort bleibt zum Ausbessern stehen
    meldung(netz.fehler);
  }
}

static void wlanTippen(int x, int y) {
  if (F_W_ZURUECK.trifft(x, y)) { beendeWlan(); zeigeSeite(Seite::EINSTELLUNGEN); return; }
  if (F_W_SUCHEN.trifft(x, y)) { sucheWlan(); return; }
  if (F_W_VERGESSEN.trifft(x, y)) {
    if (!netz.name[0]) return;
    netz.vergessen();
    zeigeSeite(Seite::WLAN);
    meldung("WLAN vergessen");
    return;
  }
  const int anzahl = (int)netz.netze.size();
  const int schritt = F_HOCH.trifft(x, y) ? -1 : F_RUNTER.trifft(x, y) ? 1 : 0;
  if (schritt) {
    const int neu = listeBlaettern(m.wlanAb, schritt, LISTE_ZEILEN, anzahl);
    if (neu != m.wlanAb) { m.wlanAb = neu; zeigeSeite(Seite::WLAN); }
    return;
  }
  for (int i = 0; i < LISTE_ZEILEN; ++i) {
    if (!listenFeld(i).trifft(x, y) || m.wlanAb + i >= anzahl) continue;
    m.wlanWahl = m.wlanAb + i;
    m.passwort[0] = 0;
    m.ebene = Ebene::KLEIN;
    if (netz.netze[m.wlanWahl].offen) richteWlanEin();
    else zeigeSeite(Seite::PASSWORT);
    return;
  }
}

static void passwortTippen(int x, int y) {
  if (F_T_ABBRUCH.trifft(x, y)) { m.passwort[0] = 0; zeigeSeite(Seite::WLAN); return; }
  if (F_T_BUCHSTABEN.trifft(x, y)) { m.ebene = ebeneBuchstaben(m.ebene); zeigeSeite(Seite::PASSWORT); return; }
  if (F_T_ZEICHEN.trifft(x, y)) { m.ebene = ebeneZeichen(m.ebene); zeigeSeite(Seite::PASSWORT); return; }
  if (F_T_FERTIG.trifft(x, y)) {
    if (strlen(m.passwort) >= PASSWORT_MIN) richteWlanEin();
    else meldung("Mindestens 8 Zeichen");
    return;
  }
  for (int i = 0; i < TASTEN_ANZAHL; ++i) {
    const char c = passwortZeichen(i, m.ebene);
    if (!c || !tastenFeld(i, TASTEN_SPALTEN).trifft(x, y)) continue;
    passwortEingeben(m.passwort, c);
    meldungBis = 0;
    anzeige.passwort();
    return;
  }
}

static void sucheUpdate() {
  anzeige.hinweis("Suche Update...");
  bt.aus();
  m.neuerTag[0] = 0;
  if (!netz.verbinden() || !netz.neuesterTag(m.neuerTag)) {
    m.update = UpdateStand::FEHLER;
  } else {
    char version[TAG_LAENGE + 1];
    versionAusTag(m.neuerTag, version);
    m.update = istNeuer(version, VERSION)   ? UpdateStand::NEU
               : istNeuer(VERSION, version) ? UpdateStand::VORAUS
                                            : UpdateStand::AKTUELL;
  }
  zeigeSeite(Seite::UPDATE);
}

static void installiereUpdate() {
  anzeige.updateStart();
  if (netz.verbinden() && netz.installieren(m.neuerTag, [](int prozent) { anzeige.updateFortschritt(prozent); })) {
    netz.aus();
    anzeige.hinweis("Fertig, starte neu...");
    delay(1000);
    ESP.restart();
  }
  m.update = UpdateStand::FEHLER;
  zeigeSeite(Seite::UPDATE);
}

static void updateTippen(int x, int y) {
  if (F_SD_LINKS.trifft(x, y)) { beendeWlan(); zeigeSeite(Seite::EINSTELLUNGEN); }
  else if (F_SD_RECHTS.trifft(x, y) && m.update != UpdateStand::VORAUS) m.update == UpdateStand::FEHLER ? sucheUpdate() : installiereUpdate();
}

static void sucheBluetooth() {
  anzeige.hinweis("Suche Lautsprecher...");
  const bool gut = bt.suchen();
  m.btAb = 0;
  zeigeSeite(Seite::BLUETOOTH);
  if (!gut) meldung(bt.fehler);
}

static void waehleLautsprecher(int index) {
  const BtGeraet g = bt.geraete[index];
  const bool trennen = bt.verbunden() && g.adresse == bt.gemerkt().adresse;
  anzeige.hinweis(trennen ? "Trenne..." : "Verbinde...");
  if (trennen) bt.trennen();
  const bool gut = trennen || bt.verbinden(g);
  m.btAb = 0;
  zeigeSeite(Seite::BLUETOOTH);
  meldung(trennen ? "Getrennt" : gut ? "Verbunden" : bt.fehler);
}

static void bluetoothTippen(int x, int y) {
  if (F_W_ZURUECK.trifft(x, y)) {
    if (!bt.verbunden()) bt.start();  // schaltet es aus, wenn kein Lautsprecher gewuenscht ist
    zeigeSeite(Seite::EINSTELLUNGEN);
    return;
  }
  if (F_W_SUCHEN.trifft(x, y)) { sucheBluetooth(); return; }
  if (F_W_VERGESSEN.trifft(x, y)) {
    if (!bt.gibtEs()) return;
    anzeige.hinweis("Einen Moment...");
    bt.vergessen();
    m.btAb = 0;
    zeigeSeite(Seite::BLUETOOTH);
    meldung("Lautsprecher vergessen");
    return;
  }
  const int anzahl = (int)bt.geraete.size();
  const int schritt = F_HOCH.trifft(x, y) ? -1 : F_RUNTER.trifft(x, y) ? 1 : 0;
  if (schritt) {
    const int neu = listeBlaettern(m.btAb, schritt, LISTE_ZEILEN, anzahl);
    if (neu != m.btAb) { m.btAb = neu; zeigeSeite(Seite::BLUETOOTH); }
    return;
  }
  for (int i = 0; i < LISTE_ZEILEN; ++i) {
    if (listenFeld(i).trifft(x, y) && m.btAb + i < anzahl) { waehleLautsprecher(m.btAb + i); return; }
  }
}

static void oeffneBluetooth() {
  if (!bt.gibtEs()) { sucheBluetooth(); return; }
  m.btAb = 0;
  zeigeSeite(Seite::BLUETOOTH);
}

static void einstellungenTippen(int x, int y) {
  if (F_E_ZURUECK.trifft(x, y)) zeigeSeite(Seite::HAUPT);
  else if (F_E_LAUT.trifft(x, y)) zeigeSeite(Seite::LAUTSTAERKE);
  else if (F_E_SD.trifft(x, y)) oeffneSdSeite();
  else if (F_E_WLAN.trifft(x, y)) sucheWlan();
  else if (F_E_BLUETOOTH.trifft(x, y)) oeffneBluetooth();
  else if (F_E_UPDATE.trifft(x, y)) netz.name[0] ? sucheUpdate() : meldung("Erst WLAN einrichten");
}

static void spieleOderStoppe() { m.zustand == Zustand::ABSPIELEN ? stoppe() : starteAbspielen(); }

static void lautstaerkeTippen(int x, int y) {
  if (F_V_LEISER.trifft(x, y)) aendereLautstaerke(-1);
  else if (F_V_LAUTER.trifft(x, y)) aendereLautstaerke(1);
  else if (F_V_PLAY.trifft(x, y)) spieleOderStoppe();
  else if (F_V_ZURUECK.trifft(x, y)) oeffneEinstellungen();
}

// ---------- Eingaben ----------

static void hauptseiteTippen(int x, int y) {
  if (F_REC.trifft(x, y)) starteAufnahme();
  else if (F_PLAY.trifft(x, y)) spieleOderStoppe();
  else if (F_TEMPO.trifft(x, y)) { tempoZiehen = true; setzeTempo(x); }
  else if (F_STIMME.trifft(x, y)) zeigeSeite(Seite::STIMME);
  else if (F_EINSTELLUNGEN.trifft(x, y)) oeffneEinstellungen();
  else if (F_NAME.trifft(x, y)) oeffneListe();
}

// Die Wiedergabe laeuft beim Wechsel zur Hauptseite und zurueck weiter
static void stimmenTippen(int x, int y) {
  if (F_S_ZURUECK.trifft(x, y)) { zeigeSeite(Seite::HAUPT); return; }
  if (F_S_PLAY.trifft(x, y)) { spieleOderStoppe(); return; }
  for (int i = 0; i < FX_ANZAHL; ++i) {
    if (stimmenFeld(i).trifft(x, y)) { setzeEffekt((Effekt)i); return; }
  }
}

static void tippen(int x, int y) {
  if (millis() - seitenWechsel < 300) return;  // ein Doppeltipp soll auf der neuen Seite nichts treffen
  const bool aufFenster = m.lautFenster && F_LAUT_FENSTER.trifft(x, y);
  schliesseLautFenster();
  if (aufFenster) return;
  switch (m.seite) {
    case Seite::HAUPT: hauptseiteTippen(x, y); break;
    case Seite::STIMME: stimmenTippen(x, y); break;
    case Seite::SD: sdSeiteTippen(x, y); break;
    case Seite::LISTE: listeTippen(x, y); break;
    case Seite::AENDERN: aendernTippen(x, y); break;
    case Seite::TASTATUR: tastaturTippen(x, y); break;
    case Seite::EINSTELLUNGEN: einstellungenTippen(x, y); break;
    case Seite::LAUTSTAERKE: lautstaerkeTippen(x, y); break;
    case Seite::WLAN: wlanTippen(x, y); break;
    case Seite::PASSWORT: passwortTippen(x, y); break;
    case Seite::UPDATE: updateTippen(x, y); break;
    case Seite::BLUETOOTH: bluetoothTippen(x, y); break;
  }
}

// Die drei Kreise unter dem Bildschirm
static void kreise() {
  if (M5.BtnA.wasPressed()) lautstaerkeKreis(-1);
  if (M5.BtnB.wasPressed()) setzeEffekt(naechsterEffekt(m.effekt));
  if (M5.BtnC.wasPressed()) lautstaerkeKreis(1);
}

// ---------- Start und Hauptschleife ----------

// Sonst koennte ein Fehler beim Verbinden den Talkboy immer wieder neu starten lassen
static bool startetNachAbsturz() {
  const esp_reset_reason_t grund = esp_reset_reason();
  return grund == ESP_RST_PANIC || grund == ESP_RST_INT_WDT || grund == ESP_RST_TASK_WDT || grund == ESP_RST_WDT ||
         grund == ESP_RST_BROWNOUT;
}

void setup() {
  sdNeustarten();
  auto cfg = M5.config();
#ifdef ARDUINO
  cfg.serial_baudrate = 115200;
#endif
  M5.begin(cfg);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(M5.Display.getRotation() ^ 1);
  M5.Display.setBrightness(140);
  M5.Speaker.setVolume(lautsprecherWert(m.lautstaerke));
  anzeige.startbild();
  Serial.printf("\nTalkboy %s, Board %d, PSRAM %u\n", VERSION, (int)M5.getBoard(), (unsigned)ESP.getPsramSize());

  audio = (int16_t*)heap_caps_malloc(MAX_N * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  aufnahme = (int16_t*)heap_caps_malloc(MAX_N * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  if (!audio || !aufnahme || !bt.laden()) {
    anzeige.hinweis("Fehler: PSRAM fehlt");
    Serial.println("[FEHLER] kein PSRAM");
    while (true) delay(1000);
  }

  netz.laden();
  sd.pruefen();
  delay(600);
  if (sd.ok()) {
    m.auswahl = (int)sd.aufnahmen.size() - 1;
    ladeDaten();
  }
  if (updateBestaetigen()) {
    anzeige.hinweis("Update installiert");
    delay(1500);
  }
  bt.lautstaerke(bluetoothPegel(m.lautstaerke));
  if (startetNachAbsturz()) Serial.println("[BT] bleibt nach einem Absturz aus");
  else bt.start();
  anzeige.nebenbei = fuelleLautsprecher;
  zeigeSeite(sd.ok() ? Seite::HAUPT : Seite::SD);
}

void loop() {
  M5.update();
  const bool beruehrt = M5.Touch.getCount() > 0;
  const auto t = M5.Touch.getDetail();

  if (m.zustand == Zustand::AUFNAHME) {
    aufnahmeLaufend(beruehrt);
    delay(2);
    return;
  }

  bt.laufend();
  static bool btVerbunden = false;
  if (bt.verbunden() != btVerbunden) {
    btVerbunden = !btVerbunden;
    anzeige.bluetoothStand();
  }

  if (t.wasPressed() && t.y < HOEHE) tippen(t.x, t.y);
  else if (tempoZiehen && beruehrt) setzeTempo(t.x);
  if (!beruehrt) tempoZiehen = false;

  if (m.zustand == Zustand::ABSPIELEN) abspielenLaufend();

  if (m.seite == Seite::SD) {
    sucheKarte();
  } else if (m.zustand != Zustand::AUFNAHME) {
    kreise();
    if (m.lautFenster && millis() > lautFensterBis) schliesseLautFenster();
    if (meldungBis && millis() > meldungBis) {
      meldungBis = 0;
      anzeige.meldung(nullptr);
    }
    static uint32_t akkuZeit = 0;
    if (!meldungBis && m.zustand == Zustand::BEREIT && millis() - akkuZeit > 15000) { akkuZeit = millis(); anzeige.akku(); }
  }
  delay(2);
}
