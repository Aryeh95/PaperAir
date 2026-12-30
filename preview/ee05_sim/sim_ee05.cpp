// EE05 4.26" desktop simulator runner: draws PaperAir's exact 800x480 UI (lib/ui/src/screen.cpp)
// into an 8-bit M5Canvas, applies src/epd_ee05.cpp's 9-tone calibrated LUT, and writes
// 800x480 4-level .idx buffers for sim_ee05.py's measured_426.json optical panel model.
#define BOARD_XIAO_EE05 1
#include <M5GFX.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

#include "advice.h"
#include "aqi.h"
#include "readings.h"
#include "screen.h"

using air::Metric;

namespace {

struct Day {
  float co2_now = 1180, pm25_now = 6.2f, hcho_now = 22, voc_now = 118, temp_now = 21.8f, rh_now = 44;
  bool cooking = false;
};

air::Readings sample(const Day &day, float hours_ago) {
  air::Readings r;
  const float t = 24 - hours_ago;
  const float night = std::exp(-std::pow((t - 8) / 4.5f, 2));
  const float build = std::clamp((t - 18.5f) / 5.5f, 0.0f, 1.0f);
  const float wobble = std::sin(t * 2.3f) * 0.5f + std::sin(t * 5.1f) * 0.5f;
  r[Metric::CO2] = 560 + 480 * night + (day.co2_now - 560) * build * build + 15 * wobble;
  float pm = 4 + 2 * night + 0.6f * wobble;
  pm += (day.pm25_now - 4) * (day.cooking ? std::exp(-std::pow(hours_ago / 0.8f, 2)) : build);
  r[Metric::PM25] = std::max(0.5f, pm);
  r[Metric::PM1] = r[Metric::PM25] * 0.8f;
  r[Metric::PM10] = r[Metric::PM25] * 1.3f;
  r[Metric::VOC] = 100 + (day.voc_now - 100) * build + 10 * wobble;
  r[Metric::NOx] = 1;
  r[Metric::HCHO] = 14 + (day.hcho_now - 14) * build + 2 * wobble;
  r[Metric::Temp] = day.temp_now - 1.5f * night + 0.2f * wobble;
  r[Metric::Humidity] = day.rh_now + 3 * night + wobble;
  return r;
}

void fill_history(air::History &h, const Day &day) {
  for (int age = air::History::kSlots - 1; age >= 0; age--) h.push_for_preview(sample(day, age / 12.0f));
}

// Exact same 5-level solid custom-LUT quantization as src/epd_ee05.cpp
// Levels (matching measured_426_custom.json): 0=K (22.6), 1=DG (43.3), 4=MG (64.6), 2=LG (77.8), 3=W (100.0)
struct Lut {
  uint8_t even_lvl, odd_lvl;
} g_lut[256];

void init_lut() {
  for (int v = 0; v < 256; v++) {
    if (v <= 55) {
      g_lut[v] = {0, 0};  // K  (L*=22.6)
    } else if (v <= 125) {
      g_lut[v] = {1, 1};  // DG (L*=43.3)
    } else if (v <= 180) {
      g_lut[v] = {4, 4};  // MG (L*=64.6)
    } else if (v <= 236) {
      g_lut[v] = {2, 2};  // LG (L*=77.8)
    } else {
      g_lut[v] = {3, 3};  // W  (L*=100.0)
    }
  }
}

void save_idx(M5Canvas &c, const char *out_dir, const char *name) {
  const int w = c.width(), h = c.height();
  const size_t stride = c.bufferLength() / static_cast<size_t>(h);
  const auto *buf = static_cast<const uint8_t *>(c.getBuffer());
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.idx", out_dir, name);
  FILE *f = fopen(path, "wb");
  if (!f) {
    fprintf(stderr, "cannot write %s\n", path);
    return;
  }
  for (int y = 0; y < h; y++) {
    const uint8_t *row = buf + static_cast<size_t>(y) * stride;
    for (int x = 0; x < w; x++) {
      const Lut &e = g_lut[row[x]];
      const uint8_t lvl = ((x ^ y) & 1) ? e.odd_lvl : e.even_lvl;
      fputc(lvl, f);
    }
  }
  fclose(f);
  printf("wrote %s (%dx%d)\n", path, w, h);
}

void render(M5Canvas &c, const char *out_dir, const char *name, const Day &day, const air::Outdoor &out,
            std::function<void(ui::ScreenData &, air::Readings &)> tweak = nullptr, bool hcho = true) {
  static air::History h;
  h = air::History();
  fill_history(h, day);
  ui::ScreenData d;
  d.now = sample(day, 0);
  if (!hcho) d.now[Metric::HCHO] = NAN;
  d.hcho_fitted = hcho;
  if (hcho) d.sfa = air::SfaStatus::Ready;
  d.history = &h;
  d.outdoor = out;
  d.time_valid = true;
  d.local_time.tm_year = 2026 - 1900;
  d.local_time.tm_mon = 9;
  d.local_time.tm_mday = 18;
  d.local_time.tm_hour = 14;
  d.local_time.tm_min = 32;
  d.local_time.tm_isdst = -1;
  std::mktime(&d.local_time);
  bool sensor_ok = true;
  if (tweak) tweak(d, d.now);
  if (std::isnan(d.now[Metric::CO2]) && std::isnan(d.now[Metric::PM25])) sensor_ok = false;
  d.indoor_aqi = std::isnan(d.now[Metric::PM25]) ? -1 : air::aqi_from_pm25(d.now[Metric::PM25]);
  d.advice =
      air::advise(d.now, *d.history, d.outdoor, sensor_ok, sensor_ok, d.voc_alerts, d.co2_alerts, nullptr, d.targets);
  d.night = air::overnight(*d.history, 14 * 60 + 32, 22, 7, d.targets.co2);
  if (!strcmp(name, "setup")) {
    d.advice = {};
    if (std::isfinite(d.now[air::Metric::CO2])) d.advice.mood = air::Mood::Fine;
    d.advice.headline = "Can't reach the Wi-Fi.";
    d.advice.detail =
        "Still trying MyLongNetworkName0123456789123456. To change it, join PaperAir-Setup (password paperair).";
    d.advice.outdoor = "A setup page opens. If it doesn't, go to http://192.168.4.1/";
  }
  if (d.fault) d.advice = air::advise({}, h, {}, true, false);
  ui::draw(c, d);
  save_idx(c, out_dir, name);
}

}  // namespace

int main(int argc, char **argv) {
  const char *out_dir = (argc > 1) ? argv[1] : ".";
  init_lut();
  M5Canvas c;
  c.setColorDepth(lgfx::color_depth_t::grayscale_8bit);
  if (!c.createSprite(ui::kWidth, ui::kHeight)) {
    fprintf(stderr, "failed to create sprite\n");
    return 1;
  }
  air::Outdoor clean{true, 26, 6.1f};
  air::Outdoor smoky{true, 168, 88};
  for (auto status : {air::SfaStatus::Warming, air::SfaStatus::Range, air::SfaStatus::Offline}) {
    auto pending = [=](auto &d, auto &r) {
      d.sfa = status;
      r[Metric::HCHO] = NAN;
    };
    render(c, out_dir,
           status == air::SfaStatus::Warming ? "warming"
           : status == air::SfaStatus::Range ? "range"
                                             : "sfa_offline",
           Day{.co2_now = 640}, clean, pending);
  }
  render(c, out_dir, "warming_side", Day{}, clean, [](auto &d, auto &r) {
    d.sfa = air::SfaStatus::Warming;
    d.side[0] = Metric::HCHO;
    r[Metric::HCHO] = NAN;
  });
  render(c, out_dir, "warming_big", Day{}, clean, [](auto &d, auto &r) {
    d.sfa = air::SfaStatus::Warming;
    d.big = Metric::HCHO;
    r[Metric::HCHO] = NAN;
  });
  render(c, out_dir, "warming_trend", Day{}, clean, [](auto &d, auto &r) {
    d.sfa = air::SfaStatus::Warming;
    d.page = ui::Page::Trends;
    r[Metric::HCHO] = NAN;
  });
  render(c, out_dir, "no_sfa", Day{}, clean, nullptr, false);
  render(c, out_dir, "empty_morning", Day{}, clean, [](auto &d, auto &) {
    d.page = ui::Page::Morning;
    d.time_valid = false;
  });
  render(c, out_dir, "empty_compare", Day{}, air::Outdoor{}, [](auto &d, auto &) { d.page = ui::Page::Compare; });
  render(c, out_dir, "comfort_hidden", Day{.co2_now = 720}, clean, [](auto &d, auto &) {
    d.footer = 2;
    d.clock_24h = true;
    d.span_hours = 12;
  });
  render(c, out_dir, "celsius", Day{.co2_now = 920}, clean, [](auto &d, auto &) {
    d.fahrenheit = false;
    d.targets.co2 = 900;
  });
  render(c, out_dir, "long_reading", Day{.co2_now = 12500}, clean);
  render(c, out_dir, "setup", Day{}, air::Outdoor{}, [](auto &d, auto &) { d.wifi_ok = false; });
  render(c, out_dir, "falling", Day{}, clean, [](auto &d, auto &r) {
    static air::History recent;
    for (int i = 0; i < 48; i++) {
      r[Metric::CO2] = i < 40 ? 1450 : 1450 - (i - 40) * 95;
      recent.push_for_preview(i == 28 ? air::Readings{} : r);
    }
    d.history = &recent;
    d.span_hours = 6;
  });
  render(c, out_dir, "multiple", Day{.co2_now = 1400, .pm25_now = 28, .hcho_now = 150, .voc_now = 390}, smoky,
         [](auto &d, auto &r) {
           r[Metric::NOx] = 75;
           d.footer = 1;
         });
  render(c, out_dir, "morning", Day{}, clean, [](auto &d, auto &) {
    d.page = ui::Page::Morning;
    d.previous_night = 950;
  });
  render(c, out_dir, "compare", Day{}, air::Outdoor{true, 168, 88, "AirNow", "OZONE", true}, [](auto &d, auto &) {
    d.page = ui::Page::Compare;
    d.outdoor_minutes = 7;
  });
  render(c, out_dir, "urgent", Day{.co2_now = 1850, .pm25_now = 42, .voc_now = 310}, smoky);
  render(c, out_dir, "offline", Day{}, air::Outdoor{}, [](auto &d, auto &) {
    d.wifi_ok = false;
    d.footer = 1;
  });
  render(c, out_dir, "fault", Day{}, clean, [](auto &d, auto &r) {
    d.fault = true;
    r = {};
  });
  render(c, out_dir, "custom_trends", Day{}, clean, [](auto &d, auto &) {
    d.page = ui::Page::Trends;
    d.trends[0] = Metric::VOC;
    d.trends[1] = Metric::NOx;
    d.trends[2] = Metric::PM10;
  });
  render(c, out_dir, "co2", Day{}, clean);
  render(c, out_dir, "fresh", Day{.co2_now = 640, .pm25_now = 3.4f, .hcho_now = 16, .voc_now = 96}, clean);
  render(c, out_dir, "particles", Day{.co2_now = 720, .pm25_now = 24, .voc_now = 160, .cooking = true}, clean);
  render(c, out_dir, "smoke_outside", Day{.co2_now = 690, .pm25_now = 7}, smoky);
  render(c, out_dir, "starting", Day{}, clean, [](ui::ScreenData &d, air::Readings &r) {
    r = air::Readings();
    static air::History empty;
    d.history = &empty;
    d.indoor_aqi = -1;
  });
  render(c, out_dir, "trends", Day{}, clean, [](ui::ScreenData &d, air::Readings &) { d.page = ui::Page::Trends; });
  render(c, out_dir, "custom", Day{.co2_now = 880, .pm25_now = 11, .voc_now = 170, .cooking = true}, clean,
         [](ui::ScreenData &d, air::Readings &) {
           d.big = Metric::PM25;
           d.side[0] = Metric::CO2;
           d.side[1] = Metric::HCHO;
           d.side[2] = Metric::VOC;
           d.span_hours = 6;
           d.fit_scale = true;
         });
  return 0;
}
