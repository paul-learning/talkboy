// Bluetooth-Lautsprecher: suchen, verbinden, Ton senden (A2DP). Aufgenommen wird weiter mit dem eingebauten Mikrofon.
// WLAN und Bluetooth teilen sich Funk und Speicher. Deshalb ist immer nur eins von beiden an, darum kuemmert sich talkboy.ino.
//
// Die Funktionen, die Bluetooth selbst aufruft (gapEreignis, tonEreignis, tonHolen), laufen neben der Hauptschleife.
// Sie benutzen deshalb nur die Felder unter "Von beiden Seiten benutzt".
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <atomic>
#include <mutex>
#include <vector>
#include <esp_a2dp_api.h>
#include <esp_bt_device.h>
#include <esp_bt_main.h>
#include <esp_gap_bt_api.h>
#include "esp32-hal-alloc-bt-classic-mem.h"  // sonst gibt Arduino den Speicher fuer Bluetooth beim Start frei
#include "esp32-hal-bt.h"
#include <MehrPlatz.h>  // sonst passt das Programm mit Bluetooth nicht in den schnellen Speicher
#include "geraete.h"
#include "umrechnen.h"

enum class BtStand : uint8_t { AUS, GETRENNT, VERBINDET, VERBUNDEN };

class Bluetooth {
 public:
  std::vector<BtGeraet> geraete;  // was die Seite anzeigt: gemerktes Geraet und Ergebnis der letzten Suche
  const char* fehler = "";        // warum der letzte Schritt nicht geklappt hat

  bool gibtEs() const { return _gibtEs; }                 // ist ein Lautsprecher gemerkt?
  const BtGeraet& gemerkt() const { return _gemerkt; }
  BtStand stand() const { return _stand; }
  bool verbunden() const { return _stand == BtStand::VERBUNDEN; }

  bool laden() {
    auto* speicher = (int16_t*)heap_caps_malloc(PUFFER * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (!speicher) return false;
    _puffer.einrichten(speicher, PUFFER);
    Preferences p;
    if (!p.begin("bluetooth", true)) return true;  // noch nie etwas gespeichert
    BtAdresse a;
    if (p.isKey("adresse") && p.getBytes("adresse", a.data(), a.size()) == a.size()) {
      _gemerkt.adresse = a;
      if (p.isKey("name")) p.getString("name", _gemerkt.name, sizeof(_gemerkt.name));
      _gewollt = p.getBool("an", true);
      _gibtEs = true;
    }
    p.end();
    if (_gibtEs) geraeteOrdnen(geraete, &_gemerkt);
    return true;
  }

  // Schaltet Bluetooth nur ein, wenn ein Lautsprecher gemerkt und nicht von Hand getrennt ist
  void start() {
    if (!_gibtEs || !_gewollt) { aus(); return; }
    if (!an()) return;
    _versuche = VERSUCHE;
    _naechsterVersuch = millis();
  }

  void aus() {
    if (_stand == BtStand::AUS) return;
    _versuche = 0;
    if (verbunden()) trenneVerbindung();  // einen begonnenen Aufbau bricht das Abmelden selbst ab
    _wunsch = false;
    _profilAn = true;
    if (esp_a2d_source_deinit() == ESP_OK) warte(3000, [] { return !_profilAn; });
    esp_bluedroid_disable();
    esp_bluedroid_deinit();
    btStop();
    _stand = BtStand::AUS;
    _warVerbunden = false;
    _laeuft = _befehlOffen = false;
    _puffer.leeren();
    speicherMelden("aus");
  }

  // Dauert etwa 8 Sekunden, bei Geraeten ohne sofortigen Namen bis zu 18
  bool suchen() {
    if (!an()) return false;
    _versuche = 0;
    warte(6000, [] { return _stand != BtStand::VERBINDET; });
    { std::lock_guard<std::mutex> l(_m); _gefunden.clear(); }
    _suchtFertig = false;
    if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 6, 0) != ESP_OK) {
      fehler = "Suche klappt nicht";
      return false;
    }
    // Das Ende wird erst gemeldet, wenn auch fehlende Namen abgefragt sind. Das kann je Geraet 5 Sekunden dauern,
    // auch bei fremden Handys. Nach der eigentlichen Suche reicht es deshalb, wenn alle Lautsprecher einen Namen haben.
    if (!warte(8000, [] { return _suchtFertig.load(); })) warte(10000, [] { return _suchtFertig || alleBenannt(); });
    esp_bt_gap_cancel_discovery();
    { std::lock_guard<std::mutex> l(_m); geraete = _gefunden; }
    geraeteOrdnen(geraete, _gibtEs ? &_gemerkt : nullptr);
    Serial.printf("[BT] Suche: %u Audio-Geraete\n", (unsigned)geraete.size());
    return true;
  }

  // Verbindet und merkt sich das Geraet erst, wenn es geklappt hat
  bool verbinden(const BtGeraet& g) {
    if (!an()) return false;
    _versuche = 0;
    trenneVerbindung();
    bool gut = false;
    for (int i = 0; i < 2 && !gut; ++i) {
      _abgelehnt = false;
      verbindeMit(g.adresse);
      warte(15000, [] { return _stand != BtStand::VERBINDET; });
      gut = verbunden();
      if (gut || !_abgelehnt) break;
      // Der Lautsprecher kennt uns nicht mehr: alte Kopplung vergessen und neu koppeln
      esp_bd_addr_t a;
      memcpy(a, g.adresse.data(), sizeof(a));
      esp_bt_gap_remove_bond_device(a);
      delay(500);
    }
    if (!gut) {
      trenneVerbindung();
      setzeZiel(erwartet());
      fehler = "Verbinden klappt nicht";
      return false;
    }
    if (_gibtEs && _gemerkt.adresse != g.adresse) kopplungLoeschen();
    _gemerkt = g;
    _gibtEs = _gewollt = true;
    if (!sichern()) Serial.println("[BT] Merken klappt nicht");
    geraeteOrdnen(geraete, &_gemerkt);
    return true;
  }

  // Von Hand getrennt: gemerkt bleibt er, verbunden wird erst wieder auf Wunsch
  void trennen() {
    _gewollt = false;
    sichern();
    aus();
  }

  void vergessen() {
    if (!_gibtEs) return;
    if (an()) { trenneVerbindung(); kopplungLoeschen(); }
    const BtAdresse a = _gemerkt.adresse;
    _gibtEs = false;
    _gemerkt = BtGeraet();
    Preferences p;
    if (p.begin("bluetooth", false)) { p.clear(); p.end(); }
    aus();
    geraete.erase(std::remove_if(geraete.begin(), geraete.end(), [&](const BtGeraet& g) { return g.adresse == a; }),
                  geraete.end());
  }

  // ---------- Ton ----------

  void lautstaerke(float pegel) { _pegel = pegel; }

  void tonStart() {
    _puffer.leeren();
    _umrechner.start();
    _wunsch = true;
    _letzterTon = _zuletztLief = millis();
  }

  void tonStopp() { _puffer.leeren(); }

  bool platzFuer(size_t n) { return _puffer.frei() >= Umrechner::maximum(n); }
  bool allesGespielt() { return _puffer.leer(); }

  // n Werte mit 16 kHz, hoechstens TON_BLOCK
  static constexpr size_t TON_BLOCK = 768;
  void schreibe(const int16_t* d, size_t n) {
    static int16_t aus[Umrechner::maximum(TON_BLOCK)];
    _puffer.schreibe(aus, _umrechner.rechne(d, n, aus));
    _letzterTon = millis();
  }

  // Der Lautsprecher ist verbunden, nimmt aber seit Sekunden keinen Ton an
  bool haengt() const { return !_laeuft && millis() - _zuletztLief > 8000; }

  // Aus der Hauptschleife: wieder verbinden, Tonstrom starten und anhalten
  void laufend() {
    const uint32_t jetzt = millis();
    if (_stand == BtStand::GETRENNT && _versuche > 0 && (int32_t)(jetzt - _naechsterVersuch) >= 0) {
      --_versuche;
      _naechsterVersuch = jetzt + 15000;
      verbindeMit(_gemerkt.adresse);
    }
    if (_stand == BtStand::VERBINDET && jetzt - _verbindetSeit > 30000) _stand = BtStand::GETRENNT;
    if (verbunden()) _versuche = 0;
    else if (_warVerbunden && _stand == BtStand::GETRENNT) {  // ausgeschaltet oder zu weit weg
      _versuche = VERSUCHE;
      _naechsterVersuch = jetzt + 5000;
    }
    _warVerbunden = verbunden();
    if (_laeuft) _zuletztLief = jetzt;
    // Der Strom laeuft noch etwas weiter, damit die naechste Aufnahme sofort kommt und das Ende nicht abreisst
    if (_wunsch && jetzt - _letzterTon > 10000) _wunsch = false;
    if (!verbunden()) return;
    if (_befehlOffen && jetzt - _befehlZeit > 5000) _befehlOffen = false;
    if (_befehlOffen || _wunsch == _laeuft || jetzt - _befehlZeit < 500) return;
    _befehlZeit = jetzt;
    _befehlOffen = true;
    // Nach dem Pruefen startet tonEreignis() den Strom
    if (esp_a2d_media_ctrl(_wunsch ? ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY : ESP_A2D_MEDIA_CTRL_SUSPEND) != ESP_OK)
      _befehlOffen = false;
  }

 private:
  static constexpr size_t PUFFER = BT_RATE * 3 / 10;  // 0,3 s, ueberbrueckt langsames Zeichnen
  static constexpr int VERSUCHE = 3;
  static constexpr int STILLE = BT_RATE / 4;  // viele Lautsprecher verschlucken den ersten Moment

  BtGeraet _gemerkt;
  bool _gibtEs = false, _gewollt = true, _warVerbunden = false;
  int _versuche = 0;
  uint32_t _naechsterVersuch = 0, _verbindetSeit = 0;
  bool _wunsch = false;  // soll der Tonstrom laufen?
  uint32_t _letzterTon = 0, _zuletztLief = 0, _befehlZeit = 0;
  Umrechner _umrechner;

  // Von beiden Seiten benutzt
  static inline std::mutex _m;                     // fuer _gefunden und _ziel
  static inline std::vector<BtGeraet> _gefunden;
  static inline BtAdresse _ziel{};                 // nur dieses Geraet darf sich verbinden, lauter Nullen = keins
  static inline std::atomic<BtStand> _stand{BtStand::AUS};
  static inline std::atomic<bool> _profilAn{false}, _abgelehnt{false}, _laeuft{false}, _befehlOffen{false}, _suchtFertig{false};
  static inline std::atomic<int> _stille{0};
  static inline std::atomic<float> _pegel{0};
  static inline Tonpuffer _puffer;

  template <typename Bedingung>
  static bool warte(uint32_t ms, Bedingung fertig) {
    for (const uint32_t t0 = millis(); !fertig(); delay(20)) {
      if (millis() - t0 > ms) return false;
    }
    return true;
  }

  // Das WLAN-Update braucht danach zwei Stuecke von gut 16 KB am Stueck
  static void speicherMelden(const char* was) {
    constexpr uint32_t ART = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    Serial.printf("[BT] %s, %u Bytes frei, groesstes Stueck %u\n", was, (unsigned)heap_caps_get_free_size(ART),
                  (unsigned)heap_caps_get_largest_free_block(ART));
  }

  static bool alleBenannt() {
    std::lock_guard<std::mutex> l(_m);
    return std::all_of(_gefunden.begin(), _gefunden.end(), [](const BtGeraet& g) { return g.name[0]; });
  }

  static void setzeZiel(const BtAdresse& a) { std::lock_guard<std::mutex> l(_m); _ziel = a; }
  static bool istZiel(const uint8_t* a) {
    std::lock_guard<std::mutex> l(_m);
    return _ziel != BtAdresse{} && !memcmp(a, _ziel.data(), _ziel.size());
  }

  // Wer sich von selbst verbinden darf: der gemerkte Lautsprecher, ausser er ist von Hand getrennt
  BtAdresse erwartet() const { return _gibtEs && _gewollt ? _gemerkt.adresse : BtAdresse{}; }

  bool an() {
    if (_stand != BtStand::AUS) return true;
    fehler = "Bluetooth startet nicht";
    if (!btStartMode(BT_MODE_CLASSIC_BT)) return false;
    if (esp_bluedroid_init() != ESP_OK) { btStop(); return false; }
    if (esp_bluedroid_enable() != ESP_OK) { esp_bluedroid_deinit(); btStop(); return false; }
    esp_bt_gap_register_callback(gapEreignis);
    esp_bt_gap_set_device_name("Talkboy");
    esp_bt_io_cap_t keinBildschirm = ESP_BT_IO_CAP_NONE;  // koppeln ohne Code
    esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &keinBildschirm, sizeof(keinBildschirm));
    esp_bt_pin_code_t pin = {};
    esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, pin);
    _profilAn = false;
    esp_a2d_register_callback(tonEreignis);
    const bool gut = esp_a2d_source_init() == ESP_OK && esp_a2d_source_register_data_callback(tonHolen) == ESP_OK &&
                     warte(3000, [] { return _profilAn.load(); });
    _stand = BtStand::GETRENNT;
    if (!gut) { aus(); return false; }
    setzeZiel(erwartet());
    // Der gemerkte Lautsprecher darf sich beim Einschalten von selbst melden, gefunden wird der Talkboy nicht
    esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
    speicherMelden("an");
    return true;
  }

  void verbindeMit(const BtAdresse& adresse) {
    setzeZiel(adresse);
    esp_bd_addr_t a;
    memcpy(a, adresse.data(), sizeof(a));
    _verbindetSeit = millis();
    auto vorher = BtStand::GETRENNT;
    if (!_stand.compare_exchange_strong(vorher, BtStand::VERBINDET)) return;  // er hat sich gerade selbst gemeldet
    if (esp_a2d_source_connect(a) != ESP_OK) _stand = BtStand::GETRENNT;
  }

  void trenneVerbindung() {
    // Ein Aufbau laesst sich nicht abbrechen, er endet nach gut 5 Sekunden von selbst
    if (_stand == BtStand::VERBINDET && !warte(6000, [] { return _stand != BtStand::VERBINDET; })) _stand = BtStand::GETRENNT;
    if (!verbunden()) return;
    esp_bd_addr_t a;
    { std::lock_guard<std::mutex> l(_m); memcpy(a, _ziel.data(), sizeof(a)); }
    esp_a2d_source_disconnect(a);
    if (!warte(6000, [] { return _stand == BtStand::GETRENNT; })) _stand = BtStand::GETRENNT;
    _laeuft = false;
  }

  void kopplungLoeschen() {
    esp_bd_addr_t a;
    memcpy(a, _gemerkt.adresse.data(), sizeof(a));
    esp_bt_gap_remove_bond_device(a);
    delay(200);
  }

  bool sichern() {
    Preferences p;
    if (!p.begin("bluetooth", false)) return false;
    const bool gut = p.putBytes("adresse", _gemerkt.adresse.data(), _gemerkt.adresse.size()) == _gemerkt.adresse.size() &&
                     p.putBool("an", _gewollt);
    p.putString("name", _gemerkt.name);
    p.end();
    return gut;
  }

  // ---------- Von Bluetooth aufgerufen ----------

  static void gapEreignis(esp_bt_gap_cb_event_t ereignis, esp_bt_gap_cb_param_t* p) {
    switch (ereignis) {
      case ESP_BT_GAP_DISC_RES_EVT: gefunden(p->disc_res.bda, p->disc_res.prop, p->disc_res.num_prop); break;
      case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        if (p->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) _suchtFertig = true;
        break;
      case ESP_BT_GAP_AUTH_CMPL_EVT:
        if (p->auth_cmpl.stat != ESP_BT_STATUS_SUCCESS && istZiel(p->auth_cmpl.bda)) _abgelehnt = true;
        Serial.printf("[BT] Kopplung: %d\n", (int)p->auth_cmpl.stat);
        break;
      case ESP_BT_GAP_CFM_REQ_EVT: esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, istZiel(p->cfm_req.bda)); break;
      case ESP_BT_GAP_PIN_REQ_EVT: {  // sehr alte Lautsprecher, fast immer 0000
        esp_bt_pin_code_t pin;
        memset(pin, '0', sizeof(pin));
        esp_bt_gap_pin_reply(p->pin_req.bda, istZiel(p->pin_req.bda), p->pin_req.min_16_digit ? 16 : 4, pin);
        break;
      }
      default: break;
    }
  }

  // Ein Geraet meldet sich oft mehrfach, der Name kommt manchmal erst spaeter und dann ohne Klasse
  static void gefunden(const uint8_t* bda, const esp_bt_gap_dev_prop_t* prop, int anzahl) {
    BtGeraet neu;
    memcpy(neu.adresse.data(), bda, neu.adresse.size());
    bool audio = false;
    for (int i = 0; i < anzahl; ++i) {
      const auto& e = prop[i];
      if (e.type == ESP_BT_GAP_DEV_PROP_COD) audio = istAudioGeraet(*(uint32_t*)e.val);
      else if (e.type == ESP_BT_GAP_DEV_PROP_RSSI) neu.signal = *(int8_t*)e.val;
      else if (e.type == ESP_BT_GAP_DEV_PROP_BDNAME) geraetBenennen(neu, (const char*)e.val, strnlen((const char*)e.val, e.len));
      else if (e.type == ESP_BT_GAP_DEV_PROP_EIR) {
        uint8_t n = 0;
        const uint8_t* name = esp_bt_gap_resolve_eir_data((uint8_t*)e.val, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &n);
        if (!name) name = esp_bt_gap_resolve_eir_data((uint8_t*)e.val, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &n);
        if (name) geraetBenennen(neu, (const char*)name, n);
      }
    }
    std::lock_guard<std::mutex> l(_m);
    BtGeraet* alt = geraetFinden(_gefunden, neu.adresse);
    if (!alt) { if (audio) _gefunden.push_back(neu); return; }
    if (neu.name[0]) memcpy(alt->name, neu.name, sizeof(alt->name));
    alt->signal = std::max(alt->signal, neu.signal);
  }

  static void tonEreignis(esp_a2d_cb_event_t ereignis, esp_a2d_cb_param_t* p) {
    switch (ereignis) {
      case ESP_A2D_PROF_STATE_EVT: _profilAn = p->a2d_prof_stat.init_state == ESP_A2D_INIT_SUCCESS; break;
      case ESP_A2D_CONNECTION_STATE_EVT: {
        const auto s = p->conn_stat.state;
        const bool ziel = istZiel(p->conn_stat.remote_bda);
        Serial.printf("[BT] Verbindung: %d%s\n", (int)s, ziel ? "" : " (fremdes Geraet)");
        if (!ziel) {
          if (s == ESP_A2D_CONNECTION_STATE_CONNECTED) esp_a2d_source_disconnect(p->conn_stat.remote_bda);
          break;
        }
        if (s == ESP_A2D_CONNECTION_STATE_CONNECTED) _stand = BtStand::VERBUNDEN;
        else if (s == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
          _laeuft = _befehlOffen = false;
          _stand = BtStand::GETRENNT;
        }
        break;
      }
      case ESP_A2D_AUDIO_STATE_EVT:
        if (p->audio_stat.state == ESP_A2D_AUDIO_STATE_STARTED) _stille = STILLE;
        _laeuft = p->audio_stat.state == ESP_A2D_AUDIO_STATE_STARTED;
        break;
      case ESP_A2D_MEDIA_CTRL_ACK_EVT:
        if (p->media_ctrl_stat.cmd == ESP_A2D_MEDIA_CTRL_CHECK_SRC_RDY &&
            p->media_ctrl_stat.status == ESP_A2D_MEDIA_CTRL_ACK_SUCCESS &&
            esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START) == ESP_OK) break;
        _befehlOffen = false;
        break;
      default: break;
    }
  }

  // Bluetooth holt sich 44,1 kHz in Stereo, 16 Bit. Fehlt Ton, kommt Stille, sonst wuerde der Strom stocken.
  static int32_t tonHolen(uint8_t* ziel, int32_t bytes) {
    if (!ziel || bytes <= 0) return 0;
    static float pegel = 0;  // folgt _pegel in kleinen Schritten, sonst knackt es beim Verstellen
    int16_t* aus = (int16_t*)ziel;
    int16_t mono[64];
    for (int rest = bytes / 4; rest > 0;) {
      const int n = std::min(rest, 64);
      int da = 0;
      if (_stille > 0) _stille -= n;
      else da = (int)_puffer.lies(mono, n);
      for (int i = 0; i < n; ++i) {
        pegel += 0.002f * (_pegel - pegel);
        const int16_t v = i < da ? (int16_t)(mono[i] * pegel) : 0;
        *aus++ = v;
        *aus++ = v;
      }
      rest -= n;
    }
    return bytes;
  }
};
