#include "web.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include <cmath>
#include <cstring>

#include "advice.h"
#include "aqi.h"
#include "config.h"
#include "ota.h"
#include "mqtt.h"
#include "settings.h"
#include "version.h"
#include "web_assets.h"
#include "history_store.h"
#include "outdoor.h"

namespace {

constexpr const char *kMetricKeys[air::kMetrics] = {"co2", "pm1",  "pm25", "pm10",    "voc",
                                                    "nox", "hcho", "temp", "humidity"};

WebServer server(80);
WebHooks hooks;
String session;          // the cookie value of the one signed-in session; empty = nobody signed in
bool upload_ok = false;  // the firmware upload in progress came from a signed-in browser

bool password_set() { return settings.web_password.length() > 0; }

bool signed_in() {
  if (!password_set()) return true;
  if (server.hasHeader("Cookie")) {
    const String c = server.header("Cookie");
    const int i = c.indexOf("sid=");
    if (i >= 0 && session.length()) {
      String v = c.substring(i + 4);
      const int e = v.indexOf(';');
      if (e >= 0) v = v.substring(0, e);
      if (v == session) return true;
    }
  }
  if (server.hasHeader("Authorization")) {
    const String a = server.header("Authorization");
    if (a.startsWith("Bearer ") && a.substring(7) == settings.web_password) return true;
  }
  return false;
}

bool require_login(bool page) {
  if (signed_in()) return true;
  if (server.hasHeader("Authorization")) delay(500);  // slow down Bearer guessing too
  if (page) {
    server.sendHeader("Location", "/login");
    server.send(302, "text/plain", "");
  } else {
    server.send(401, "application/json", "{\"error\":\"sign in\"}");
  }
  return false;
}

// On the setup hotspot the settings page is open (the hotspot has its own password)
bool in_setup() { return hooks.in_setup && hooks.in_setup(); }

bool on_hotspot() { return in_setup() && server.client().localIP() == WiFi.softAPIP(); }

bool settings_allowed() { return on_hotspot() || require_login(true); }

String ago(unsigned long ms) {
  const unsigned long s = ms / 1000;
  char buf[32];
  if (s < 60)
    snprintf(buf, sizeof buf, "%lu s ago", s);
  else if (s < 3600)
    snprintf(buf, sizeof buf, "%lu min ago", s / 60);
  else
    snprintf(buf, sizeof buf, "%lu h %lu min ago", s / 3600, (s % 3600) / 60);
  return buf;
}

String uptime() {
  const unsigned long s = millis() / 1000;
  char buf[40];
  if (s < 3600)
    snprintf(buf, sizeof buf, "%lu min", s / 60);
  else if (s < 86400)
    snprintf(buf, sizeof buf, "%lu h %lu min", s / 3600, (s % 3600) / 60);
  else
    snprintf(buf, sizeof buf, "%lu d %lu h", s / 86400, (s % 86400) / 3600);
  return buf;
}

String html_escape(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (const char c : s) {
    switch (c) {
      case '&':
        o += "&amp;";
        break;
      case '<':
        o += "&lt;";
        break;
      case '>':
        o += "&gt;";
        break;
      case '"':
        o += "&quot;";
        break;
      case '\'':
        o += "&#39;";
        break;
      default:
        o += c;
    }
  }
  return o;
}

void set_number(JsonObject o, const char *key, float v, int decimals) {
  if (std::isnan(v))
    o[key] = nullptr;
  else
    o[key] = std::round(v * std::pow(10.0f, decimals)) / std::pow(10.0f, decimals);
}

int decimals_for(int m) { return m == (int)air::Metric::Temp || (m >= 1 && m <= 3) ? 1 : 0; }

void handle_now() {
  if (!require_login(false)) return;
  const ui::ScreenData d = hooks.data();
  JsonDocument doc;
  JsonObject r = doc["readings"].to<JsonObject>();
  for (int m = 0; m < air::kMetrics; m++) {
    float v = d.now.v[m];
    if (m == (int)air::Metric::Temp && d.fahrenheit && !std::isnan(v)) v = v * 9 / 5 + 32;
    set_number(r, kMetricKeys[m], v, decimals_for(m));
  }
  doc["fahrenheit"] = d.fahrenheit;
  doc["hcho_fitted"] = d.hcho_fitted;
  doc["indoor_aqi"] = d.indoor_aqi;
  JsonObject a = doc["advice"].to<JsonObject>();
  a["headline"] = d.advice.headline;
  a["detail"] = d.advice.detail;
  a["outdoor"] = d.advice.outdoor;
  a["alerts"] = d.advice.assessment.active;
  a["ventilate"] = d.advice.assessment.ventilate;
  a["mood"] = (int)d.advice.mood;
  JsonObject o = doc["outdoor"].to<JsonObject>();
  o["ok"] = d.outdoor.ok;
  if (d.outdoor.ok) {
    o["dominant"] = d.outdoor.dominant;
    o["estimated"] = d.outdoor.estimated;
    o["aqi"] = d.outdoor.aqi;
    o["category"] = air::aqi_word(d.outdoor.aqi);
    set_number(o, "pm25", d.outdoor.pm25, 1);
    o["age"] = ago(hooks.outdoor_age_ms());
    o["source"] = d.outdoor.source.empty() ? (settings.purpleair_key.length() ? "PurpleAir" : "AirNow")
                                           : d.outdoor.source.c_str();
  }
  JsonObject lim = doc["limits"].to<JsonObject>();
  using namespace air::limits;
  lim["co2"]["watch"] = kCo2Watch;
  lim["co2"]["act"] = d.targets.co2;
  lim["pm25"]["watch"] = kPm25Watch;
  lim["pm25"]["act"] = d.targets.pm;
  lim["hcho"]["watch"] = kHchoWatch;
  lim["hcho"]["act"] = d.targets.hcho;
  lim["voc"]["watch"] = kVocWatch;
  lim["voc"]["act"] = d.targets.voc;
  lim["nox"]["watch"] = kNoxWatch;
  lim["nox"]["act"] = d.targets.nox;
  lim["humidity"]["low"] = kHumidityLow;
  lim["humidity"]["high"] = kHumidityHigh;
  doc["time_valid"] = d.time_valid;
  if (d.time_valid) {
    char buf[64];
    strftime(buf, sizeof buf, d.clock_24h ? "%A %e %B · %H:%M" : "%A %e %B · %l:%M %p", &d.local_time);
    doc["time"] = buf;
  } else {
    doc["time"] = "Clock not set yet";
  }
  auto current = doc["current_bin"].to<JsonObject>();
  for (int m = 0; m < air::kMetrics; m++) {
    float v = d.history->at((air::Metric)m, 0);
    if (m == (int)air::Metric::Temp && d.fahrenheit) v = v * 1.8f + 32;
    set_number(current, kMetricKeys[m], v, decimals_for(m));
    doc["levels"][kMetricKeys[m]] = (int)d.advice.assessment.level((air::Metric)m);
  }
  if (!d.co2_alerts) doc["levels"]["co2"] = -1;
  if (!d.voc_alerts) doc["levels"]["voc"] = -1;
  doc["history_version"] = d.history ? d.history->version() : 0;
  doc["setup_mode"] = in_setup();
  JsonObject dev = doc["device"].to<JsonObject>();
  dev["ssid"] = WiFi.SSID();
  dev["rssi"] = WiFi.RSSI();
  dev["ip"] = WiFi.localIP().toString();
  dev["static_ip"] = settings.have_static_ip();
  dev["bssid"] = WiFi.BSSIDstr();
  dev["channel"] = WiFi.channel();
  dev["uptime"] = uptime();
  {
    // Why it last started: worth knowing when the history resets or the screen restarts
    const char *why = "unknown";
    switch (esp_reset_reason()) {
      case ESP_RST_POWERON:
        why = "power on";
        break;
      case ESP_RST_SW:
        why = "restart (update or button)";
        break;
      case ESP_RST_PANIC:
        why = "crash";
        break;
      case ESP_RST_INT_WDT:
      case ESP_RST_TASK_WDT:
      case ESP_RST_WDT:
        why = "watchdog (it hung)";
        break;
      case ESP_RST_BROWNOUT:
        why = "power dip (brownout)";
        break;
      case ESP_RST_DEEPSLEEP:
        why = "wake from sleep";
        break;
      default:
        break;
    }
    dev["reset"] = why;
  }
  dev["heap"] = String(ESP.getFreeHeap() / 1024) + " KB";
  dev["version"] = kVersion;
  dev["mqtt"] = mqtt_status();
  dev["build"] = kBuild;
  dev["pending"] = ota_pending();
  dev["sen66"] = hooks.sen66_status ? hooks.sen66_status() : String("unknown");
  dev["sfa40"] = air::sfa_text(d.sfa);
  dev["storage"] = !hooks.storage_ok || hooks.storage_ok();
  dev["page"] = ui::page_name(d.page);
  String out;
  serializeJson(doc, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
  ota_web_served();
}

// The history is 288 points x 9 metrics; sent in pieces rather than built as one string
void handle_archive() {
  if (!require_login(false)) return;
  int interval = server.arg("interval").toInt();
  if (!archive_slots(interval)) {
    server.send(400, "text/plain", "Invalid interval");
    return;
  }
  const uint32_t end = time(nullptr);
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "");
  static String chunk;
  chunk.reserve(3072);
  chunk = String("{\"interval_s\":") + interval + ",\"end\":" + String(end - end % interval) + ",\"rows\":[";
  static bool first;
  first = true;
  read_archive(interval, end, [](const air::Readings &r) {
    chunk += first ? "[" : ",[";
    first = false;
    for (int i = 0; i < air::kMetrics; i++) {
      if (i) chunk += ',';
      float v = r.v[i];
      if (i == (int)air::Metric::Temp && settings.fahrenheit) v = v * 1.8f + 32;
      chunk += std::isfinite(v) ? String(v, decimals_for(i)) : String("null");
    }
    chunk += "]";
    if (chunk.length() > 2800) {
      server.sendContent(chunk);
      chunk = "";
    }
  });
  chunk += "]}";
  server.sendContent(chunk);
  server.sendContent("");
}

void handle_history() {
  if (!require_login(false)) return;
  const ui::ScreenData d = hooks.data();
  const air::History *h = d.history;
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "");
  String s;
  s.reserve(4096);
  s += "{\"interval_s\":300,\"slots\":" + String(air::History::kSlots) +
       ",\"version\":" + String(h ? h->version() : 0) + ",\"metrics\":{";
  const int n = h ? std::min(h->size(), air::History::kSlots) : 0;
  for (int m = 0; m < air::kMetrics; m++) {
    s += (m ? ",\"" : "\"") + String(kMetricKeys[m]) + "\":[";
    for (int age = n - 1; age >= 0; age--) {  // oldest first
      float v = h->at((air::Metric)m, age);
      if (m == (int)air::Metric::Temp && d.fahrenheit && !std::isnan(v)) v = v * 9 / 5 + 32;
      if (std::isnan(v))
        s += "null";
      else
        s += String(v, decimals_for(m));
      if (age) s += ',';
      if (s.length() > 3500) {
        server.sendContent(s);
        s = "";
      }
    }
    s += ']';
  }
  s += "}}";
  server.sendContent(s);
  server.sendContent("");
}

void handle_csv() {
  if (!require_login(true)) return;
  const ui::ScreenData d = hooks.data();
  const air::History *h = d.history;
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Content-Disposition", "attachment; filename=paperair-history.csv");
  server.send(200, "text/csv", "");
  String s = "minutes_ago,co2_ppm,pm1,pm25,pm10,voc_index,nox_index,hcho_ppb,temp_";
  s += d.fahrenheit ? "f" : "c";
  s += ",humidity_pct\n";
  const int n = h ? std::min(h->size(), air::History::kSlots) : 0;
  for (int age = n - 1; age >= 0; age--) {
    s += String(age * 5);
    for (int m = 0; m < air::kMetrics; m++) {
      float v = h->at((air::Metric)m, age);
      if (m == (int)air::Metric::Temp && d.fahrenheit && !std::isnan(v)) v = v * 9 / 5 + 32;
      s += ',';
      if (!std::isnan(v)) s += String(v, 1);
    }
    s += '\n';
    if (s.length() > 3500) {
      server.sendContent(s);
      s = "";
    }
  }
  server.sendContent(s);
  server.sendContent("");
}

void handle_login_page(const char *err = "") {
  String page = FPSTR(kLoginPage);
  page.replace("%ERR%", err);
  server.send(200, "text/html", page);
}

void handle_login_post() {
  if (!password_set() || server.arg("password") == settings.web_password) {
    char buf[33];
    snprintf(buf, sizeof buf, "%08lx%08lx%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random(),
             (unsigned long)esp_random(), (unsigned long)esp_random());
    session = buf;
    server.sendHeader("Set-Cookie", "sid=" + session + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=2592000");
    server.sendHeader("Location", "/");
    server.send(302, "text/plain", "");
  } else {
    delay(500);  // slow down guessing
    handle_login_page("<p class=\"err\">Wrong password.</p>");
  }
}

void handle_settings_page() {
  if (!settings_allowed()) return;
  String page = FPSTR(kSettingsPage);
  const bool hotspot = on_hotspot();
  page.replace("%BACK%", hotspot ? "/settings" : "/");
  page.replace(
      "%SETUP%",
      hotspot ? "<div class=\"card notice\"><b>Setup mode.</b> Enter your Wi-Fi below and save. PaperAir joins the "
                "network, the screen shows when it's connected, and from then on the page is at "
                "<b>http://paperair.local/</b> on that network.</div>"
              : "");
  page.replace("%PROFILE%", String((int)settings.profile));
  page.replace("%FOOTER%", String((int)settings.footer));
  page.replace("%SLEEP_START%", String((int)settings.sleep_start));
  page.replace("%SLEEP_END%", String((int)settings.sleep_end));
  page.replace("%CO2%", String((int)settings.targets.co2));
  page.replace("%PM%", String((int)settings.targets.pm));
  page.replace("%VOC%", String((int)settings.targets.voc));
  page.replace("%NOX%", String((int)settings.targets.nox));
  page.replace("%HCHO%", String((int)settings.targets.hcho));
  page.replace("%TREND0%", String((int)settings.trends[0]));
  page.replace("%TREND1%", String((int)settings.trends[1]));
  page.replace("%TREND2%", String((int)settings.trends[2]));
  page.replace("%SSID%", html_escape(settings.ssid));
  page.replace("%PASS_PH%", settings.wifi_password.length() ? "(unchanged)" : "");
  page.replace("%ROAM_SEL%", settings.roam ? "checked" : "");
  page.replace("%DHCP_SEL%", settings.have_static_ip() ? "" : "checked");
  page.replace("%STATIC_SEL%", settings.have_static_ip() ? "checked" : "");
  page.replace("%IP%", html_escape(settings.static_ip));
  page.replace("%MASK%", html_escape(settings.subnet));
  page.replace("%GW%", html_escape(settings.gateway));
  page.replace("%DNS%", html_escape(settings.dns));
  page.replace("%PA_PH%", settings.purpleair_key.length() ? "(unchanged)" : "");
  page.replace("%PA_IDX%", String(settings.purpleair_index));
  page.replace("%PA_BAK%", String(settings.purpleair_backup));
  page.replace("%AN_PH%", settings.airnow_key.length() ? "(unchanged)" : "");
  page.replace("%AN_ZIP%", html_escape(settings.airnow_zip));
  page.replace("%F_SEL%", settings.fahrenheit ? "checked" : "");
  page.replace("%C_SEL%", settings.fahrenheit ? "" : "checked");
  page.replace("%H12_SEL%", settings.clock_24h ? "" : "checked");
  page.replace("%H24_SEL%", settings.clock_24h ? "checked" : "");
  page.replace("%VOC_SEL%", settings.voc_alerts ? "checked" : "");
  page.replace("%CO2_SEL%", settings.co2_alerts ? "checked" : "");
  page.replace("%PL_BIG%", String(settings.plot_big));
  page.replace("%PL_S1%", String(settings.plot_side[0]));
  page.replace("%PL_S2%", String(settings.plot_side[1]));
  page.replace("%PL_S3%", String(settings.plot_side[2]));
  page.replace("%PL_HRS%", String(settings.plot_hours));
  page.replace("%PL_FIT_SEL%", settings.plot_fit ? "checked" : "");
  page.replace("%T_OFF%", String(settings.temperature_offset_c, 1));
  page.replace("%TZ%", html_escape(settings.time_zone));
  page.replace("%MQ_HOST%", html_escape(settings.mqtt_host));
  page.replace("%MQ_PORT%", String(settings.mqtt_port));
  page.replace("%MQ_USER%", html_escape(settings.mqtt_user));
  page.replace("%MQ_PH%", settings.mqtt_password.length() ? "(unchanged)" : "");
  page.replace("%MQ_STATUS%", html_escape(mqtt_status()));
  page.replace("%WEB_PH%", password_set() ? "(unchanged)" : "none set, the page is open to the network");
  page.replace("%VER%", kVersion);
  page.replace("%BUILD%", kBuild);
  page.replace("%PENDING%", ota_pending() ? "<span class=\"watch\">Not confirmed yet: if it fails before it has run "
                                            "for a while, the previous firmware comes back by itself.</span>"
                                          : "");
  page.replace("%ROLLBACK%",
               ota_can_roll_back()
                   ? "<button type=\"button\" class=\"btn\" onclick=\"if(confirm('Restart into the previous "
                     "firmware?'))fetch('/api/rollback',{method:'POST'}).then(()=>alert('Restarting into the previous "
                     "firmware. Reload in 20 seconds.'))\">Boot the previous firmware</button>"
                   : "");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html", page);
  if (!hotspot) ota_web_served();
}

void handle_settings_post() {
  if (!settings_allowed()) return;
  bool wifi_changed = false, outdoor_changed = false;
  String ssid = server.arg("ssid");
  ssid.trim();
  if (ssid != settings.ssid) {
    settings.ssid = ssid;
    wifi_changed = true;
  }
  if (server.arg("pass").length()) {
    settings.wifi_password = server.arg("pass");
    wifi_changed = true;
  }
  {
    String ip = server.arg("ip"), mask = server.arg("mask"), gw = server.arg("gw"), dns = server.arg("dns");
    ip.trim();
    mask.trim();
    gw.trim();
    dns.trim();
    IPAddress check;
    if (server.arg("ipmode") != "static" || !check.fromString(ip)) ip = "";  // DHCP, or no usable address
    if (!check.fromString(mask)) mask = "255.255.255.0";
    if (!check.fromString(gw)) gw = "";
    if (!check.fromString(dns)) dns = "";
    if (ip != settings.static_ip || mask != settings.subnet || gw != settings.gateway || dns != settings.dns)
      wifi_changed = true;
    settings.static_ip = ip;
    settings.subnet = mask;
    settings.gateway = gw;
    settings.dns = dns;
  }
  settings.roam = server.arg("roam") == "1";
  {
    const String pk = server.arg("pa_key");
    String pa_key = settings.purpleair_key;
    if (pk == " ")
      pa_key = "";
    else if (pk.length()) {
      pa_key = pk;
      pa_key.trim();
    }
    const int pa_idx = server.arg("pa_idx").toInt();
    const int pa_bak = server.arg("pa_bak").toInt();
    const String ak = server.arg("an_key");
    String an_key = settings.airnow_key;
    if (ak == " ")
      an_key = "";
    else if (ak.length()) {
      an_key = ak;
      an_key.trim();
    }
    String an_zip = server.arg("an_zip");
    an_zip.trim();
    if (pa_key != settings.purpleair_key || pa_idx != settings.purpleair_index || pa_bak != settings.purpleair_backup ||
        an_key != settings.airnow_key || an_zip != settings.airnow_zip) {
      outdoor_changed = true;
    }
    settings.purpleair_key = pa_key;
    settings.purpleair_index = pa_idx;
    settings.purpleair_backup = pa_bak;
    settings.airnow_key = an_key;
    settings.airnow_zip = an_zip;
  }
  if (server.hasArg("profile")) {
    auto bounded = [](const char *key, int lo, int hi, int fallback) {
      if (!server.hasArg(key)) return fallback;
      int v = server.arg(key).toInt();
      return v >= lo && v <= hi ? v : fallback;
    };
    settings.profile = bounded("profile", 0, 5, settings.profile);
    settings.footer = bounded("footer", 0, 2, settings.footer);
    settings.sleep_start = bounded("sleep_start", 0, 23, settings.sleep_start);
    settings.sleep_end = bounded("sleep_end", 0, 23, settings.sleep_end);
    settings.targets.co2 = bounded("co2", 801, 1499, settings.targets.co2);
    settings.targets.pm = bounded("pm", 10, 35, settings.targets.pm);
    settings.targets.voc = bounded("voc", 151, 500, settings.targets.voc);
    settings.targets.nox = bounded("nox", 21, 500, settings.targets.nox);
    settings.targets.hcho = bounded("hcho", 41, 200, settings.targets.hcho);
    settings.trends[0] = bounded("trend0", 0, 6, settings.trends[0]);
    settings.trends[1] = bounded("trend1", 0, 6, settings.trends[1]);
    settings.trends[2] = bounded("trend2", 0, 6, settings.trends[2]);
    if (settings.sleep_start == settings.sleep_end) {
      settings.sleep_start = 22;
      settings.sleep_end = 7;
    }
  }
  settings.fahrenheit = server.arg("units") != "c";
  settings.clock_24h = server.arg("clock") == "24";
  settings.voc_alerts = server.arg("voc_al") == "1";
  settings.co2_alerts = server.arg("co2_al") == "1";
  if (server.hasArg("pl_big")) {
    auto metric = [](const String &v, int fallback) {
      const int n = v.toInt();
      return v.length() && n >= 0 && n <= 6 ? n : fallback;
    };
    settings.plot_big = metric(server.arg("pl_big"), -1);
    settings.plot_side[0] = metric(server.arg("pl_s1"), 2);
    settings.plot_side[1] = metric(server.arg("pl_s2"), 4);
    settings.plot_side[2] = metric(server.arg("pl_s3"), 5);
    const int hours = server.arg("pl_hrs").toInt();
    settings.plot_hours = hours == 6 || hours == 12 ? hours : 24;
    settings.plot_fit = server.arg("pl_fit") == "1";
  }
  settings.temperature_offset_c = server.arg("t_off").toFloat();
  String tz = server.arg("tz");
  tz.trim();
  if (tz.length()) settings.time_zone = tz;
  {
    String host = server.arg("mq_host"), user = server.arg("mq_user");
    host.trim();
    user.trim();
    settings.mqtt_host = host;
    const int port = server.arg("mq_port").toInt();
    settings.mqtt_port = port > 0 && port < 65536 ? port : 1883;
    settings.mqtt_user = user;
    const String mp = server.arg("mq_pass");
    if (mp == " ")
      settings.mqtt_password = "";
    else if (mp.length())
      settings.mqtt_password = mp;
  }
  const String pw = server.arg("web_pw");
  if (pw == " ") {
    settings.web_password = "";
  } else if (pw.length()) {
    settings.web_password = pw;
    session = "";  // sign everyone out
  }
  if (hooks.settings_changed) hooks.settings_changed(wifi_changed && settings.have_wifi(), outdoor_changed);

  String page = FPSTR(kSavedPage);
  const bool hotspot = on_hotspot();
  if (wifi_changed && settings.have_wifi()) {
    page.replace(
        "%MSG%",
        "<p>Joining <b>" + html_escape(settings.ssid) +
            "</b>. Watch the screen: the Wi-Fi mark appears when it's connected, "
            "and then the page is at <b>http://paperair.local/</b> on that network.</p>" +
            (hotspot
                 ? "<p class=\"muted\">The setup hotspot stays open for a minute in case the password was wrong.</p>"
                 : ""));
    page.replace("%REFRESH%", "");
    page.replace("%NEXT%", hotspot ? "/settings" : "/");
  } else {
    page.replace("%MSG%", "<p>Settings saved.</p>");
    page.replace("%REFRESH%", hotspot ? "" : "<meta http-equiv=\"refresh\" content=\"2;url=/\">");
    page.replace("%NEXT%", hotspot ? "/settings" : "/");
  }
  server.send(200, "text/html", page);
}

void handle_scan() {
  if (!settings_allowed()) return;
  if (!(WiFi.getMode() & WIFI_MODE_STA)) WiFi.mode(WIFI_AP_STA);
  const unsigned long t0 = millis();
  while (WiFi.scanComplete() == WIFI_SCAN_RUNNING && millis() - t0 < 4000) delay(20);
  WiFi.scanDelete();
  const int n = WiFi.scanNetworks();
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < n; i++) {
    if (!WiFi.SSID(i).length()) continue;
    bool dup = false;
    for (JsonObject o : arr)
      if (o["ssid"] == WiFi.SSID(i)) {  // keep the strongest of each name
        dup = true;
        if (WiFi.RSSI(i) > o["rssi"].as<int>()) o["rssi"] = WiFi.RSSI(i);
      }
    if (dup) continue;
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = WiFi.SSID(i);
    o["rssi"] = WiFi.RSSI(i);
    o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

}  // namespace

void web_begin(const WebHooks &h) {
  hooks = h;
  const char *headers[] = {"Cookie", "Authorization"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, [] {
    if (on_hotspot()) {  // a phone on the setup hotspot wants the settings page
      server.sendHeader("Location", "/settings");
      server.send(302, "text/plain", "");
      return;
    }
    if (!require_login(true)) return;
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html", reinterpret_cast<const char *>(kPage), sizeof kPage);
  });
  server.on("/login", HTTP_GET, [] { handle_login_page(); });
  server.on("/login", HTTP_POST, handle_login_post);
  server.on("/logout", HTTP_GET, [] {
    session = "";
    server.sendHeader("Set-Cookie", "sid=; Path=/; Max-Age=0");
    server.sendHeader("Location", "/login");
    server.send(302, "text/plain", "");
  });
  server.on("/settings", HTTP_GET, handle_settings_page);
  server.on("/settings", HTTP_POST, handle_settings_post);
  server.on("/api/scan", HTTP_GET, handle_scan);
  server.on("/api/now", HTTP_GET, handle_now);
  server.on("/api/archive", HTTP_GET, handle_archive);
  server.on("/api/check", HTTP_POST, [] {
    if (!settings_allowed()) return;
    if (server.arg("service") == "mqtt") {
      mqtt_probe();
    } else
      outdoor_probe();
    server.send(202, "text/plain", "Checking saved settings");
  });
  server.on("/api/check", HTTP_GET, [] {
    if (!settings_allowed()) return;
    server.send(200, "text/plain", server.arg("service") == "mqtt" ? mqtt_probe_status() : outdoor_probe_status());
  });
  server.on("/api/history", HTTP_GET, handle_history);
  server.on("/history.csv", HTTP_GET, handle_csv);
  server.on("/api/refresh", HTTP_POST, [] {
    if (!require_login(false)) return;
    hooks.refresh();
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/page", HTTP_POST, [] {
    if (!require_login(false)) return;
    hooks.toggle_page();
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/setup", HTTP_POST, [] {
    if (!require_login(false)) return;
    if (hooks.enter_setup) hooks.enter_setup();
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/rollback", HTTP_POST, [] {
    if (!require_login(false)) return;
    if (!ota_can_roll_back()) {
      server.send(409, "application/json", "{\"error\":\"no previous firmware\"}");
      return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
    ota_roll_back();
  });
  // A firmware.bin from the browser. The upload handler runs chunk by chunk, then the first
  server.on(
      "/update", HTTP_POST,
      [] {
        if (!upload_ok) {
          server.send(401, "application/json", "{\"error\":\"sign in\"}");
          return;
        }
        if (Update.hasError()) {
          server.send(500, "application/json", "{\"error\":\"" + String(Update.errorString()) + "\"}");
          return;
        }
        server.send(200, "application/json", "{\"ok\":true}");
        if (hooks.before_restart) hooks.before_restart();
        delay(300);
        ESP.restart();
      },
      [] {
        HTTPUpload &up = server.upload();
        if (up.status == UPLOAD_FILE_START) {
          upload_ok = signed_in();
          if (!upload_ok) return;
          Serial.printf("Update: receiving %s\n", up.filename.c_str());
          if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
        } else if (up.status == UPLOAD_FILE_WRITE) {
          esp_task_wdt_reset();
          if (upload_ok && !Update.hasError()) Update.write(up.buf, up.currentSize);
        } else if (up.status == UPLOAD_FILE_END) {
          if (upload_ok && Update.end(true))
            Serial.printf("Update: %u bytes written, restarting\n", up.totalSize);
          else if (upload_ok)
            Update.printError(Serial);
        } else if (up.status == UPLOAD_FILE_ABORTED) {
          Update.abort();
        }
      });
  server.on("/api/format", HTTP_POST, [] {
    if (!require_login(false)) return;
    if (!hooks.repair_storage || hooks.storage_ok()) {
      server.send(409, "application/json", "{\"error\":\"storage is working\"}");
      return;
    }
    esp_task_wdt_reset();
    if (hooks.repair_storage())
      server.send(200, "application/json", "{\"ok\":true}");
    else
      server.send(500, "application/json", "{\"error\":\"could not format\"}");
  });
  server.on("/api/restart", HTTP_POST, [] {
    if (!require_login(false)) return;
    server.send(200, "application/json", "{\"ok\":true}");
    if (hooks.before_restart) hooks.before_restart();
    delay(200);
    ESP.restart();
  });
  server.onNotFound([] {
    if (on_hotspot()) {  // captive portal: every address a phone probes on the hotspot leads to the settings page
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/settings");
      server.send(302, "text/plain", "");
      return;
    }
    server.send(404, "text/plain", "Not found");
  });
  server.begin();
  if (!password_set()) Serial.println("Web: no password set, the page is open to the network (set one on /settings)");
}

void web_loop() {
  static bool mdns = false;
  if (WiFi.status() == WL_CONNECTED) {
    if (!mdns) {
      mdns = MDNS.begin("paperair");
      if (mdns) {
        MDNS.addService("http", "tcp", 80);
        Serial.println("Web: http://paperair.local/");
      }
    }
    if (mdns) ota_begin(settings.web_password, hooks.before_restart);
  }
  server.handleClient();
}
