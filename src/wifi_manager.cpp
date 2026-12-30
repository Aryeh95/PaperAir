#include "wifi_manager.h"
#include "settings.h"
#include "config.h"
#include <DNSServer.h>
#include <WiFi.h>
#include "outdoor.h"
static bool redraw_now = false;
static bool elapsed(unsigned long since, unsigned long ms) { return millis() - since >= ms; }
air::Outdoor outdoor;
unsigned long outdoor_ms = 0;      // last good outdoor reading
unsigned long outdoor_try_ms = 0;  // last attempt
bool outdoor_tried = false;

// Setup mode: a hotspot and a captive portal for the settings page, when there's no Wi-Fi to join,
// when joining keeps failing, or when G3 is held for 3 seconds
bool setup_mode = false, show_setup = false;
void join_wifi();
unsigned long setup_since = 0;
unsigned long wifi_begin_ms = 0;                                // the last join attempt
unsigned long wifi_lost_ms = 0;                                 // when the Wi-Fi went (or boot, if it never came)
constexpr unsigned long kRetryMs = 30UL * 1000UL;               // rejoin attempts while the Wi-Fi is gone
constexpr unsigned long kSetupRetryMs = 2UL * 60UL * 1000UL;    // ... and while the hotspot is up
constexpr unsigned long kHotspotAfterMs = 3UL * 60UL * 1000UL;  // without Wi-Fi this long: open the hotspot
DNSServer dns;
constexpr const char *kSetupSsid = "PaperAir-Setup", *kSetupPassword = "paperair";
constexpr unsigned long kSetupTimeoutMs = 15UL * 60UL * 1000UL;  // then back to trying the Wi-Fi

void enter_setup(bool manual) {
  show_setup = manual || !settings.have_wifi();
  if (setup_mode) {
    if (manual) {
      redraw_now = true;
      setup_since = millis();
    }
    return;
  }
  setup_mode = true;
  setup_since = millis();
  // The library's own reconnecting keeps the radio hopping channels, and the hotspot can't be seen
  // while it does; keep_connected() retries the saved network every 2 minutes instead
  WiFi.setAutoReconnect(false);
  if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false);
  WiFi.mode(settings.have_wifi() ? WIFI_AP_STA : WIFI_AP);
  if (!WiFi.softAP(kSetupSsid, kSetupPassword)) Serial.println("Setup mode: the hotspot didn't start");
  dns.start(53, "*", WiFi.softAPIP());  // every name resolves to us, so phones open the portal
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
  wifi_lost_ms = millis();  // a fresh 3 minutes of trying before the hotspot comes back
  if (settings.have_wifi() && WiFi.status() != WL_CONNECTED) join_wifi();
  redraw_now = true;
}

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
                (int)WiFi.channel(i), (int)WiFi.RSSI(i));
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
    WiFi.config(IPAddress(), IPAddress(), IPAddress());  // back to DHCP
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
    WiFi.scanNetworks(true, false, false, 300, 0, settings.ssid.c_str());  // async, stays connected
    scanning = true;
    return;
  }
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  scanning = false;
  const int best = n > 0 ? strongest_ap(n) : -1;
  if (best >= 0 && memcmp(WiFi.BSSID(best), WiFi.BSSID(), 6) != 0 && WiFi.RSSI(best) >= WiFi.RSSI() + 8) {
    Serial.printf("Wi-Fi: %d dBm here, moving to a stronger access point\n", (int)WiFi.RSSI());
    WiFi.disconnect();
    begin_wifi_at(best);
    wifi_begin_ms = millis();
  }
  WiFi.scanDelete();
}

void keep_connected() {
  if (outdoor.ok && air::expired(millis(), outdoor_ms, 3600000UL)) outdoor = {};
  if (join_scanning) {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    join_scanning = false;
    const int best = n > 0 ? strongest_ap(n) : -1;
    if (best >= 0)
      begin_wifi_at(best);
    else
      WiFi.begin(settings.ssid.c_str(), settings.wifi_password.c_str());
    WiFi.scanDelete();
    wifi_begin_ms = millis();
  }

  static bool was_connected = false;
  static unsigned long connected_ms = 0;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != was_connected) {
    Serial.println(connected ? "Wi-Fi connected, IP " + WiFi.localIP().toString() : String("Wi-Fi lost"));
    was_connected = connected;
    if (!connected) {
      wifi_lost_ms = millis();
    } else {
      connected_ms = millis();
      // Start name resolution only once the station has an address.
      configTzTime(settings.time_zone.c_str(), "pool.ntp.org", "time.google.com");
    }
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
    if (!setup_mode && elapsed(wifi_lost_ms, kHotspotAfterMs)) enter_setup(false);
    return;
  }
  if (setup_mode && settings.have_wifi() && elapsed(setup_since, 60UL * 1000UL)) leave_setup();  // joined after all
  keep_roaming();

  // Outdoor air: fetched in the background on connecting, then every 10 minutes (a minute after a failure)
  static bool failed = false;
  air::Outdoor fresh;
  if (outdoor_poll(fresh)) {
    failed = !fresh.ok;
    outdoor_try_ms = millis();
    if (fresh.ok && outdoor_tried) {
      outdoor = fresh;
      outdoor_ms = millis();
    }
  }
  const unsigned long wait = (outdoor.ok && !failed ? config::kOutdoorUpdateMs : 60UL * 1000UL);
  // Let the time server go first after joining. If the network blocks it, carry on after a minute:
  // this build's TLS checks who signed a certificate but not its dates, so it works without a clock.
  const bool clock_done = time(nullptr) > 1700000000 || elapsed(connected_ms, 60UL * 1000UL);
  if (clock_done && !outdoor_busy() && (!outdoor_tried || elapsed(outdoor_try_ms, wait))) {
    outdoor_tried = true;
    outdoor_try_ms = millis();
    outdoor_start();
  }
}

void network_begin() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("paperair");
  WiFi.setAutoReconnect(true);
  if (settings.have_wifi())
    join_wifi();
  else
    enter_setup();
}
void network_changed(bool wifi_changed, bool outdoor_changed) {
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
  if (outdoor_changed) {
    outdoor_tried = false;
    outdoor = {};
  }
}
bool in_setup() { return setup_mode; }
unsigned long outdoor_age() { return millis() - outdoor_ms; }
void network_loop(bool &redraw) {
  keep_connected();
  if (setup_mode) {
    dns.processNextRequest();
    if (settings.have_wifi() && elapsed(setup_since, kSetupTimeoutMs)) leave_setup();
  }

  redraw |= redraw_now;
  redraw_now = false;
}
void network_snapshot(ui::ScreenData &d) {
  d.outdoor = outdoor;
  d.outdoor_minutes = outdoor_age() / 60000;
  d.wifi_ok = WiFi.status() == WL_CONNECTED;
}
void setup_instructions(ui::ScreenData &d) {
  if (setup_mode && show_setup) {
    d.page = ui::Page::Main;
    d.advice = {};
    if (std::isfinite(d.now[air::Metric::CO2])) d.advice.mood = air::Mood::Fine;
    d.fault = false;
    // Lost the saved network, or never had one (or G3 was held)
    const bool lost = settings.have_wifi() && !d.wifi_ok;
    d.advice.headline = lost ? "Can't reach the Wi-Fi." : "Set me up.";
    d.advice.detail = (lost ? "Still trying " + std::string(settings.ssid.c_str()) + ". To change it, join "
                            : std::string("On your phone, join the Wi-Fi network ")) +
                      kSetupSsid + " (password " + kSetupPassword + ").";
    d.advice.outdoor =
        "A setup page opens. If it doesn't, go to http://" + std::string(WiFi.softAPIP().toString().c_str()) + "/";
  }
}
