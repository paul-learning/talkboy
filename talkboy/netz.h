// WLAN und Updates. Das WLAN ist nur an, solange die Einstellungen es brauchen.
// Name und Passwort liegen nur im internen Speicher des Geraets und werden nirgends ausgegeben.
#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <vector>
#include "tastatur.h"
#include "version.h"
#include "wlan.h"

static constexpr const char* RELEASES = "https://github.com/paul-learning/talkboy/releases";
static constexpr const char* UPDATE_DATEI = "talkboy-update.bin";

class Netz {
 public:
  std::vector<WlanNetz> netze;       // Ergebnis der letzten Suche
  char name[SSID_LAENGE + 1] = "";   // eingerichtetes WLAN, leer = keins
  const char* fehler = "";           // warum der letzte Schritt nicht geklappt hat

  void laden() {
    Preferences p;
    if (!p.begin("wlan", true)) return;  // noch nie etwas gespeichert
    if (p.isKey("name")) p.getString("name", name, sizeof(name));
    if (p.isKey("passwort")) p.getString("passwort", _passwort, sizeof(_passwort));
    p.end();
  }

  void vergessen() {
    aus();
    name[0] = _passwort[0] = 0;
    Preferences p;
    if (p.begin("wlan", false)) { p.clear(); p.end(); }
  }

  bool suchen() {
    netze.clear();
    an();
    WiFi.disconnect();
    const int anzahl = WiFi.scanNetworks();
    for (int i = 0; i < anzahl; ++i) {
      const wifi_auth_mode_t art = WiFi.encryptionType(i);
      // Firmennetze mit Benutzername sowie veraltetes WEP und WPA1 gehen nicht
      if (art != WIFI_AUTH_OPEN && art != WIFI_AUTH_WPA2_PSK && art != WIFI_AUTH_WPA_WPA2_PSK &&
          art != WIFI_AUTH_WPA3_PSK && art != WIFI_AUTH_WPA2_WPA3_PSK) continue;
      WlanNetz n;
      snprintf(n.name, sizeof(n.name), "%s", WiFi.SSID(i).c_str());
      n.signal = WiFi.RSSI(i);
      n.offen = art == WIFI_AUTH_OPEN;
      netze.push_back(n);
    }
    WiFi.scanDelete();
    netzeOrdnen(netze);
    Serial.printf("[WLAN] Suche: %d, %u nutzbar\n", anzahl, (unsigned)netze.size());
    return anzahl >= 0;
  }

  // Verbindet und merkt sich das WLAN erst, wenn es geklappt hat
  bool einrichten(const char* neuerName, const char* passwort) {
    if (!verbinde(neuerName, passwort)) return false;
    Preferences p;
    bool gut = p.begin("wlan", false);
    if (gut) {
      p.putString("name", neuerName);
      p.putString("passwort", passwort);
      // Zuruecklesen, denn bei leerem Passwort meldet putString auch im Erfolgsfall 0
      gut = p.getString("name", "") == neuerName && p.isKey("passwort") && p.getString("passwort", "?") == passwort;
      p.end();
    }
    if (!gut) { fehler = "Speichern klappt nicht"; return false; }
    snprintf(name, sizeof(name), "%s", neuerName);
    snprintf(_passwort, sizeof(_passwort), "%s", passwort);
    return true;
  }

  bool verbinden() { return WiFi.status() == WL_CONNECTED || verbinde(name, _passwort); }

  void aus() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }

  // GitHub leitet /releases/latest auf den Tag der neuesten Version um, mehr als das Ziel braucht es nicht
  bool neuesterTag(char (&tag)[TAG_LAENGE + 1]) {
    NetworkClientSecure sicher;
    HTTPClient http;
    vorbereiten(sicher, http);
    const int code = http.begin(sicher, String(RELEASES) + "/latest") ? http.GET() : 0;
    const bool gut = code == HTTP_CODE_FOUND && tagAusAdresse(http.getLocation().c_str(), tag);
    Serial.printf("[UPDATE] Neueste Version: %s (Antwort %d)\n", gut ? tag : "?", code);
    http.end();
    if (!gut) fehler = code > 0 ? "Keine Version gefunden" : "GitHub nicht erreichbar";
    return gut;
  }

  // Laedt die Version in den zweiten Programmbereich. Erst wenn alles da und geprueft ist, wird umgeschaltet.
  template <typename Fortschritt>
  bool installieren(const char* tag, Fortschritt fortschritt) {
    NetworkClientSecure sicher;
    HTTPClient http;
    vorbereiten(sicher, http);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);  // die Datei liegt auf einem anderen Server
    const int code =
        http.begin(sicher, String(RELEASES) + "/download/" + tag + "/" + UPDATE_DATEI) ? http.GET() : 0;
    const int groesse = http.getSize();
    bool gut = false;
    if (code != HTTP_CODE_OK) fehler = code == HTTP_CODE_NOT_FOUND ? "Version ohne Update-Datei" : "GitHub nicht erreichbar";
    else if (groesse <= 0 || !Update.begin(groesse)) fehler = "Update passt nicht";
    else gut = uebertragen(http, groesse, fortschritt);
    Serial.printf("[UPDATE] %s, %d Bytes, Antwort %d: %s\n", tag, groesse, code, gut ? "ok" : fehler);
    http.end();
    return gut;
  }

 private:
  static constexpr uint32_t WARTEN_MS = 15000;
  char _passwort[PASSWORT_MAX + 1] = "";

  // Aus den Meldungen des WLAN-Teils: war das WLAN da, hat aber abgelehnt?
  static inline volatile bool _nichtDa = false, _abgelehnt = false;

  static void getrennt(arduino_event_id_t, arduino_event_info_t info) {
    const uint8_t grund = info.wifi_sta_disconnected.reason;
    if (grund == WIFI_REASON_NO_AP_FOUND) _nichtDa = true;
    else if (grund != WIFI_REASON_ASSOC_LEAVE) _abgelehnt = true;  // ASSOC_LEAVE: selbst getrennt
  }

  static void an() {
    static bool angemeldet = false;
    if (!angemeldet) WiFi.onEvent(getrennt, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    angemeldet = true;
    WiFi.persistent(false);  // gespeichert wird nur hier in dieser Klasse
    WiFi.mode(WIFI_STA);
  }

  bool verbinde(const char* zuName, const char* passwort) {
    an();
    WiFi.disconnect();
    // Eine alte Verbindung muss erst weg sein, sonst saehe sie gleich wie der neue Erfolg aus
    for (const uint32_t t0 = millis(); WiFi.status() == WL_CONNECTED && millis() - t0 < 2000;) delay(20);
    _nichtDa = false;
    _abgelehnt = false;
    WiFi.begin(zuName, passwort[0] ? passwort : nullptr);
    for (const uint32_t t0 = millis(); millis() - t0 < WARTEN_MS; delay(50)) {
      if (WiFi.status() == WL_CONNECTED) return true;
    }
    WiFi.disconnect();
    fehler = _nichtDa && !_abgelehnt ? "WLAN nicht gefunden" : passwort[0] ? "Klappt nicht, Passwort?" : "Verbinden klappt nicht";
    return false;
  }

  // Die Zertifikate der Server werden geprueft, die Liste dafuer steckt in der Firmware
  static void vorbereiten(NetworkClientSecure& sicher, HTTPClient& http) {
    sicher.useBuiltinCACertBundle();
    http.setReuse(false);
    http.setConnectTimeout(WARTEN_MS);
    http.setTimeout(WARTEN_MS);
    http.setUserAgent("Talkboy");
  }

  template <typename Fortschritt>
  bool uebertragen(HTTPClient& http, int groesse, Fortschritt& fortschritt) {
    static uint8_t puffer[4096];
    NetworkClient& strom = http.getStream();
    int da = 0, prozent = -1;
    uint32_t zuletzt = millis();
    while (da < groesse) {
      const int n = strom.read(puffer, std::min<int>(sizeof(puffer), groesse - da));
      if (n <= 0) {
        if (millis() - zuletzt > WARTEN_MS || (!strom.connected() && !strom.available())) {
          Update.abort();
          fehler = "Verbindung abgebrochen";
          return false;
        }
        delay(5);
        continue;
      }
      zuletzt = millis();
      if (Update.write(puffer, n) != (size_t)n) {
        Update.abort();
        fehler = "Update passt nicht";
        return false;
      }
      da += n;
      const int jetzt = (int)((int64_t)da * 100 / groesse);
      if (jetzt != prozent) fortschritt(prozent = jetzt);
    }
    // prueft die Pruefsumme, die im Programm selbst steckt
    if (!Update.end()) { fehler = "Update ist beschaedigt"; return false; }
    return true;
  }
};

// Nach einem Update startet die neue Version erst einmal auf Probe. Kommt sie nicht bis hierher,
// nimmt das Geraet beim naechsten Start von selbst wieder die alte. true beim ersten Start nach einem Update.
static inline bool updateBestaetigen() {
  esp_ota_img_states_t stand;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &stand) != ESP_OK ||
      stand != ESP_OTA_IMG_PENDING_VERIFY) return false;
  return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
}
