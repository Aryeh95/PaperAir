// PaperAir: an air quality display for the Seeed EE05 (and the M5Stack PaperDIY, end of life).
//
// Reads the SEN66 (and an SFA40 if there is one) every second, fetches outdoor air every 10
// minutes, and redraws the e-paper screen when something worth showing has changed.
// Buttons: G4 switches between the main page and the 24-hour trends; G3 does a full refresh.
#include <DNSServer.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <esp_task_wdt.h>

#include <algorithm>
#include <vector>

#include <cstring>
#if defined(BOARD_XIAO_EE05)
#include <Arduino.h>
#include <M5GFX.h>
#include <Wire.h>
#include "epd_ee05.h"
#else
#include <M5Unified.h>
#endif
#include <Preferences.h>
#include <WiFi.h>

#include <ctime>

#include "advice.h"
#include "aqi.h"
#include "config.h"
#include "humidity.h"
#include "outdoor.h"
#include "readings.h"
#include "screen.h"
#include "sensors.h"
#include "settings.h"
#include "mqtt.h"
#include "ota.h"
#include "version.h"
#include "web.h"

using air::Metric;

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

#if defined(BOARD_XIAO_EE05)
M5Canvas canvas;
Sen66 sen66(Wire);
Sfa40 sfa40(Wire);
#else
M5Canvas canvas(&M5.Display);
Sen66 sen66(m5::In_I2C);  // not M5.In_I2C: that reference is only set once M5 is constructed,
                           // which may be after these globals
Sfa40 sfa40(m5::In_I2C);
#endif

air::History history;
Preferences store;             // the settings namespace (the history used to be kept here too)
bool history_fs = false;       // the file system the history is saved to is mounted
bool history_restored = false;
unsigned long history_saved_ms = 0;
air::Readings latest;
bool sensor_seen = false;
unsigned long sensor_ms = 0;      // last good SEN66 reading
unsigned long sensor_try_ms = 0;  // last attempt to start the SEN66
bool sfa40_seen = false;
float hcho = NAN;
unsigned long hcho_ms = 0;
unsigned long sfa40_try_ms = 0;

// What the SEN66 says is wrong with itself ("" = nothing), once it has said so twice in a row
const char *sensor_fault = "";

// What the SEN66's VOC algorithm has learnt about the room. It forgets when it loses power, so a
// copy is kept here and in flash and given back after a short interruption.
uint16_t voc_state[4];
bool voc_state_have = false;
unsigned long voc_state_ms = 0;     // when the copy was read from the sensor
bool voc_learnt = false;            // it has run long enough for the state to be worth keeping
unsigned long voc_since_ms = 0;     // when it started learning
constexpr unsigned long kVocLearnMs = 3UL * 60UL * 60UL * 1000UL;
constexpr unsigned long kVocSaveMs = 5UL * 60UL * 1000UL;
constexpr const char *kVocFile = "/voc.bin";
struct VocFile {
  uint32_t magic, saved_at;   // saved_at: Unix seconds
  uint16_t state[4];
};
constexpr uint32_t kVocMagic = 0x31434F56;   // "VOC1"
VocFile voc_file = {};                       // as found in flash at boot; magic 0 = none, or used

air::Outdoor outdoor;
unsigned long outdoor_ms = 0;      // last good outdoor reading
unsigned long outdoor_try_ms = 0;  // last attempt
bool outdoor_tried = false;

ui::Page page = ui::Page::Main;
unsigned long page_ms = 0;
std::string shown_signature, shown_headline;
air::Advice shown_advice;
bool has_shown_advice = false;
unsigned long drawn_ms = 0, cleaned_ms = 0;
bool redraw_now = true, clean_now = true;

// Setup mode: a hotspot and a captive portal for the settings page, when there's no Wi-Fi to join,
// when joining keeps failing, or when G3 is held for 3 seconds
bool setup_mode = false;
void join_wifi();
unsigned long setup_since = 0;
unsigned long wifi_begin_ms = 0;   // the last join attempt
unsigned long wifi_lost_ms = 0;    // when the Wi-Fi went (or boot, if it never came)
constexpr unsigned long kRetryMs = 30UL * 1000UL;            // rejoin attempts while the Wi-Fi is gone
constexpr unsigned long kSetupRetryMs = 2UL * 60UL * 1000UL; // ... and while the hotspot is up
constexpr unsigned long kHotspotAfterMs = 3UL * 60UL * 1000UL;   // without Wi-Fi this long: open the hotspot
DNSServer dns;
constexpr const char *kSetupSsid = "PaperAir-Setup", *kSetupPassword = "paperair";
constexpr unsigned long kSetupTimeoutMs = 15UL * 60UL * 1000UL;   // then back to trying the Wi-Fi

void enter_setup() {
  if (setup_mode) return;
  setup_mode = true;
  setup_since = millis();
  // The library's own reconnecting keeps the radio hopping channels, and the hotspot can't be seen
  // while it does; keep_connected() retries the saved network every 2 minutes instead
  WiFi.setAutoReconnect(false);
  if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false);
  WiFi.mode(settings.have_wifi() ? WIFI_AP_STA : WIFI_AP);
  if (!WiFi.softAP(kSetupSsid, kSetupPassword)) Serial.println("Setup mode: the hotspot didn't start");
  dns.start(53, "*", WiFi.softAPIP());   // every name resolves to us, so phones open the portal
  Serial.printf("Setup mode: join %s (password %s), then open http://%s/\n", kSetupSsid, kSetupPassword,
                WiFi.softAPIP().toString().c_str());
  redraw_now = true;
}

void leave_setup() {
  if (!setup_mode) return;
  setup_mode = false;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  wifi_lost_ms = millis();   // a fresh 3 minutes of trying before the hotspot comes back
  if (settings.have_wifi() && WiFi.status() != WL_CONNECTED) join_wifi();
  redraw_now = true;
}

bool elapsed(unsigned long since, unsigned long ms) { return millis() - since >= ms; }

// Mesh networks have several access points with the same name; the SDK picks the first it hears.
// From a scan (sync, or async results), find the strongest one. Returns its index or -1.
int strongest_ap(int n) {
  int best = -1;
  for (int i = 0; i < n; i++)
    if (WiFi.SSID(i) == settings.ssid && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
  return best;
}

void begin_wifi_at(int i) {
  Serial.printf("Wi-Fi: joining %s via %s (channel %d, %d dBm)\n", settings.ssid.c_str(), WiFi.BSSIDstr(i).c_str(),
                (int) WiFi.channel(i), (int) WiFi.RSSI(i));
  uint8_t bssid[6];
  memcpy(bssid, WiFi.BSSID(i), 6);
  WiFi.begin(settings.ssid.c_str(), settings.wifi_password.c_str(), WiFi.channel(i), bssid);
}

// Join the saved network, with the static address from the settings or DHCP
bool join_scanning = false;

void join_wifi() {
  IPAddress ip, gw, mask, dns_ip;
  if (settings.have_static_ip() && ip.fromString(settings.static_ip)) {
    if (!mask.fromString(settings.subnet)) mask = IPAddress(255, 255, 255, 0);
    if (!gw.fromString(settings.gateway)) gw = IPAddress(ip[0], ip[1], ip[2], 1);
    if (!dns_ip.fromString(settings.dns)) dns_ip = gw;
    WiFi.config(ip, gw, mask, dns_ip);
  } else {
    WiFi.config(IPAddress(), IPAddress(), IPAddress());   // back to DHCP
  }
  wifi_begin_ms = millis();
  if (settings.roam) {
    const int rc = WiFi.scanNetworks(true, false, false, 200, 0, settings.ssid.c_str());
    if (rc == WIFI_SCAN_RUNNING || rc >= 0) {
      join_scanning = true;
      return;
    }
  }
  join_scanning = false;
  WiFi.begin(settings.ssid.c_str(), settings.wifi_password.c_str());
}

// Every 5 minutes while the signal is weak, look for a stronger access point and move to it
void keep_roaming() {
  static unsigned long checked_ms = 0;
  static bool scanning = false;
  if (!settings.roam) return;
  if (!scanning) {
    if (WiFi.RSSI() > -70 || !elapsed(checked_ms, 5UL * 60UL * 1000UL)) return;
    checked_ms = millis();
    WiFi.scanNetworks(true, false, false, 300, 0, settings.ssid.c_str());   // async, stays connected
    scanning = true;
    return;
  }
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  scanning = false;
  const int best = n > 0 ? strongest_ap(n) : -1;
  if (best >= 0 && memcmp(WiFi.BSSID(best), WiFi.BSSID(), 6) != 0 && WiFi.RSSI(best) >= WiFi.RSSI() + 8) {
    Serial.printf("Wi-Fi: %d dBm here, moving to a stronger access point\n", (int) WiFi.RSSI());
    WiFi.disconnect();
    begin_wifi_at(best);
    wifi_begin_ms = millis();
  }
  WiFi.scanDelete();
}

void setup_display() {
#if defined(BOARD_XIAO_EE05)
  epd_ee05::begin(config::kFlipScreen);
#else
  // Landscape, the right way up for the PaperDIY standing on its long edge
  int rotation = M5.Display.getRotation();
  if (M5.Display.width() < M5.Display.height()) rotation = (rotation + 1) & 3;
  if (config::kFlipScreen) rotation = (rotation + 2) & 3;
  M5.Display.setRotation(rotation);
  M5.Display.setEpdMode(epd_mode_t::epd_quality);
#endif

  canvas.setColorDepth(lgfx::color_depth_t::grayscale_8bit);
  canvas.setPsram(true);
  if (!canvas.createSprite(ui::kWidth, ui::kHeight)) Serial.println("Not enough memory for the screen");
}

// ---- The SEN66's VOC state --------------------------------------------------------------

void load_voc_state() {
  if (!history_fs) return;
  File f = LittleFS.open(kVocFile, "r");
  if (!f) return;
  VocFile v;
  if (f.read(reinterpret_cast<uint8_t *>(&v), sizeof v) == sizeof v && v.magic == kVocMagic) voc_file = v;
  f.close();
}

// The state to start the SEN66 with, or nullptr if there is none recent enough
const uint16_t *recent_voc_state() {
  const time_t t = time(nullptr);
  if (voc_file.magic == kVocMagic && t > 1700000000) {   // from before the restart: now its age is known
    const int64_t age_s = (int64_t) t - voc_file.saved_at;
    if (!voc_state_have && air::voc_state_usable(age_s)) {
      memcpy(voc_state, voc_file.state, sizeof voc_state);
      voc_state_ms = millis() - (unsigned long) age_s * 1000UL;
      voc_state_have = true;
    }
  }
  voc_file.magic = 0;
  return voc_state_have && air::voc_state_usable((millis() - voc_state_ms) / 1000) ? voc_state : nullptr;
}

bool start_sen66() {
  const uint16_t *state = recent_voc_state();
  if (!sen66.begin(state)) return false;
  voc_learnt = state != nullptr;
  voc_since_ms = millis();
  sensor_fault = "";
  Serial.println(state ? "SEN66 started, carrying on with what it knew about VOCs" : "SEN66 started");
  return true;
}

void keep_voc_state(bool force = false) {
  if (!voc_learnt && elapsed(voc_since_ms, kVocLearnMs)) voc_learnt = true;
  if (!voc_learnt || !sensor_seen || elapsed(sensor_ms, 5000)) return;
  static unsigned long try_ms = 0;
  if (!force && !elapsed(try_ms, kVocSaveMs)) return;
  try_ms = millis();
  uint16_t w[4];
  if (!sen66.voc_state(w)) return;
  memcpy(voc_state, w, sizeof voc_state);
  voc_state_ms = millis();
  voc_state_have = true;
  const time_t t = time(nullptr);
  if (!history_fs || t < 1700000000) return;
  VocFile v = {kVocMagic, (uint32_t) t, {w[0], w[1], w[2], w[3]}};
  File f = LittleFS.open("/voc.tmp", "w");
  if (!f) return;
  const bool ok = f.write(reinterpret_cast<const uint8_t *>(&v), sizeof v) == sizeof v;
  f.close();
  if (ok) LittleFS.rename("/voc.tmp", kVocFile);
}

// ---- Trouble with the SEN66 -------------------------------------------------------------

void check_sensor_status() {
  static unsigned long check_ms = 0;
  static const char *last = "";
  if (!elapsed(check_ms, 30000)) return;
  check_ms = millis();
  uint32_t status;
  if (!sen66.status(status)) return;
  const char *fault = air::sen66_fault(status);
  // Twice in a row (the flags are cleared by reading them), so a blip isn't shown
  const char *shown = strcmp(fault, last) == 0 ? fault : (*fault ? sensor_fault : "");
  if (strcmp(shown, sensor_fault) != 0) {
    if (*shown) Serial.printf("SEN66: it reports a fault: %s\n", shown);
    else Serial.println("SEN66: the fault has cleared");
    sensor_fault = shown;
    redraw_now = true;
  }
  last = fault;
}

#if defined(BOARD_XIAO_EE05)
// The sensor carrier can switch the sensors' power. When starting the SEN66 again doesn't bring
// it back, turn them off for a second. The SFA40 is on the same supply and has to warm up again,
// so this waits longer each time, and happens only once if there has never been a SEN66.
void power_cycle_sensors() {
  static unsigned long done_ms = 0, wait_ms = 0;
  static bool done = false;
  if (epd_ee05::kPinSensEn < 0) return;
  const unsigned long since = sensor_seen ? sensor_ms : 0;   // 0 = boot
  if (!elapsed(since, 60000)) {
    if (sensor_seen) done = false;   // working
    return;
  }
  if (done && (!sensor_seen || !elapsed(done_ms, wait_ms))) return;
  if (done) wait_ms = std::min(wait_ms * 2, 60UL * 60UL * 1000UL);
  else wait_ms = 5UL * 60UL * 1000UL;
  Serial.println("SEN66: no answer, turning the sensors' power off and on");
  // Both bus lines low while the power is off, so it can't leak in through them
  Wire.end();
  for (const uint8_t pin : {epd_ee05::kPinSda, epd_ee05::kPinScl}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  digitalWrite(epd_ee05::kPinSensEn, LOW);
  delay(1000);
  for (const uint8_t pin : {epd_ee05::kPinSda, epd_ee05::kPinScl}) pinMode(pin, INPUT);
  digitalWrite(epd_ee05::kPinSensEn, HIGH);
  delay(200);   // the SEN66 answers 100 ms after power-on
  Wire.begin(epd_ee05::kPinSda, epd_ee05::kPinScl, 100000);
  sen66.reset();
  sfa40.reset();
  if (!sfa40_seen) sfa40_seen = sfa40.begin();   // it may have been stuck at boot too
  hcho = NAN;
  sensor_try_ms = sfa40_try_ms = millis() - 10000;   // start both straight away
  done = true;
  done_ms = millis();
}
#endif

void read_sensors() {
  static unsigned long read_ms = 0;
  if (!elapsed(read_ms, 1000)) return;
  read_ms = millis();

#if defined(BOARD_XIAO_EE05)
  power_cycle_sensors();
#endif
  // A saved VOC state is only good if it's recent, which takes the time from the time server: give
  // it up to 30 seconds after a restart before starting the SEN66 without
  if (sensor_try_ms == 0 && voc_file.magic == kVocMagic && time(nullptr) < 1700000000 && millis() < 30000) return;

  const unsigned long last_sen = sensor_seen ? sensor_ms : sensor_try_ms;
  if (sen66.started() && elapsed(last_sen, 15000) && elapsed(sensor_try_ms, 15000)) {
    sen66.reset();  // stopped answering (e.g. a brief power dip reset it to idle): start it again
  }
  if (!sen66.started() && (sensor_try_ms == 0 || elapsed(sensor_try_ms, 10000))) {
    sensor_try_ms = millis();
    if (!start_sen66()) Serial.println("No SEN66 found");
  }
  if (sfa40_seen) {
    if (sfa40.found() && elapsed(hcho_ms, 15000) && elapsed(sfa40_try_ms, 15000)) sfa40.reset();
    if (!sfa40.found() && elapsed(sfa40_try_ms, 10000)) {
      sfa40_try_ms = millis();
      if (sfa40.begin()) Serial.println("SFA40 restarted");
    }
    air::Sfa40Values f;
    if (sfa40.read(f)) {
      hcho = f.hcho;  // NAN for the first 10 minutes while it warms up
      hcho_ms = millis();
    }
  }

  air::Sen66Values s;
  if (!sen66.read(s)) return;
  sensor_seen = true;
  sensor_ms = millis();

  air::Readings r;
  r[Metric::CO2] = s.co2;
  r[Metric::PM1] = s.pm1;
  r[Metric::PM25] = s.pm25;
  r[Metric::PM10] = s.pm10;
  r[Metric::VOC] = s.voc;
  r[Metric::NOx] = s.nox;
  r[Metric::Temp] = air::compensate_temperature(s.temperature, settings.temperature_offset_c);
  r[Metric::Humidity] = air::compensate_humidity(s.humidity, s.temperature, settings.temperature_offset_c);
  r[Metric::HCHO] = (sfa40.found() && !elapsed(hcho_ms, 30000)) ? hcho : NAN;
  latest = r;
  history.add(millis(), r);
  check_sensor_status();
  keep_voc_state();
}

void keep_connected() {
  if (join_scanning) {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    join_scanning = false;
    const int best = n > 0 ? strongest_ap(n) : -1;
    if (best >= 0) begin_wifi_at(best);
    else WiFi.begin(settings.ssid.c_str(), settings.wifi_password.c_str());
    WiFi.scanDelete();
    wifi_begin_ms = millis();
  }

  static bool was_connected = false;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != was_connected) {
    Serial.println(connected ? "Wi-Fi connected, IP " + WiFi.localIP().toString() : String("Wi-Fi lost"));
    was_connected = connected;
    if (!connected) wifi_lost_ms = millis();
  }
  if (!connected) {
    if (!settings.have_wifi()) {
      enter_setup();
      return;
    }
    // Keep trying the saved network, and open the setup hotspot only after 3 minutes without it,
    // so a router restart or a mesh hand-over doesn't leave the screen asking to be set up
    if (elapsed(wifi_begin_ms, setup_mode ? kSetupRetryMs : kRetryMs)) {
      Serial.println("Wi-Fi: trying again");
      join_wifi();
    }
    if (!setup_mode && elapsed(wifi_lost_ms, kHotspotAfterMs)) enter_setup();
    return;
  }
  if (setup_mode && settings.have_wifi() && elapsed(setup_since, 60UL * 1000UL)) leave_setup();   // joined after all
  keep_roaming();

  // Outdoor air: fetched in the background on connecting, then every 10 minutes (a minute after a failure)
  air::Outdoor fresh;
  if (outdoor_poll(fresh)) {
    outdoor_try_ms = millis();
    if (fresh.ok) {
      outdoor = fresh;
      outdoor_ms = millis();
    }
  }
  const unsigned long wait = (outdoor.ok ? config::kOutdoorUpdateMs : 60UL * 1000UL);
  if (!outdoor_busy() && (!outdoor_tried || elapsed(outdoor_try_ms, wait))) {
    outdoor_tried = true;
    outdoor_try_ms = millis();
    outdoor_start();
  }
  // Forget it if nothing new has come in for an hour
  if (outdoor.ok && elapsed(outdoor_ms, 60UL * 60UL * 1000UL)) outdoor = air::Outdoor();
}

// The history is kept against the clock so it can be carried over a restart: loaded once the
// time server has set the clock, saved every 5 minutes after that. It goes in a file on the
// 3.4 MB data partition: at 10 KB it was too big for the 20 KB settings store (NVS), which needs
// room for the new copy before it drops the old one, so every save after the first failed.
constexpr const char *kHistoryFile = "/history.bin";

size_t read_history(uint8_t *buf, size_t cap) {
  if (history_fs) {
    File f = LittleFS.open(kHistoryFile, "r");
    if (f) {
      const size_t n = f.read(buf, cap);
      f.close();
      return n;
    }
  }
  // Firmware before 1.8 kept it in NVS: use that once, then free the space
  const size_t n = store.getBytes("history", buf, cap);
  if (store.isKey("history")) store.remove("history");
  return n;
}

bool write_history(const uint8_t *buf, size_t n) {
  if (!history_fs) return false;
  // Written beside the old copy and renamed over it, so a restart mid-write keeps the old one
  File f = LittleFS.open("/history.tmp", "w");
  if (!f) return false;
  const bool ok = f.write(buf, n) == n;
  f.close();
  return ok && LittleFS.rename("/history.tmp", kHistoryFile);
}

void save_history_now(time_t t) {
  static uint8_t buf[air::History::kSaveSize];
  const size_t n = history.save(buf, sizeof buf, (uint32_t) t);
  if (n && !write_history(buf, n)) Serial.println("History: could not save to flash");
  history_saved_ms = millis();
}

void keep_history(bool force = false) {
  const time_t t = time(nullptr);
  if (t < 1700000000) return;
  if (!history_restored) {
    history_restored = true;
    static uint8_t buf[air::History::kSaveSize];
    const size_t n = read_history(buf, sizeof buf);
    if (n && history.restore(buf, n, (uint32_t) t, millis())) Serial.println("History restored from flash");
    else if (n) Serial.println("History in flash was too old (or from another clock) to use");
    history_saved_ms = millis();
    if (force) save_history_now(t);
  } else if (force || elapsed(history_saved_ms, air::History::kBucketMs)) {
    save_history_now(t);
  }
}

ui::ScreenData screen_data() {
  ui::ScreenData d;
  d.now = latest;
  d.history = &history;
  d.outdoor = outdoor;
  const bool sensor_ok = sensor_seen && !elapsed(sensor_ms, 30000);
  if (!sensor_ok) d.now = air::Readings();
  d.advice = air::advise(d.now, history, outdoor, sensor_seen, sensor_ok, settings.voc_alerts, settings.co2_alerts,
                         has_shown_advice ? &shown_advice : nullptr);
  if (sensor_ok) air::note_sensor_fault(d.advice, sensor_fault);
  d.voc_alerts = settings.voc_alerts;
  d.co2_alerts = settings.co2_alerts;
  auto metric = [](int n) { return n >= 0 && n < (int) Metric::Temp ? (Metric) n : Metric::Count; };
  d.big = metric(settings.plot_big);
  for (int i = 0; i < 3; i++) d.side[i] = metric(settings.plot_side[i]);
  d.span_hours = settings.plot_hours == 6 || settings.plot_hours == 12 ? settings.plot_hours : 24;
  d.fit_scale = settings.plot_fit;
  const float pm25 = d.now[Metric::PM25];
  d.indoor_aqi = std::isnan(pm25) ? -1 : air::aqi_from_pm25(pm25);
  d.hcho_fitted = sfa40_seen;
  d.fahrenheit = settings.fahrenheit;
  d.clock_24h = settings.clock_24h;
  d.wifi_ok = WiFi.status() == WL_CONNECTED;
  const time_t t = time(nullptr);
  d.time_valid = t > 1700000000;  // set by the time server
  if (d.time_valid) localtime_r(&t, &d.local_time);
  d.page = page;
  if (setup_mode) {
    // Lost the saved network, or never had one (or G3 was held)
    const bool lost = settings.have_wifi() && !d.wifi_ok;
    d.advice.headline = lost ? "Can't reach the Wi-Fi." : "Set me up.";
    d.advice.detail = (lost ? "Still trying " + std::string(settings.ssid.c_str()) + ". To change it, join " : std::string("On your phone, join the Wi-Fi network ")) +
                      kSetupSsid + " (password " + kSetupPassword + ").";
    d.advice.outdoor = "A setup page opens. If it doesn't, go to http://" + std::string(WiFi.softAPIP().toString().c_str()) + "/";
  }
  return d;
}

#if !defined(BOARD_XIAO_EE05)
// M5GFX's quality mode erases and redraws every pixel it is given, changed or not (a finished
// pixel is marked done, so the next request for the same value counts as a change). Pushing the
// whole canvas would flash the whole screen every minute, so only the blocks that changed since
// the last push are sent, each as its own update. The rest of the screen stays still.
uint8_t *shown_pixels = nullptr;   // the canvas as last pushed (PSRAM); nullptr = push everything

void push_changed() {
  constexpr int kTile = 16;
  const int w = canvas.width(), h = canvas.height();
  const size_t stride = canvas.bufferLength() / h;
  const auto *now = static_cast<const uint8_t *>(canvas.getBuffer());
  const int tiles_x = (w + kTile - 1) / kTile;
  struct Rect { int x0, x1, y0, y1; };
  std::vector<Rect> open, done;   // open: rectangles that may still grow downward
  int changed_tiles = 0;
  for (int y0 = 0; y0 < h; y0 += kTile) {
    const int y1 = std::min(h, y0 + kTile);
    std::vector<Rect> runs;
    int run_start = -1;
    for (int tx = 0; tx <= tiles_x; tx++) {
      bool changed = false;
      if (tx < tiles_x) {
        const int x0 = tx * kTile, x1 = std::min(w, x0 + kTile);
        for (int y = y0; y < y1 && !changed; y++)
          changed = memcmp(now + y * stride + x0, shown_pixels + y * stride + x0, x1 - x0) != 0;
      }
      if (changed) {
        changed_tiles++;
        if (run_start < 0) run_start = tx;
      } else if (run_start >= 0) {
        runs.push_back({run_start * kTile, std::min(w, tx * kTile), y0, y1});
        run_start = -1;
      }
    }
    // A run directly below an open rectangle of the same width extends it; the rest close
    std::vector<Rect> next;
    for (auto &r : runs) {
      auto it = std::find_if(open.begin(), open.end(), [&](const Rect &o) { return o.x0 == r.x0 && o.x1 == r.x1 && o.y1 == y0; });
      if (it != open.end()) {
        it->y1 = y1;
        next.push_back(*it);
        open.erase(it);
      } else {
        next.push_back(r);
      }
    }
    done.insert(done.end(), open.begin(), open.end());
    open = next;
  }
  done.insert(done.end(), open.begin(), open.end());
  if (changed_tiles * 2 > tiles_x * ((h + kTile - 1) / kTile)) {   // most of it changed (a page switch): one push
    canvas.pushSprite(0, 0);
    M5.Display.display();
    return;
  }
  for (const auto &r : done) {
    while (M5.Display.displayBusy()) delay(1);
    M5.Display.setClipRect(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);
    canvas.pushSprite(0, 0);
    M5.Display.clearClipRect();
    M5.Display.display();   // its own update, so the space between rectangles is left alone
  }
}
#endif  // !BOARD_XIAO_EE05

void update_screen() {
  static unsigned long check_ms = 0;
  if (!redraw_now && !elapsed(check_ms, 1000)) return;
  check_ms = millis();

  const ui::ScreenData d = screen_data();
  const std::string sig = ui::signature(d);
  const bool advice_changed = d.advice.headline != shown_headline;
  if (!redraw_now && (sig == shown_signature || (!advice_changed && !elapsed(drawn_ms, config::kScreenUpdateMs)))) {
    return;
  }

  ui::draw(canvas, d);
#if defined(BOARD_XIAO_EE05)
  const bool do_clean = clean_now || elapsed(cleaned_ms, config::kCleanRefreshMs);
  epd_ee05::push(canvas, do_clean ? epd_ee05::RefreshMode::Clean : epd_ee05::RefreshMode::Fast);
  if (do_clean) cleaned_ms = millis();
#else
  M5.Display.waitDisplay();
  bool push_all = shown_pixels == nullptr;
  if (clean_now || elapsed(cleaned_ms, config::kCleanRefreshMs)) {
    push_all = true;
    // Black, then white, then the picture: clears any faint ghost of earlier screens
    M5.Display.setEpdMode(epd_mode_t::epd_fast);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.waitDisplay();
    M5.Display.fillScreen(TFT_WHITE);
    M5.Display.waitDisplay();
    cleaned_ms = millis();
  }
  M5.Display.setEpdMode(epd_mode_t::epd_quality);
  if (push_all) {
    canvas.pushSprite(0, 0);
    M5.Display.display();
  } else {
    push_changed();
  }
  M5.Display.waitDisplay();
  if (!shown_pixels) shown_pixels = static_cast<uint8_t *>(heap_caps_malloc(canvas.bufferLength(), MALLOC_CAP_SPIRAM));
  if (shown_pixels) memcpy(shown_pixels, canvas.getBuffer(), canvas.bufferLength());
#endif

  shown_signature = sig;
  shown_headline = d.advice.headline;
  if (!setup_mode) {
    shown_advice = d.advice;
    has_shown_advice = true;
  }
  drawn_ms = millis();
  redraw_now = clean_now = false;
}

void check_buttons() {
#if defined(BOARD_XIAO_EE05)
  // Active-LOW buttons on EE05 top edge:
  //   KEY2 (GPIO3, left button)  = Refresh (short press) / toggle Setup AP (hold 3 s)
  //   KEY3 (GPIO8, right button) = Next Page (Main <-> Trends)
  struct DebouncedBtn {
    uint8_t pin;
    bool stable = false;
    bool raw_last = false;
    unsigned long raw_ms = 0;
    unsigned long pressed_ms = 0;
    bool hold_fired = false;

    void update(bool &short_press, bool &long_hold) {
      short_press = long_hold = false;
      const bool raw = (digitalRead(pin) == LOW);
      const unsigned long now = millis();
      if (raw != raw_last) {
        raw_last = raw;
        raw_ms = now;
      }
      if (now - raw_ms >= 35 && raw != stable) {
        stable = raw;
        if (stable) {
          pressed_ms = now;
          hold_fired = false;
        } else if (!hold_fired) {
          short_press = true;
        }
      }
      if (stable && !hold_fired && (now - pressed_ms >= 3000)) {
        hold_fired = true;
        long_hold = true;
      }
    }
  };

  static DebouncedBtn btn_refresh{epd_ee05::kPinBtnRefresh};
  static DebouncedBtn btn_page{epd_ee05::kPinBtnPage};

  bool ref_short = false, ref_hold = false;
  bool page_short = false, page_hold = false;
  btn_refresh.update(ref_short, ref_hold);
  btn_page.update(page_short, page_hold);

  if (ref_hold) {
    if (setup_mode) leave_setup(); else enter_setup();
  }
  if (ref_short) {
    redraw_now = clean_now = true;
  }
  if (page_short) {
    page = page == ui::Page::Main ? ui::Page::Trends : ui::Page::Main;
    page_ms = millis();
    redraw_now = true;
  }
#else
  M5.update();
  static bool held = false;   // G3 held for 3 seconds opens the setup hotspot, or closes it again
  if (M5.BtnB.pressedFor(3000)) {
    if (!held) {
      held = true;
      if (setup_mode) leave_setup(); else enter_setup();
    }
  } else if (M5.BtnB.isReleased()) {
    held = false;
  }
  if (M5.BtnA.wasPressed()) {
    page = page == ui::Page::Main ? ui::Page::Trends : ui::Page::Main;
    page_ms = millis();
    redraw_now = true;
  }
  if (M5.BtnB.wasReleased() && !M5.BtnB.wasReleaseFor(3000)) redraw_now = clean_now = true;
#endif
  if (page == ui::Page::Trends && elapsed(page_ms, config::kTrendsTimeoutMs)) {
    page = ui::Page::Main;
    redraw_now = true;
  }
}

void log_readings() {
  static unsigned long log_ms = 0;
  if (!elapsed(log_ms, 60000)) return;
  log_ms = millis();
  const auto &r = latest;
  Serial.printf("CO2 %.0f  PM2.5 %.1f  VOC %.0f  NOx %.0f  HCHO %.0f  %.1f C  %.0f%%  outdoor AQI %d\n",
                r[Metric::CO2], r[Metric::PM25], r[Metric::VOC], r[Metric::NOx], r[Metric::HCHO], r[Metric::Temp],
                r[Metric::Humidity], outdoor.ok ? outdoor.aqi : -1);
}

String ago_text(unsigned long ms) {
  const unsigned long s = ms / 1000;
  char buf[32];
  if (s < 60) snprintf(buf, sizeof buf, "%lu s ago", s);
  else if (s < 3600) snprintf(buf, sizeof buf, "%lu min ago", s / 60);
  else snprintf(buf, sizeof buf, "%lu h %lu min ago", s / 3600, (s % 3600) / 60);
  return buf;
}

}  // namespace

void setup() {
  // If new firmware hangs, restart after 60 s so the bootloader can roll back to the previous slot
  const esp_task_wdt_config_t wdt = {60000, 0, true};
  if (esp_task_wdt_reconfigure(&wdt) == ESP_ERR_INVALID_STATE) esp_task_wdt_init(&wdt);
  esp_task_wdt_add(nullptr);

#if defined(BOARD_XIAO_EE05)
  Serial.begin(115200);
  pinMode(epd_ee05::kPinBtnRefresh, INPUT_PULLUP);
  pinMode(epd_ee05::kPinBtnPage, INPUT_PULLUP);
  if (epd_ee05::kPinSensEn >= 0) {
    pinMode(epd_ee05::kPinSensEn, OUTPUT);
    digitalWrite(epd_ee05::kPinSensEn, HIGH);
  }
  // Power on the panel & extension 3V3 rail first (also gives sensors time to finish POR), then start I2C
  setup_display();
  Wire.begin(epd_ee05::kPinSda, epd_ee05::kPinScl, 100000);
  Serial.printf("PaperAir %s (EE05, I2C SDA=%u SCL=%u, built %s) starting\n", kVersion, epd_ee05::kPinSda,
                epd_ee05::kPinScl, kBuild);
#else
  auto cfg = M5.config();
  cfg.clear_display = false;  // the first screen does a full refresh anyway
  M5.begin(cfg);
  M5.Power.M5pm1.setLedEnLevel(config::kPowerLed);  // the red LED by the power switch
  Serial.begin(115200);
  Serial.printf("PaperAir %s (built %s) starting\n", kVersion, kBuild);

  setup_display();
#endif
  store.begin("paperair");
  // The data partition; formatted the first time (a few seconds, once)
  history_fs = LittleFS.begin(true, "/littlefs", 4, "spiffs");
  if (!history_fs) Serial.println("History: no file system, it won't survive a restart");
  sfa40_seen = sfa40.begin();
  if (sfa40_seen) hcho_ms = sfa40_try_ms = millis();
  Serial.println(sfa40_seen ? "SFA40 found (formaldehyde readings start after 10 minutes)" : "No SFA40");

  load_voc_state();

  settings_load();
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("paperair");
  WiFi.setAutoReconnect(true);
  if (settings.have_wifi()) join_wifi();
  else enter_setup();
  configTzTime(settings.time_zone.c_str(), "pool.ntp.org", "time.google.com");

  WebHooks hooks;
  hooks.data = screen_data;
  hooks.refresh = [] { redraw_now = clean_now = true; };
  hooks.toggle_page = [] {
    page = page == ui::Page::Main ? ui::Page::Trends : ui::Page::Main;
    page_ms = millis();
    redraw_now = true;
  };
  hooks.sen66_status = []() -> String {
    if (sensor_seen) {
      const bool stopped = elapsed(sensor_ms, 30000);
      return (stopped ? "stopped, " : "reading, ") + ago_text(millis() - sensor_ms) +
             (!stopped && *sensor_fault ? String(", fault: ") + sensor_fault : String());
    }
    return sen66.started() ? "warming up" : "not found";
  };
  hooks.outdoor_age_ms = [] { return millis() - outdoor_ms; };
  hooks.in_setup = [] { return setup_mode; };
  hooks.enter_setup = [] { enter_setup(); };
  hooks.before_restart = [] {
    keep_history(true);
    keep_voc_state(true);
  };
  hooks.settings_changed = [](bool wifi_changed, bool outdoor_changed) {
    settings_save();
    configTzTime(settings.time_zone.c_str(), "pool.ntp.org", "time.google.com");
    if (wifi_changed) {
      if (setup_mode) {
        // Join the new network; the setup hotspot stays up a minute in case it fails
        WiFi.mode(WIFI_AP_STA);
        setup_since = millis();
      } else {
        WiFi.disconnect(false);
      }
      wifi_lost_ms = millis();
      join_wifi();
    }
    if (outdoor_changed) outdoor_tried = false;
    ota_set_password(settings.web_password);
    mqtt_reconfigure();
    redraw_now = true;
  };
  web_begin(hooks);

  MqttHooks mq;
  mq.data = screen_data;
  mq.sensor_fault = [] { return !sensor_seen || elapsed(sensor_ms, 30000) ? "not answering" : *sensor_fault ? sensor_fault : "none"; };
  mq.refresh = hooks.refresh;
  mq.toggle_page = hooks.toggle_page;
  mq.before_restart = hooks.before_restart;
  mqtt_begin(mq);
}

void loop() {
  esp_task_wdt_reset();
  check_buttons();
  read_sensors();
  keep_connected();
  keep_history();
  update_screen();
  log_readings();
  if (setup_mode) {
    dns.processNextRequest();
    if (settings.have_wifi() && elapsed(setup_since, kSetupTimeoutMs)) leave_setup();
  }
  web_loop();
  ota_loop();
  mqtt_loop();
  delay(20);
}
