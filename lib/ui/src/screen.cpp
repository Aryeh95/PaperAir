#include "screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "aqi.h"
#include "fonts/fonts.h"

namespace ui {
namespace {

using air::Metric;
using air::Mood;
using air::Topic;
namespace lim = air::limits;

// Layout: the PaperDIY's 960 x 540, or the EE05's 4.26" 800 x 480 (same fonts, tighter spacing)
#if defined(BOARD_XIAO_EE05)
constexpr int kMargin = 28;
constexpr int kTopY = 32;  // the top line's baseline
constexpr int kHeadY = 78, kHeadStep = 43, kSubStep = 28, kWrapStep = 24;
constexpr int kHeroOff = 68, kNoteOff = 35, kChartOff = 52;  // below the last line of words
constexpr int kBottom = 414, kSideX = 506, kMainW = 440, kRestY = 466;
constexpr int kTrendY[3] = {78, 204, 330};
constexpr int kTrendH = 56;
constexpr int kSideChartOff = 34;
#else
constexpr int kMargin = 40;
constexpr int kTopY = 38;
constexpr int kHeadY = 96, kHeadStep = 48, kSubStep = 36, kWrapStep = 27;
constexpr int kHeroOff = 76, kNoteOff = 30, kChartOff = 52;
constexpr int kBottom = 466, kSideX = 608, kMainW = 520, kRestY = 524;
constexpr int kTrendY[3] = {92, 232, 372};
constexpr int kTrendH = 76;
constexpr int kSideChartOff = 32;
#endif
constexpr int kRight = kWidth - kMargin;

// The panel shows 16 greys: 0 is black, 15 is white
uint32_t grey(int n) {
  const uint8_t v = (uint8_t)(std::clamp(n, 0, 15) * 17);
  return lgfx::color888(v, v, v);
}

void text(M5Canvas &c, const uint8_t *font, const std::string &s, int x, int y, int g,
          textdatum_t datum = textdatum_t::baseline_left) {
  c.loadFont(font);
  c.setTextColor(grey(g));
  c.setTextDatum(datum);
  c.drawString(s.c_str(), x, y);
}

int width(M5Canvas &c, const uint8_t *font, const std::string &s) {
  c.loadFont(font);
  return c.textWidth(s.c_str());
}

std::string upper(std::string s) {
  for (char &ch : s)
    if (ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
  return s;
}

std::string fmt(const char *f, float v) {
  char buf[48];
  snprintf(buf, sizeof(buf), f, v);
  return buf;
}

// Splits text into lines no wider than max_w
std::vector<std::string> wrap(M5Canvas &c, const uint8_t *font, const std::string &s, int max_w) {
  std::vector<std::string> lines;
  std::string line;
  size_t i = 0;
  while (i <= s.size()) {
    size_t j = s.find(' ', i);
    if (j == std::string::npos) j = s.size();
    std::string word = s.substr(i, j - i);
    std::string trial = line.empty() ? word : line + " " + word;
    if (!line.empty() && width(c, font, trial) > max_w) {
      lines.push_back(line);
      line = word;
    } else {
      line = trial;
    }
    i = j + 1;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

std::string clock_text(const ScreenData &d, const std::tm &t) {
  char buf[16];
  if (d.clock_24h) {
    strftime(buf, sizeof(buf), "%H:%M", &t);
  } else {
    int h = t.tm_hour % 12;
    snprintf(buf, sizeof(buf), "%d:%02d %s", h == 0 ? 12 : h, t.tm_min, t.tm_hour < 12 ? "am" : "pm");
  }
  return buf;
}

// ---- Readings: how each one is labelled and formatted -----------------------
struct Item {
  const char *label;
  std::string value, unit;
  bool high;
};

bool hcho_pending(const ScreenData &d) {
  return d.hcho_fitted && d.sfa != air::SfaStatus::Ready && d.sfa != air::SfaStatus::Absent;
}

Item item(const ScreenData &d, Metric m) {
  const float v = d.now[m];
  const bool none = std::isnan(v);
  auto val = [&](const char *f) { return none ? std::string("--") : fmt(f, v); };
  switch (m) {
    case Metric::CO2:
      return {"CO₂", none ? "--" : air::with_commas(v), "ppm", d.co2_alerts && v > d.targets.co2};
    case Metric::PM1:
      return {"PM1", val("%.1f"), "", false};
    case Metric::PM25:
      return {"PM2.5", val("%.1f"), "µg/m³", v > d.targets.pm};
    case Metric::PM10:
      return {"PM10", val("%.1f"), "", v > 45};
    case Metric::VOC:
      return {"VOC", val("%.0f"), "", d.voc_alerts && v >= d.targets.voc};
    case Metric::NOx:
      return {"NOx", val("%.0f"), "", v >= d.targets.nox};
    case Metric::HCHO:
      return {"HCHO", val("%.0f"), "ppb", v > d.targets.hcho};
    default:
      return {"", "", "", false};
  }
}

// ---- How each reading is plotted ---------------------------------------------
struct Plot {
  const char *unit;     // beside the big number
  float lo, hi, limit;  // chart range (it grows to fit the data), and where to act; NAN = no limit
  std::string limit_label;
  const char *note;  // under the big number when there's nothing to act on
};

Plot plot_of(const ScreenData &d, Metric m) {
  switch (m) {
    case Metric::CO2:
      return {"ppm CO₂",
              400,
              1400,
              d.co2_alerts ? d.targets.co2 : NAN,
              d.co2_alerts ? air::with_commas(d.targets.co2) + " ppm" : "",
              d.co2_alerts ? "Indoor carbon dioxide" : "Outdoor air is around 420"};
    case Metric::PM1:
      return {"µg/m³ PM1", 0, 40, NAN, "", "Very fine particles"};
    case Metric::PM25:
      return {"µg/m³ PM2.5", 0, 40, d.targets.pm, fmt("%.0f µg/m³", d.targets.pm), "Fine particles"};
    case Metric::PM10:
      return {"µg/m³ PM10", 0, 60, 45, "45 µg/m³", "Dust and coarse particles"};
    case Metric::VOC:
      return {"VOC index",
              0,
              400,
              d.voc_alerts ? d.targets.voc : NAN,
              d.voc_alerts ? fmt("%.0f", d.targets.voc) : "",
              "100 is normal for this room"};
    case Metric::NOx:
      return {"NOx index", 0, 100, d.targets.nox, fmt("%.0f", d.targets.nox), "Combustion gases"};
    case Metric::HCHO:
      return {"ppb formaldehyde", 0, 120, d.targets.hcho, fmt("%.0f ppb", d.targets.hcho), "Formaldehyde"};
    default:
      return {"", 0, 100, NAN, "", ""};
  }
}

bool plottable(const ScreenData &d, Metric m) { return m < Metric::Temp && (m != Metric::HCHO || d.hcho_fitted); }

// ---- The big plot: the reading the advice is about, or the one chosen in the settings ----
struct Hero {
  Metric metric;
  std::string number, note;
};

Hero hero(const ScreenData &d) {
  const auto &a = d.advice;
  if (a.mood == Mood::Starting || a.mood == Mood::NoSensor) {
    return {plottable(d, d.big) ? d.big : Metric::CO2, "",
            a.mood == Mood::NoSensor ? "Check the sensor cable" : "Starting up"};
  }
  Metric m = Metric::CO2;
  std::string note;
  if (plottable(d, d.big)) {
    m = d.big;
  } else {  // automatic
    switch (a.topic) {
      case Topic::CO2:
        break;
      case Topic::Particles:
        m = Metric::PM25;
        break;
      case Topic::HCHO:
        m = Metric::HCHO;
        break;
      case Topic::VOC:
        m = Metric::VOC;
        break;
      case Topic::NOx:
        m = Metric::NOx;
        break;
      default:
        break;
    }
    if (!plottable(d, m)) m = Metric::CO2;
  }
  if (m == Metric::HCHO && hcho_pending(d)) return {m, "--", std::string("SFA40 ") + air::sfa_text(d.sfa)};
  note = plot_of(d, m).note;
  auto t = air::trend(*d.history, m);
  if (t.direction() && std::isfinite(d.now[m])) {
    note = std::string(t.direction() > 0 ? "Up " : "Down ") +
           fmt(m == Metric::PM25 || m == Metric::PM1 || m == Metric::PM10 ? "%.1f" : "%.0f", std::abs(t.delta));
    if (!item(d, m).unit.empty()) note += " " + item(d, m).unit;
    note += " in " + std::to_string(t.minutes) + " minutes";
  } else if (t.minutes && std::isfinite(d.now[m]))
    note = "Steady over " + std::to_string(t.minutes) + " minutes";
  if (m == Metric::CO2 && a.detail.find(" ppm in ") != std::string::npos && d.co2_alerts)
    note = "Action level " + air::with_commas(d.targets.co2) + " ppm";
  if (a.topic == Topic::OutdoorSmoke) note = "Outdoor AQI is high";
  if (!std::isfinite(d.now[m])) note = "Waiting for a reading";
  return {m, item(d, m).value, note};
}

// ---- 24-hour chart -------------------------------------------------------------
// The smallest range a chart scaled to its data shows, so sensor noise isn't blown up into waves
float min_span(Metric m) {
  switch (m) {
    case Metric::CO2:
      return 150;
    case Metric::PM1:
    case Metric::PM25:
    case Metric::PM10:
      return 4;
    case Metric::VOC:
      return 30;
    case Metric::NOx:
      return 5;
    case Metric::HCHO:
      return 10;
    default:
      return 1;
  }
}

std::string value_text(Metric m, float v) {
  if (m == Metric::CO2) return air::with_commas(v);
  return fmt(m == Metric::PM1 || m == Metric::PM25 || m == Metric::PM10 ? "%.1f" : "%.0f", v);
}

// labels: 0 none, 3 or 5 times along the bottom. hours: how far back it goes. thick: the line, px.
// range: write the period's low and high above the chart (when it's scaled to the data).
void chart(M5Canvas &c, const ScreenData &d, int x, int y, int w, int h, Metric m, float lo, float hi, float limit,
           const std::string &limit_label, int labels, int hours = 24, int thick = 2, bool range = false) {
  const air::History &hist = *d.history;
  const int slots = std::clamp(hours, 1, 24) * 12;  // 5-minute periods
  const int n = std::min(hist.size(), slots);

  // Averaged into steps at least 3 px wide, then lightly smoothed: drawn point by point, the
  // sensor's 5-minute noise made the line look scribbled
  const int per = std::max(1, (int)std::ceil(slots * 3.0f / w));  // 5-minute periods a step
  const int steps = (slots + per - 1) / per;                      // step 0 is the newest
  std::vector<float> avg(steps, NAN), sm(steps, NAN);
  int peak = -1;
  float vmin = INFINITY, vmax = -INFINITY;
  for (int s = 0; s < steps; s++) {
    float sum = 0;
    int cnt = 0;
    for (int age = s * per; age < std::min(n, (s + 1) * per); age++) {
      const float v = hist.at(m, age);
      if (std::isnan(v)) continue;
      sum += v;
      cnt++;
      vmin = std::min(vmin, v);
      if (v > vmax) peak = s;
      vmax = std::max(vmax, v);
    }
    if (cnt && cnt == std::min(per, n - s * per)) avg[s] = sum / cnt;
  }
  for (int s = 0; s < steps; s++) {
    if (std::isnan(avg[s])) continue;
    float sum = 2 * avg[s], wsum = 2;
    for (int nb : {s - 1, s + 1})
      if (nb >= 0 && nb < steps && !std::isnan(avg[nb])) {
        sum += avg[nb];
        wsum += 1;
      }
    sm[s] = sum / wsum;
  }
  const bool any = vmin <= vmax;

  // The scale: from the reading's usual range up to its limit, or fitted to the data
  float top = hi;
  if (any && d.fit_scale) {
    const float span = std::max(vmax - vmin, min_span(m));
    const float mid = (vmax + vmin) / 2;
    lo = std::max(0.0f, mid - span * 0.6f);
    top = lo + span * 1.35f;  // headroom, so the newest point's dot clears the value above the plot
  } else if (any) {
    top = std::max(hi, vmax * 1.1f);
  }
  auto X = [&](int step) { return x + w - 1 - step * per * (w - 1) / (slots - 1); };
  auto Y = [&](float v) { return y + h - (int)std::lround(std::clamp((v - lo) / (top - lo), 0.0f, 1.0f) * h); };

  if (d.time_valid && w >= 440 && any) {
    for (int i = 0; i < w; i += 3) {
      int minute = (d.local_time.tm_hour * 60 + d.local_time.tm_min + 1440 - (w - 1 - i) * hours * 60 / (w - 1)) % 1440;
      if (air::sleeping(minute / 60, d.sleep_start, d.sleep_end))
        for (int j = 0; j < h; j += 4) c.drawPixel(x + i, y + j + (i % 2), grey(10));
    }
  }
  // Limit, dashed, under the data (only when it's in range)
  if (any && limit > lo && limit < top) {
    const int ly = Y(limit);
    for (int xx = x; xx < x + w; xx += 14) c.fillRect(xx, ly - 1, std::min(7, x + w - xx), 2, grey(5));
  }
  if (any && range && w >= 440) {
    text(c, sans_small, "low " + value_text(m, vmin) + " · high " + value_text(m, vmax), x + w, y - 8, 6,
         textdatum_t::baseline_right);
  }

  // The line's height in each pixel column (-1: no reading), joined straight between steps
  std::vector<int> col(w, -1);
  int px = -1, py = 0, ex = -1, ey = -1;
  for (int s = steps - 1; s >= 0; s--) {
    if (std::isnan(sm[s])) {
      px = -1;
      continue;
    }
    const int cx = X(s), cy = Y(sm[s]);
    if (px < 0) col[cx - x] = cy;
    for (int xi = px < 0 ? cx : px; xi <= cx; xi++) col[xi - x] = py + (cy - py) * (xi - px) / std::max(1, cx - px);
    if (px < 0) col[cx - x] = cy;
    px = cx;
    py = cy;
    ex = cx;
    ey = cy;
  }
  // Pale fill, then a hard-edged line of even thickness (no anti-aliasing: on 16 greys that made
  // it come out 1 px here and 2 px there)
  for (int i = 0; i < w; i++)
    if (col[i] >= 0) c.drawFastVLine(x + i, col[i], y + h - col[i], grey(13));
  for (int i = 0; i < w; i++) {
    if (col[i] < 0) continue;
    int a = col[i], b = col[i];
    if (i > 0 && col[i - 1] >= 0) {
      a = std::min(a, col[i - 1]);
      b = std::max(b, col[i - 1]);
    }
    c.drawFastVLine(x + i, a - thick / 2, b - a + thick, grey(0));
  }
  c.fillRect(x, y + h, w, 2, grey(8));
  if (any && limit > lo && limit < top) {
    int ly = Y(limit);
    for (int i = 0; i < w; i++)
      if (col[i] >= 0 && col[i] < ly - 2) c.drawFastVLine(x + i, col[i] + 2, ly - col[i] - 2, grey(9));
    if (!limit_label.empty() && w >= 440) {
      int ty = std::max(y + 12, ly - 6);
      c.fillRect(x, ty - 13, width(c, sans_small, limit_label) + 5, 16, grey(15));
      text(c, sans_small, limit_label, x, ty, 5);
    }
  }
  if (w >= 440 && peak > 0 && std::isfinite(sm[peak])) c.fillCircle(X(peak), Y(sm[peak]), 4, grey(0));
  if (ex >= 0 && ex == x + w - 1 && std::isfinite(d.now[m])) {
    const int r = thick >= 3 ? 8 : 6;
    c.fillSmoothCircle(ex, ey, r + 2, grey(15));
    c.fillSmoothCircle(ex, ey, r, grey(0));
  } else if (!any && w >= 440) {  // the small plots just stay empty
    text(c, sans_body, "The chart fills in over the next few hours.", x + w / 2, y + h / 2, 6,
         textdatum_t::middle_center);
  }
  if (labels < 2) return;
  const int last = labels - 1;
  for (int k = 0; k <= last; k++) {
    const int minutes_ago = slots * 5 * (last - k) / last;
    std::string label;
    if (k == last) {
      label = "now";
    } else if (d.time_valid) {
      std::tm t = d.local_time;
      t.tm_min -= minutes_ago;
      std::mktime(&t);
      label = clock_text(d, t);
    } else {
      label = minutes_ago % 60 ? std::to_string(minutes_ago) + " min ago" : std::to_string(minutes_ago / 60) + " h ago";
    }
    const textdatum_t datum = k == 0      ? textdatum_t::baseline_left
                              : k == last ? textdatum_t::baseline_right
                                          : textdatum_t::baseline_center;
    text(c, sans_small, label, x + w * k / last, y + h + 24, 6, datum);
  }
}

// ---- Top line: date and time, outdoor air ------------------------------------
void top_line(M5Canvas &c, const ScreenData &d) {
  std::string left = "Starting";
  if (d.time_valid) {
    char buf[48];
    strftime(buf, sizeof(buf), "%A %e %B", &d.local_time);
    std::string date = buf;
    date.erase(std::unique(date.begin(), date.end(), [](char a, char b) { return a == ' ' && b == ' '; }), date.end());
    left = date + " · " + clock_text(d, d.local_time);
  }
  text(c, sans_caps, upper(left), kMargin, kTopY, 6);
  std::string right;
  if (!d.wifi_ok) {
    right = "No Wi-Fi";
  } else if (d.outdoor.ok) {
    right = "Outside AQI " + std::to_string(d.outdoor.aqi) + " · " + air::aqi_word(d.outdoor.aqi);
  } else {
    right = "Outside --";
  }
  text(c, sans_caps, upper(right), kRight, kTopY, 6, textdatum_t::baseline_right);
}

// ---- Side plots and the line of everything else ------------------------------------
const Metric kPlotOrder[] = {Metric::CO2,  Metric::PM25, Metric::VOC, Metric::NOx,
                             Metric::HCHO, Metric::PM10, Metric::PM1};

// The three side readings: the ones chosen, with any that can't be shown (the same as the big
// plot, a repeat, or formaldehyde without an SFA40) replaced by the next reading not on screen
void side_metrics(const ScreenData &d, Metric big, Metric out[3]) {
  bool used[air::kMetrics] = {};
  used[(int)big] = true;
  for (int i = 0; i < 3; i++) {
    Metric m = d.side[i];
    if (!plottable(d, m) || used[(int)m]) {
      for (Metric alt : kPlotOrder)
        if (plottable(d, alt) && !used[(int)alt]) {
          m = alt;
          break;
        }
    }
    used[(int)m] = true;
    out[i] = m;
  }
}

void side_plot(M5Canvas &c, const ScreenData &d, Metric m, int x, int y, int w, int h) {
  const Item it = item(d, m);
  const Plot p = plot_of(d, m);
  text(c, sans_caps, upper(it.label), x, y + 18, 6);
  if (std::isfinite(p.limit))
    text(c, sans_small, fmt(" / %.0f", p.limit), x + width(c, sans_caps, upper(it.label)) + 3, y + 18, 6);
  int dir = air::trend(*d.history, m).direction();
  if (dir && std::isfinite(d.now[m])) {
    int ax = x + w - width(c, serif_value, it.value) - 18, ay = y + 12;
    c.fillRect(ax - 1, ay - 7, 3, 15, grey(3));
    c.fillTriangle(ax - 6, ay - dir * 2, ax + 6, ay - dir * 2, ax, ay - dir * 10, grey(3));
  }
  if (m == Metric::HCHO && hcho_pending(d))
    text(c, sans_note, air::sfa_text(d.sfa), x + w, y + 18, 3, textdatum_t::baseline_right);
  else
    text(c, serif_value, it.value, x + w, y + 22, 0, textdatum_t::baseline_right);
  if (it.high) {  // past its limit
    const int vw = width(c, serif_value, it.value);
    c.fillRect(x + w - vw, y + 27, vw, 3, grey(0));
  }
  chart(c, d, x, y + kSideChartOff, w, h - kSideChartOff, m, p.lo, p.hi, p.limit, "", 0, d.span_hours, 2);
}

void draw_main(M5Canvas &c, const ScreenData &d) {
  const auto &a = d.advice;
  top_line(c, d);

  // Headline: what to do, and why. Long reasons move to the smaller line below.
  const int max_w = kRight - kMargin;
  const bool urgent = a.mood == Mood::Urgent, act = a.mood == Mood::Act;
  bool warning = d.fault || a.mood == Mood::NoSensor;
  int y = kHeadY;
  if (urgent)
    c.fillRect(0, y - 40, kWidth, 54, grey(0));
  else if (act)
    c.fillRect(kMargin - 15, y - 32, 5, 34, grey(0));
  if (warning) {
    c.drawTriangle(kMargin, y, kMargin + 14, y - 30, kMargin + 28, y, grey(urgent ? 15 : 0));
    text(c, sans_strong, "!", kMargin + 11, y - 4, urgent ? 15 : 0);
  }
  const auto font = width(c, serif_head, a.headline) > max_w - 36 ? sans_strong : serif_head;
  text(c, font, a.headline, kMargin + (warning ? 36 : 0), y, urgent ? 15 : 0);
  y += kSubStep + (urgent ? 9 : 0);
  auto sub = a.detail + (a.outdoor.empty() ? "" : " " + a.outdoor);
  auto body = wrap(c, sans_body, sub, max_w).size() > 2 ? sans_note : sans_body;
  if (wrap(c, body, sub, max_w).size() > 3) body = sans_small;
  for (auto &line : wrap(c, body, sub, max_w)) {
    text(c, body, line, kMargin, y, 5);
    y += kWrapStep;
  }

  // Left: the big number and its plot. Right: three smaller plots. Bottom: everything else.
  const Hero h = hero(d);
  const Plot p = plot_of(d, h.metric);
  const int base = y + kHeroOff;
  if (h.number.empty()) {
    bool had = false;  // it worked earlier: the plot below still shows what it read
    for (int i = 0; i < d.history->size() && !had; i++) had = std::isfinite(d.history->at(h.metric, i));
    text(c, sans_strong, had && a.mood == Mood::NoSensor ? "No current reading" : "No readings yet", kMargin, base, 0);
  } else {
    auto number_font =
        width(c, serif_hero, h.number) + width(c, sans_strong, p.unit) + 10 > kMainW ? serif_head : serif_hero;
    text(c, number_font, h.number, kMargin - 4, base, 0);
    text(c, sans_strong, p.unit, kMargin + width(c, number_font, h.number) + 8, base, 0);
  }
  text(c, sans_note, h.note, kMargin, base + kNoteOff, 5);
  int chart_y = base + kChartOff;
  if (!h.number.empty() && std::isfinite(d.now[h.metric]) && kBottom - chart_y >= 115 && !d.fit_scale) {
    float total = 0, peak = -INFINITY;
    int count = 0;
    for (int i = 0; i < std::min(d.span_hours * 12, d.history->size()); i++) {
      float v = d.history->at(h.metric, i);
      if (!std::isfinite(v)) continue;
      count++;
      total += v;
      peak = std::max(peak, v);
    }
    if (count >= 6) {
      text(c, sans_small,
           std::to_string(d.span_hours) + "h average " + value_text(h.metric, total / count) + "   ·   Peak " +
               value_text(h.metric, peak),
           kMargin, chart_y + 7, 6);
      chart_y += 20;
    }
  }
  chart(c, d, kMargin, chart_y, kMainW, kBottom - chart_y, h.metric, p.lo, p.hi, p.limit, p.limit_label, 5,
        d.span_hours, 3, d.fit_scale);

  Metric side[3];
  side_metrics(d, h.metric, side);
  const int side_top = y - 10, side_h = (kBottom + 2 - side_top) / 3;
  c.fillRect(kSideX - 24, side_top + 6, 2, kBottom + 26 - side_top - 6, grey(12));
  for (int i = 0; i < 3; i++) side_plot(c, d, side[i], kSideX, side_top + i * side_h, kRight - kSideX, side_h - 14);

  // Readings without a plot, in one line: a quiet label, the value in bold, thin rules between
  struct Part {
    std::string label, value, unit;
  };
  std::vector<Part> parts;
  if (hcho_pending(d) && h.metric != Metric::HCHO && side[0] != Metric::HCHO && side[1] != Metric::HCHO &&
      side[2] != Metric::HCHO)
    parts.push_back({d.sfa == air::SfaStatus::Offline ? "SFA40" : "HCHO", "", air::sfa_text(d.sfa)});
  if (d.footer == 0) {
    const float t = d.now[Metric::Temp], rh = d.now[Metric::Humidity], hcho = d.now[Metric::HCHO];
    if (std::isfinite(t))
      parts.push_back({"Temp", fmt("%.1f", d.fahrenheit ? t * 1.8f + 32 : t), d.fahrenheit ? "°F" : "°C"});
    if (std::isfinite(rh)) parts.push_back({"RH", fmt("%.0f", rh), "%"});
    if (std::isfinite(hcho)) parts.push_back({"HCHO", fmt("%.0f", hcho), "ppb"});
  }
  if (d.footer == 1)
    for (Metric m : kPlotOrder) {
      if ((m == Metric::HCHO && hcho_pending(d)) || !plottable(d, m) || m == h.metric || m == side[0] || m == side[1] ||
          m == side[2])
        continue;
      const Item it = item(d, m);
      parts.push_back({it.label, it.value, it.value == "--" ? "" : it.unit});
    }
  if (d.footer != 2 && d.indoor_aqi >= 0) parts.push_back({"Indoor AQI", std::to_string(d.indoor_aqi), ""});
  const std::string span = "Last " + std::to_string(d.span_hours) + " hours";
  // Draws the line, or only measures it. Returns its width.
  auto footer = [&](const uint8_t *quiet, const uint8_t *bold, int gap, bool draw) {
    int x = kMargin;
    auto put = [&](const uint8_t *font, const std::string &s, int g) {
      if (s.empty()) return;
      if (draw) text(c, font, s, x, kRestY, g);
      x += width(c, font, s);
    };
    for (size_t i = 0; i < parts.size(); i++) {
      const Part &p = parts[i];
      if (i) {
        if (draw) c.fillRect(x + gap, kRestY - 16, 2, 19, grey(4));
        x += 2 * gap + 2;
      }
      put(quiet, p.label, 5);
      if (!p.value.empty()) x += 7;
      put(bold, p.value, 0);
      if (!p.unit.empty()) x += p.unit == "%" || p.unit[0] == '\xC2' ? 2 : 5;  // "%" and "°F" sit close
      put(quiet, p.unit, 3);
    }
    return x - kMargin;
  };
  const int room = kRight - kMargin;
  // Tighten spacing before reducing the type size on crowded footers.
  const int gap = footer(sans_note, sans_strong, 20, false) <= room ? 20 : 10;
  const bool fits = gap == 20 || footer(sans_note, sans_strong, gap, false) <= room;
  const int used = fits ? footer(sans_note, sans_strong, gap, true) : footer(sans_small, sans_note, gap, true);
  if (d.footer != 2 && used + 16 + width(c, sans_small, span) <= room)
    text(c, sans_small, span, kRight, kRestY, 5, textdatum_t::baseline_right);
}

void trend_block(M5Canvas &c, const ScreenData &d, int y, const char *title, const char *unit, Metric m, float lo,
                 float hi, float limit, const std::string &limit_label, const char *f, bool labels) {
  const air::History &hist = *d.history;
  int peak_age = 0;
  float now = d.now[m], mn = NAN, mx = NAN;
  for (int age = 0; age < hist.size(); age++) {
    const float v = hist.at(m, age);
    if (std::isnan(v)) continue;
    if (std::isnan(mx) || v > mx) peak_age = age;
    mn = std::isnan(mn) ? v : std::min(mn, v);
    mx = std::isnan(mx) ? v : std::max(mx, v);
  }
  text(c, sans_strong, title, kMargin, y, 0);
  std::string when;
  if (d.time_valid) {
    auto t = d.local_time;
    t.tm_min -= peak_age * 5;
    std::mktime(&t);
    when = " at " + clock_text(d, t);
  }
  if (m == Metric::HCHO && hcho_pending(d))
    text(c, sans_note, air::sfa_text(d.sfa), kRight, y, 4, textdatum_t::baseline_right);
  if (std::isfinite(now) && std::isfinite(mx)) {
    auto v = [&](float x) { return m == Metric::CO2 ? air::with_commas(x) : fmt(f, x); };
    text(c, sans_small, "now " + v(now) + " · low " + v(mn) + " · high " + v(mx) + " " + unit + when, kRight, y, 5,
         textdatum_t::baseline_right);
  }
  chart(c, d, kMargin, y + 30, kRight - kMargin, kTrendH, m, lo, hi, limit, limit_label, labels ? 5 : 0);
}

void draw_trends(M5Canvas &c, const ScreenData &d) {
  top_line(c, d);
  text(c, sans_caps, "LAST 24 HOURS", kWidth / 2, kTopY + 22, 5, textdatum_t::baseline_center);
  bool used[air::kMetrics] = {};
  const char *names[] = {"CO₂", "PM1", "Fine particles", "PM10", "VOC index", "NOx index", "Formaldehyde"};
  for (int i = 0; i < 3; i++) {
    auto m = d.trends[i];
    if (!plottable(d, m) || used[(int)m])
      for (auto alt : kPlotOrder)
        if (plottable(d, alt) && !used[(int)alt]) {
          m = alt;
          break;
        }
    used[(int)m] = true;
    auto p = plot_of(d, m);
    trend_block(c, d, kTrendY[i], names[(int)m], item(d, m).unit.c_str(), m, p.lo, p.hi, p.limit, p.limit_label,
                m >= Metric::PM1 && m <= Metric::PM10 ? "%.1f" : "%.0f", i == 2);
  }
}

void draw_morning(M5Canvas &c, const ScreenData &d) {
  top_line(c, d);
  const auto &n = d.night;
  text(c, serif_head, "Overnight air", kMargin, 94, 0);
  auto hour = [&](int minute) {
    auto t = d.local_time;
    t.tm_hour = minute / 60;
    t.tm_min = minute % 60;
    return clock_text(d, t);
  };
  text(c, sans_body, hour(d.night_start * 60) + " to " + hour(d.night_end * 60), kRight, 92, 5,
       textdatum_t::baseline_right);
  if (!d.time_valid || !n.samples) {
    text(c, sans_body, d.time_valid ? "Waiting for the first night of readings." : "Waiting for the clock to sync.",
         kMargin, 175, 5);
    return;
  }
  auto value = air::with_commas(n.average());
  text(c, serif_hero, value, kMargin, 193, 0);
  text(c, sans_strong, "ppm CO₂ average", kMargin + width(c, serif_hero, value) + 14, 193, 0);
  int y = 252;
  auto row = [&](std::string name, std::string v) {
    c.drawFastHLine(kMargin, y - 30, kRight - kMargin, grey(12));
    text(c, sans_body, name, kMargin, y, 5);
    text(c, sans_strong, v, kRight, y, 0, textdatum_t::baseline_right);
    y += 43;
  };
  row("Peak CO₂", air::with_commas(n.peak) + " ppm at " + hour(n.peak_minute));
  row("Above " + air::with_commas(d.night_target) + " ppm",
      std::to_string(n.over / 60) + " h " + std::to_string(n.over % 60) + " min");
  row("Average PM2.5", n.pm_count ? fmt("%.1f µg/m³", n.pm / n.pm_count) : "--");
  row("Humidity", std::isfinite(n.low) ? fmt("%.0f", n.low) + fmt(" to %.0f%%", n.high) : "--");
  if (std::isfinite(d.previous_night)) row("CO₂ vs previous night", fmt("%+.0f ppm", n.average() - d.previous_night));
  text(c, sans_small, std::to_string(n.samples * 5) + " minutes recorded", kMargin, kRestY, 6);
}

void draw_compare(M5Canvas &c, const ScreenData &d) {
  top_line(c, d);
  text(c, serif_head, "Fine particles", kMargin, 95, 0);
  const auto &o = d.outdoor;
  const float inside = d.now[Metric::PM25], outside = o.ok ? o.pm25 : NAN;
  for (int i = 0; i < 2; i++) {
    int x = kMargin + i * kWidth / 2;
    float v = i ? outside : inside;
    text(c, sans_caps, i ? (o.estimated ? "OUTSIDE · ESTIMATE" : "OUTSIDE") : "INSIDE", x, 158, 5);
    auto val = std::isfinite(v) ? fmt("%.1f", v) : "--";
    text(c, width(c, serif_hero, val) > kWidth / 2 - 55 ? serif_head : serif_hero, val, x, 251, 0);
    text(c, sans_body, "µg/m³ PM2.5", x, 290, 5);
  }
  c.fillRect(kWidth / 2 - 12, 136, 2, 166, grey(12));
  std::string diff = "Waiting for both PM2.5 readings.";
  if (std::isfinite(inside) && std::isfinite(outside)) {
    diff = outside > 0 ? fmt("%.0f%%", std::abs(inside - outside) * 100 / outside) +
                             (inside > outside ? " more particles indoors" : " fewer particles indoors")
                       : "Outdoor PM2.5 is zero.";
    if (std::abs(inside - outside) < 0.1f) diff = "Particle levels are similar.";
  }
  text(c, sans_strong, diff, kMargin, 355, 0);
  text(c, sans_body, d.advice.headline, kMargin, 399, 5);
  std::string source = o.ok ? (o.source.empty() ? "Outdoor sensor" : o.source) + " · " + o.dominant + " · " +
                                  std::to_string(d.outdoor_minutes) + " min ago"
                            : "No current outdoor reading";
  if (width(c, sans_note, source) > kRight - kMargin)
    source = "Outdoor sensor · " + std::to_string(d.outdoor_minutes) + " min ago";
  text(c, sans_note, source, kMargin, kRestY, 6);
}

}  // namespace

void draw(M5Canvas &c, const ScreenData &d) {
  c.fillScreen(grey(15));
  if (d.page == Page::Morning)
    draw_morning(c, d);
  else if (d.page == Page::Compare)
    draw_compare(c, d);
  else if (d.page == Page::Trends) {
    draw_trends(c, d);
  } else {
    draw_main(c, d);
  }
  c.unloadFont();
}

std::string signature(const ScreenData &d) {
  std::string s = std::to_string((int)d.page) + '|' + (d.wifi_ok ? "w" : "-") + '|' +
                  std::to_string(d.outdoor.ok ? d.outdoor.aqi : -1) + '|' + d.advice.headline + '|' + d.advice.detail +
                  '|' + d.advice.outdoor + '|' + std::to_string(d.history ? d.history->version() : 0) + '|' +
                  std::to_string(d.indoor_aqi) + '|' + std::to_string((int)d.big) + std::to_string((int)d.side[0]) +
                  std::to_string((int)d.side[1]) + std::to_string((int)d.side[2]) + '|' + std::to_string(d.span_hours) +
                  (d.fit_scale ? "f" : "") + (d.hcho_fitted ? "h" : "") + (d.co2_alerts ? "c" : "") +
                  (d.voc_alerts ? "v" : "");
  if (d.time_valid) s += '|' + std::to_string(d.local_time.tm_yday) + clock_text(d, d.local_time);
  for (int m = 0; m < air::kMetrics; m++) s += '|' + item(d, (Metric)m).value;
  s += air::sfa_text(d.sfa);
  s += fmt("%.1f", d.now[Metric::Temp]) + fmt("%.0f", d.now[Metric::Humidity]);
  return s;
}

}  // namespace ui
