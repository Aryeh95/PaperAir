#pragma once
// What the screen tells you to do, in plain words.
//
// Limits (all in one place so they're easy to change):
//   CO2         800 ppm starting to build, 1000 open a window, 1500 urgent (German Federal
//               Environment Agency guidance: under 1000 ppm is fine, above 2000 is unacceptable)
//   PM2.5       9 ug/m3 above usual (top of the EPA "good" range), 15 act (WHO 2021 24-hour
//               guideline), 35.5 urgent (EPA "unhealthy for sensitive groups")
//   HCHO        40 ppb watch (Health Canada long-term limit, 50 ug/m3), 80 act (WHO, 0.1 mg/m3)
//   VOC index   150 watch, 250 act (Sensirion's index: 100 is the room's normal level)
//   NOx index   20 watch, 50 act (1 is normal; a gas stove pushes it up)
#include <cmath>
#include <cstdio>
#include <string>

#include "aqi.h"
#include "readings.h"

namespace air {

namespace limits {
constexpr float kCo2Watch = 800, kCo2Act = 1000, kCo2Urgent = 1500;
constexpr float kPm25Watch = 9, kPm25Act = 15, kPm25Urgent = 35.5f;
constexpr float kHchoWatch = 40, kHchoAct = 80;
constexpr float kVocWatch = 150, kVocAct = 250;
constexpr float kNoxWatch = 20, kNoxAct = 50;
constexpr float kHumidityLow = 30, kHumidityHigh = 60;
constexpr float kOutdoorClean = 15;     // ug/m3 PM2.5 outside: airing out is fine
constexpr float kOutdoorSmoky = 35.5f;  // keep windows shut
// Hysteresis deadbands (drop below limit by this much before clearing an active alert)
constexpr float kCo2UrgentHyst = 50, kCo2ActHyst = 40, kCo2WatchHyst = 30;
constexpr float kPm25UrgentHyst = 2.0f, kPm25ActHyst = 1.5f, kPm25WatchHyst = 1.0f;
constexpr float kHchoActHyst = 5, kHchoWatchHyst = 4;
constexpr float kVocActHyst = 15, kVocWatchHyst = 10;
constexpr float kNoxActHyst = 5, kNoxWatchHyst = 3;
constexpr int kOutdoorSmokeHyst = 10;
// "Falling" wording: the drop over 15-30 minutes that starts it, and the smaller one that keeps it
constexpr float kCo2Falling = 150, kCo2FallingKeep = 100;
constexpr float kPm25Falling = 1, kPm25FallingKeep = 0.5f;
}  // namespace limits

// How the screen should feel
enum class Mood {
  Starting,  // no readings yet
  NoSensor,  // the SEN66 isn't answering
  Fresh,     // nothing to do
  Fine,      // worth knowing, nothing urgent
  Act,       // do something
  Urgent,    // do something now
};

// What the advice is about; the screen features this reading
enum class Topic { None, CO2, Particles, VOC, NOx, HCHO, OutdoorSmoke };

struct Outdoor {
  bool ok = false;  // a recent reading is available
  int aqi = -1;
  float pm25 = NAN;  // NAN when AirNow only has an ozone or PM10 monitor nearby
  std::string source{};
  std::string dominant = "PM2.5";
  bool estimated = false;
};

struct Targets {
  float co2 = limits::kCo2Act, pm = limits::kPm25Act, voc = limits::kVocAct, nox = limits::kNoxAct,
        hcho = limits::kHchoAct;
  float limit(Metric m) const {
    switch (m) {
      case Metric::CO2:
        return co2;
      case Metric::PM25:
        return pm;
      case Metric::VOC:
        return voc;
      case Metric::NOx:
        return nox;
      case Metric::HCHO:
        return hcho;
      default:
        return NAN;
    }
  }
};

struct Assessment {
  enum Level { Normal, Watch, Act, Urgent };
  Level levels[kMetrics]{};
  bool outsideBad = false, clean = false, restricted = false, preferOutside = false, ventilate = false;
  bool co2Falling = false, pmFalling = false;
  Topic primary = Topic::None;
  std::string active;
  Level level(Metric m) const { return levels[(int)m]; }
};

inline Assessment assess(const Readings &r, const Outdoor &o, const Assessment &last, bool voc, bool co2,
                         const Targets &t) {
  using namespace limits;
  using A = Assessment;
  A a;
  auto check = [&](Metric m, float watch, float action, float wh, float ah, bool inclusive, float urgent = INFINITY,
                   float uh = 0) {
    const auto prev = last.level(m);
    auto passed = [&](float v) { return inclusive ? r[m] >= v : r[m] > v; };
    if (prev >= A::Urgent) urgent -= uh;
    auto &l = a.levels[(int)m];
    if (m == Metric::PM25 ? r[m] >= urgent : r[m] > urgent)
      l = A::Urgent;
    else if (passed(action - (prev >= A::Act ? ah : 0)))
      l = A::Act;
    else if (passed(watch - (prev >= A::Watch ? wh : 0)))
      l = A::Watch;
  };
  if (co2) check(Metric::CO2, kCo2Watch, t.co2, kCo2WatchHyst, kCo2ActHyst, false, kCo2Urgent, kCo2UrgentHyst);
  check(Metric::PM25, kPm25Watch, t.pm, kPm25WatchHyst, kPm25ActHyst, false, kPm25Urgent, kPm25UrgentHyst);
  check(Metric::HCHO, kHchoWatch, t.hcho, kHchoWatchHyst, kHchoActHyst, false);
  if (voc) check(Metric::VOC, kVocWatch, t.voc, kVocWatchHyst, kVocActHyst, true);
  check(Metric::NOx, kNoxWatch, t.nox, kNoxWatchHyst, kNoxActHyst, true);
  bool known = o.ok && o.aqi >= 0;
  a.outsideBad = known && o.aqi > (last.outsideBad ? 150 - kOutdoorSmokeHyst : 150);
  a.clean = known && o.aqi <= 50 && (std::isnan(o.pm25) || o.pm25 <= kOutdoorClean);
  a.restricted = known && (o.aqi > 100 || o.pm25 >= kOutdoorSmoky);
  a.preferOutside = known && !a.restricted && o.pm25 < r[Metric::PM25];
  auto add = [&](Metric m, Topic topic, const char *name) {
    if (a.level(m) < A::Act) return;
    if (!a.active.empty()) a.active += ", ";
    a.active += name;
    if (a.primary == Topic::None) a.primary = topic;
  };
  if (a.level(Metric::CO2) == A::Urgent)
    a.primary = Topic::CO2;
  else if (a.level(Metric::PM25) == A::Urgent)
    a.primary = Topic::Particles;
  add(Metric::HCHO, Topic::HCHO, "HCHO");
  add(Metric::PM25, Topic::Particles, "PM2.5");
  add(Metric::VOC, Topic::VOC, "VOC");
  add(Metric::NOx, Topic::NOx, "NOx");
  add(Metric::CO2, Topic::CO2, "CO₂");
  if (a.primary == Topic::None && a.outsideBad) a.primary = Topic::OutdoorSmoke;
  a.ventilate = a.primary == Topic::Particles
                    ? a.preferOutside
                    : a.primary == Topic::CO2 || a.primary == Topic::HCHO || a.primary == Topic::VOC;
  return a;
}
}  // namespace air
