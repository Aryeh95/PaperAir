#include "settings.h"

#include <Preferences.h>

#include "config.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif
#ifndef PURPLEAIR_API_KEY
#define PURPLEAIR_API_KEY ""
#define PURPLEAIR_SENSOR_INDEX 0
#define PURPLEAIR_BACKUP_SENSOR_INDEX 0
#endif
#ifndef AIRNOW_API_KEY
#define AIRNOW_API_KEY ""
#define AIRNOW_ZIP_CODE ""
#endif
#ifndef WEB_PASSWORD
#define WEB_PASSWORD ""
#endif
#ifndef MQTT_HOST
#define MQTT_HOST ""
#define MQTT_PORT 1883
#define MQTT_USER ""
#define MQTT_PASSWORD ""
#endif

Settings settings;

namespace {
constexpr const char *kNamespace = "paperair-cfg";
}

void settings_load() {
  Preferences p;
  p.begin(kNamespace, true);
  settings.ssid = p.getString("ssid", WIFI_SSID);
  settings.wifi_password = p.getString("pass", WIFI_PASSWORD);
  settings.static_ip = p.getString("ip", "");
  settings.subnet = p.getString("mask", "255.255.255.0");
  settings.gateway = p.getString("gw", "");
  settings.dns = p.getString("dns", "");
  settings.roam = p.getBool("roam", true);
  settings.purpleair_key = p.getString("pa_key", PURPLEAIR_API_KEY);
  settings.purpleair_index = p.getInt("pa_idx", PURPLEAIR_SENSOR_INDEX);
  settings.purpleair_backup = p.getInt("pa_bak", PURPLEAIR_BACKUP_SENSOR_INDEX);
  settings.airnow_key = p.getString("an_key", AIRNOW_API_KEY);
  settings.airnow_zip = p.getString("an_zip", AIRNOW_ZIP_CODE);
  settings.web_password = p.getString("web_pw", WEB_PASSWORD);
  settings.temperature_offset_c = p.getFloat("t_off", config::kTemperatureOffsetC);
  settings.fahrenheit = p.getBool("fahr", config::kFahrenheit);
  settings.clock_24h = p.getBool("clk24", config::kClock24h);
  settings.voc_alerts = p.getBool("voc_al", true);
  settings.co2_alerts = p.getBool("co2_al", true);
  settings.plot_big = p.getInt("pl_big", -1);
  settings.plot_side[0] = p.getInt("pl_s1", 2);
  settings.plot_side[1] = p.getInt("pl_s2", 4);
  settings.plot_side[2] = p.getInt("pl_s3", 5);
  settings.plot_hours = p.getInt("pl_hrs", 24);
  settings.plot_fit = p.getBool("pl_fit", false);
  settings.time_zone = p.getString("tz", config::kTimeZone);
  settings.mqtt_host = p.getString("mq_host", MQTT_HOST);
  settings.mqtt_port = p.getInt("mq_port", MQTT_PORT);
  settings.mqtt_user = p.getString("mq_user", MQTT_USER);
  settings.mqtt_password = p.getString("mq_pass", MQTT_PASSWORD);
  settings.sleep_start = p.getInt("sleep_start", settings.sleep_start);
  settings.sleep_end = p.getInt("sleep_end", settings.sleep_end);
  settings.footer = p.getInt("footer", settings.footer);
  settings.profile = p.getInt("profile", settings.profile);
  settings.trends[0] = p.getInt("trends0", settings.trends[0]);
  settings.trends[1] = p.getInt("trends1", settings.trends[1]);
  settings.trends[2] = p.getInt("trends2", settings.trends[2]);
  settings.targets.co2 = p.getFloat("limit_co2", settings.targets.co2);
  settings.targets.pm = p.getFloat("limit_pm", settings.targets.pm);
  settings.targets.voc = p.getFloat("limit_voc", settings.targets.voc);
  settings.targets.nox = p.getFloat("limit_nox", settings.targets.nox);
  settings.targets.hcho = p.getFloat("limit_hcho", settings.targets.hcho);
  p.end();
}

void settings_save() {
  Preferences p;
  p.begin(kNamespace, false);
  p.putString("ssid", settings.ssid);
  p.putString("pass", settings.wifi_password);
  p.putString("ip", settings.static_ip);
  p.putString("mask", settings.subnet);
  p.putString("gw", settings.gateway);
  p.putString("dns", settings.dns);
  p.putBool("roam", settings.roam);
  p.putString("pa_key", settings.purpleair_key);
  p.putInt("pa_idx", settings.purpleair_index);
  p.putInt("pa_bak", settings.purpleair_backup);
  p.putString("an_key", settings.airnow_key);
  p.putString("an_zip", settings.airnow_zip);
  p.putString("web_pw", settings.web_password);
  p.putFloat("t_off", settings.temperature_offset_c);
  p.putBool("fahr", settings.fahrenheit);
  p.putBool("clk24", settings.clock_24h);
  p.putBool("voc_al", settings.voc_alerts);
  p.putBool("co2_al", settings.co2_alerts);
  p.putInt("pl_big", settings.plot_big);
  p.putInt("pl_s1", settings.plot_side[0]);
  p.putInt("pl_s2", settings.plot_side[1]);
  p.putInt("pl_s3", settings.plot_side[2]);
  p.putInt("pl_hrs", settings.plot_hours);
  p.putBool("pl_fit", settings.plot_fit);
  p.putString("tz", settings.time_zone);
  p.putString("mq_host", settings.mqtt_host);
  p.putInt("mq_port", settings.mqtt_port);
  p.putString("mq_user", settings.mqtt_user);
  p.putString("mq_pass", settings.mqtt_password);
  p.putInt("sleep_start", settings.sleep_start);
  p.putInt("sleep_end", settings.sleep_end);
  p.putInt("footer", settings.footer);
  p.putInt("profile", settings.profile);
  p.putInt("trends0", settings.trends[0]);
  p.putInt("trends1", settings.trends[1]);
  p.putInt("trends2", settings.trends[2]);
  p.putFloat("limit_co2", settings.targets.co2);
  p.putFloat("limit_pm", settings.targets.pm);
  p.putFloat("limit_voc", settings.targets.voc);
  p.putFloat("limit_nox", settings.targets.nox);
  p.putFloat("limit_hcho", settings.targets.hcho);
  p.end();
}
