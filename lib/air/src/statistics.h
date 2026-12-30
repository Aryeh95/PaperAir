#pragma once
#include "readings.h"
#include <algorithm>

namespace air {
struct Trend {
  float delta = NAN, noise = 0;
  int minutes = 0;
  int direction() const { return delta > noise ? 1 : delta < -noise ? -1 : 0; }
};

// Endpoints of a contiguous 15–30 minute interval. Never bridge a dropout.
inline Trend trend(const History &h, Metric m) {
  static constexpr float noise[] = {40, 1, 1, 2, 10, 3, 4, 0.3f, 2};
  Trend t;
  if (m >= Metric::Count) return t;
  t.noise = noise[(int)m];
  const float now = h.at(m, 0);
  for (int i = 1; i <= 6 && i < h.size(); i++) {
    float v = h.at(m, i);
    if (!std::isfinite(v)) break;
    if (i >= 3) {
      t.delta = now - v;
      t.minutes = i * 5;
    }
  }
  return t;
}

inline bool sleeping(int hour, int start, int end) {
  return start > end ? hour >= start || hour < end : hour >= start && hour < end;
}

struct Night {
  int samples = 0, over = 0, peak_minute = 0, pm_count = 0;
  float total = 0, peak = 0, pm = 0, low = INFINITY, high = -INFINITY;
  float average() const { return samples ? total / samples : NAN; }
  void add(const Readings &r, int minute, float target) {
    float co2 = r[Metric::CO2], rh = r[Metric::Humidity];
    if (std::isfinite(co2)) {
      samples++;
      total += co2;
      if (co2 > target) over += 5;
      if (co2 > peak) {
        peak = co2;
        peak_minute = minute;
      }
    }
    if (std::isfinite(r[Metric::PM25])) {
      pm_count++;
      pm += r[Metric::PM25];
    }
    if (std::isfinite(rh)) {
      low = std::min(low, rh);
      high = std::max(high, rh);
    }
  }
};

// Whether the 24-hour history still reaches back to the start of the last night
inline bool night_in_history(int minute, int start, int end) {
  return (minute - end * 60 + 1440) % 1440 + ((end - start + 24) % 24) * 60 <= 1440;
}

// Completed 5-minute bins only. Keep the most recently ended night through the next evening.
inline Night overnight(const History &h, int minute, int start, int end, float target) {
  Night report;
  const int since = (minute - end * 60 + 1440) % 1440;
  const int duration = ((end - start + 24) % 24) * 60;
  for (int age = 1; age < h.size() && age <= 288; age++) {
    const int offset = age * 5;
    if (offset <= since || offset > since + duration) continue;
    Readings r;
    for (int i = 0; i < kMetrics; i++) r.v[i] = h.at((Metric)i, age);
    report.add(r, (minute - offset + 1440) % 1440, target);
  }
  return report;
}

inline bool expired(uint32_t now, uint32_t then, uint32_t interval) { return now - then >= interval; }
}  // namespace air
