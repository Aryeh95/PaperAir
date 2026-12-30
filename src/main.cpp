// PaperAir: an air quality display for the Seeed EE05 (and the M5Stack PaperDIY, end of life).
//
// Reads the SEN66 (and an SFA40 if there is one) every second, fetches outdoor air every 10
// minutes, and redraws the e-paper screen when something worth showing has changed.
// Buttons: G4 cycles through four screens; G3 does a full refresh.
#include "display_manager.h"
#include "wifi_manager.h"
#include "sensor_manager.h"
#include <LittleFS.h>
#include <esp_task_wdt.h>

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
#include "history_store.h"
#include "readings.h"
#include "screen.h"
#include "settings.h"
#include "mqtt.h"
#include "ota.h"
#include "version.h"
#include "web.h"

using air::Metric;

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

air::History history;
Preferences store;        // the settings namespace (the history used to be kept here too)
bool history_fs = false;  // the file system the history is saved to is mounted

ui::Page page = ui::Page::Main;
unsigned long page_ms = 0;
air::Advice previous_advice;
bool has_previous_advice = false;
bool redraw_now = true, clean_now = true;

ui::ScreenData screen_data() {
  ui::ScreenData d;
  sensor_snapshot(d);
  network_snapshot(d);
  d.history = &history;
  d.targets = settings.targets;
  d.sleep_start = settings.sleep_start;
  d.sleep_end = settings.sleep_end;
  d.footer = settings.footer;
  for (int i = 0; i < 3; i++) d.trends[i] = (Metric)settings.trends[i];
  d.advice = air::advise(d.now, history, d.outdoor, d.sensor_seen, d.sensor_ok, settings.voc_alerts,
                         settings.co2_alerts, has_previous_advice ? &previous_advice : nullptr, d.targets,
                         mqtt_input(1), mqtt_input(0), mqtt_input(2));

  previous_advice = d.advice;
  has_previous_advice = true;
  if (d.sensor_ok && d.fault) air::note_sensor_fault(d.advice, sen66_problem());
  d.voc_alerts = settings.voc_alerts;
  d.co2_alerts = settings.co2_alerts;
  auto metric = [](int n) { return n >= 0 && n < (int)Metric::Temp ? (Metric)n : Metric::Count; };
  d.big = metric(settings.plot_big);
  for (int i = 0; i < 3; i++) d.side[i] = metric(settings.plot_side[i]);
  d.span_hours = settings.plot_hours == 6 || settings.plot_hours == 12 ? settings.plot_hours : 24;
  d.fit_scale = settings.plot_fit;
  const float pm25 = d.now[Metric::PM25];
  d.indoor_aqi = std::isnan(pm25) ? -1 : air::aqi_from_pm25(pm25);

  d.fahrenheit = settings.fahrenheit;
  d.clock_24h = settings.clock_24h;

  const time_t t = time(nullptr);
  d.time_valid = t > 1700000000;  // set by the time server
  if (d.time_valid) localtime_r(&t, &d.local_time);
  d.page = page;
  if (d.time_valid && page == ui::Page::Morning) night_report(d, t);
  return d;
}

ui::ScreenData display_data() {
  auto d = screen_data();
  setup_instructions(d);
  return d;
}

bool elapsed(unsigned long since, unsigned long ms) { return millis() - since >= ms; }
void select_page(ui::Page p) {
  page = p;
  page_ms = millis();
  redraw_now = true;
}
void next_page() { select_page(static_cast<ui::Page>(((int)page + 1) % 4)); }
void check_buttons() {
#if defined(BOARD_XIAO_EE05)
  // Active-LOW buttons on EE05 top edge:
  //   KEY2 (GPIO3, left button)  = Refresh (short press) / toggle Setup AP (hold 3 s)
  //   KEY3 (GPIO8, right button) = Next Page (Main, Trends, Morning, Compare)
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
    if (in_setup())
      leave_setup();
    else
      enter_setup();
  }
  if (ref_short) {
    redraw_now = clean_now = true;
  }
  if (page_short) {
    next_page();
  }
#else
  M5.update();
  static bool held = false;  // G3 held for 3 seconds opens the setup hotspot, or closes it again
  if (M5.BtnB.pressedFor(3000)) {
    if (!held) {
      held = true;
      if (in_setup())
        leave_setup();
      else
        enter_setup();
    }
  } else if (M5.BtnB.isReleased()) {
    held = false;
  }
  if (M5.BtnA.wasPressed()) {
    next_page();
  }
  if (M5.BtnB.wasReleased() && !M5.BtnB.wasReleaseFor(3000)) redraw_now = clean_now = true;
#endif
  if (page != ui::Page::Main && elapsed(page_ms, config::kTrendsTimeoutMs)) {
    page = ui::Page::Main;
    redraw_now = true;
  }
}

void log_readings() {
  static unsigned long log_ms = 0;
  if (!elapsed(log_ms, 60000)) return;
  log_ms = millis();
  auto d = screen_data();
  const auto &r = d.now;
  const auto &outdoor = d.outdoor;
  Serial.printf("CO2 %.0f  PM2.5 %.1f  VOC %.0f  NOx %.0f  HCHO %.0f  %.1f C  %.0f%%  outdoor AQI %d\n", r[Metric::CO2],
                r[Metric::PM25], r[Metric::VOC], r[Metric::NOx], r[Metric::HCHO], r[Metric::Temp], r[Metric::Humidity],
                outdoor.ok ? outdoor.aqi : -1);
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
  history_fs = mount_history();
  if (!history_fs) Serial.println("History: no file system, it won't survive a restart");
  sensors_begin(history_fs);
  settings_load();
  network_begin();
  setenv("TZ", settings.time_zone.c_str(), 1);
  tzset();

  WebHooks hooks;
  hooks.data = screen_data;
  hooks.refresh = [] { redraw_now = clean_now = true; };
  hooks.toggle_page = next_page;
  hooks.outdoor_age_ms = outdoor_age;
  hooks.sen66_status = sen66_status;
  hooks.in_setup = in_setup;
  hooks.enter_setup = [] { enter_setup(); };
  hooks.storage_ok = [] { return history_fs; };
  hooks.repair_storage = [] {
    if (!history_fs) {
      history_fs = repair_history();
      sensors_storage(history_fs);
      Serial.println(history_fs ? "Storage: working again" : "Storage: could not be formatted");
      if (history_fs) keep_history(history, store, history_fs, true);
    }
    return history_fs;
  };
  hooks.before_restart = [] {
    keep_history(history, store, history_fs, true);
    keep_voc_state(true);
  };
  hooks.settings_changed = [](bool wifi_changed, bool outdoor_changed) {
    settings_save();
    setenv("TZ", settings.time_zone.c_str(), 1);
    tzset();
    network_changed(wifi_changed, outdoor_changed);
    ota_set_password(settings.web_password);
    mqtt_reconfigure();
    redraw_now = true;
  };
  web_begin(hooks);

  MqttHooks mq;
  mq.data = screen_data;
  mq.sensor_fault = sen66_problem;
  mq.refresh = hooks.refresh;
  mq.toggle_page = hooks.toggle_page;
  mq.select_page = select_page;
  mq.before_restart = hooks.before_restart;
  mqtt_begin(mq);
}

void loop() {
  esp_task_wdt_reset();
  check_buttons();
  read_sensors(history, redraw_now);
  network_loop(redraw_now);
  keep_history(history, store, history_fs);
  update_screen(display_data, redraw_now, clean_now);
  log_readings();
  web_loop();
  ota_loop();
  mqtt_loop();
  delay(20);
}
