#pragma once
// The two screens, drawn into a 960x540 greyscale canvas:
//   main    one sentence saying what to do, one reading large with its plot, three smaller
//           plots beside it, and the other readings in a line along the bottom
//   trends  24-hour charts (Key B)
// The same code runs on the device and in the desktop simulator.
#include <M5GFX.h>

#include <ctime>
#include <string>

#include "advice.h"
#include "readings.h"
#include "sensirion.h"

namespace ui {

#if defined(BOARD_XIAO_EE05)
constexpr int kWidth = 800;
constexpr int kHeight = 480;
#else
constexpr int kWidth = 960;
constexpr int kHeight = 540;
#endif

enum class Page { Main, Trends, Morning, Compare };
inline const char *page_name(Page p) {
  constexpr const char *names[] = {"main", "trends", "morning", "compare"};
  return names[(int)p];
}

struct ScreenData {
  air::Targets targets;
  air::Night night;
  int night_start = 22, night_end = 7;  // the hours and CO2 limit the night report was made with
  float night_target = air::limits::kCo2Act;
  float previous_night = NAN;
  int sleep_start = 22, sleep_end = 7, footer = 0;
  air::Metric trends[3] = {air::Metric::CO2, air::Metric::PM25, air::Metric::HCHO};
  unsigned outdoor_minutes = 0;
  bool sensor_seen = false, sensor_ok = false, fault = false;
  air::Readings now;  // latest indoor readings (NAN = none)
  const air::History *history = nullptr;
  air::Advice advice;
  air::Outdoor outdoor;
  int indoor_aqi = -1;  // from PM2.5
  air::SfaStatus sfa = air::SfaStatus::Absent;
  bool hcho_fitted = false;  // an SFA40 is connected
  bool fahrenheit = true;
  bool clock_24h = false;
  bool voc_alerts = true;  // false: no "past its limit" mark under VOC
  bool co2_alerts = true;  // false: no "past its limit" mark under CO2
  bool wifi_ok = true;
  bool time_valid = false;
  std::tm local_time{};
  Page page = Page::Main;
  // The main page's plots (settings page). big = Count: automatic, the reading the advice is about.
  air::Metric big = air::Metric::Count;
  air::Metric side[3] = {air::Metric::PM25, air::Metric::VOC, air::Metric::NOx};
  int span_hours = 24;     // how far back the main page's plots go: 6, 12 or 24
  bool fit_scale = false;  // plots scaled to their data, not from zero to past the limit
};

void draw(M5Canvas &canvas, const ScreenData &d);

// Text that changes whenever anything visible changes, so the screen only refreshes when needed.
std::string signature(const ScreenData &d);

}  // namespace ui
