#pragma once
#include "alerts.h"
#include "statistics.h"
namespace air {
struct Advice {
  Mood mood = Mood::Starting;
  Topic topic = Topic::None;
  std::string headline;  // "Open a window."
  std::string detail;
  std::string outdoor;
  Assessment assessment{};
};

// "1,180"
inline std::string with_commas(float v) {
  long n = std::lround(v);
  char buf[24];
  snprintf(buf, sizeof(buf), "%ld", n < 0 ? -n : n);
  std::string s(buf), out;
  int lead = (int)s.size() % 3;
  for (size_t i = 0; i < s.size(); i++) {
    if (i && (int)(i - lead) % 3 == 0) out += ',';
    out += s[i];
  }
  return (n < 0 ? "-" : "") + out;
}

// "40 minutes", "about 3 hours"
inline std::string duration_words(int minutes) {
  char buf[32];
  if (minutes < 60) {
    snprintf(buf, sizeof(buf), "%d minutes", minutes);
  } else {
    const int hours = (int)std::lround(minutes / 60.0);
    snprintf(buf, sizeof(buf), "about %d hour%s", hours, hours == 1 ? "" : "s");
  }
  return buf;
}

inline std::string fmt(const char *format, float v) {
  char buf[96];
  snprintf(buf, sizeof(buf), format, v);
  return buf;
}

// sensor_seen: the SEN66 has reported at least once; sensor_ok: it's reporting now.
// voc_alerts / co2_alerts: false ignores that reading (the VOC index rises with cooking, cleaning
// or perfume, and some rooms just run high; CO2 in a bedroom overnight may be expected).
// When the SEN66 reports a fault, don't say all is well on the strength of its readings. Advice to
// do something stays: it's the safer of the two mistakes.
inline void note_sensor_fault(Advice &a, const char *fault) {
  if (!fault || !*fault || (a.mood != Mood::Fresh && a.mood != Mood::Fine)) return;
  auto state = a.assessment;
  a = {Mood::Fine, Topic::None, "Check the sensor.",
       std::string("The SEN66 reports a problem (") + fault + "), so its readings may be wrong.", ""};
  a.assessment = state;
}

// prev: optional previous Advice used for downward hysteresis so readings hovering on a threshold
// don't toggle headlines back and forth.
inline Advice advise(const Readings &r, const History &h, const Outdoor &out, bool sensor_seen, bool sensor_ok,
                     bool voc_alerts = true, bool co2_alerts = true, const Advice *prev = nullptr,
                     const Targets &targets = {}, bool purifier = false, bool window = false, bool hvac = false) {
  using namespace limits;
  Advice a;
  const float co2 = r[Metric::CO2], pm25 = r[Metric::PM25], nox = r[Metric::NOx];
  const float hcho = r[Metric::HCHO], voc = r[Metric::VOC];
  const Assessment last = prev ? prev->assessment : Assessment{};
  auto state = assess(r, out, last, voc_alerts, co2_alerts, targets);
  // Each change of headline redraws the screen at once, so noise around the threshold mustn't flip it
  const auto fall = trend(h, Metric::CO2);
  state.co2Falling = fall.delta <= -(last.co2Falling ? kCo2FallingKeep : kCo2Falling);
  state.pmFalling = trend(h, Metric::PM25).delta < -(last.pmFalling ? kPm25FallingKeep : kPm25Falling);
  using A = Assessment;
  if (!sensor_ok) {
    if (sensor_seen) {
      a = {Mood::NoSensor, Topic::None, "The sensor stopped answering.", "Check the SEN66 cable.", ""};
    } else {
      a = {Mood::Starting, Topic::None, "Warming up.", "The first readings take a minute or two.", ""};
    }
    return a;
  }
  if (std::isnan(co2) || std::isnan(pm25)) {
    a = {Mood::Starting, Topic::None, "Warming up.", "The first readings take a minute or two.", ""};
    return a;
  }

  const bool outdoor_known = out.ok && out.aqi >= 0;
  const bool have_out_pm25 = outdoor_known && !std::isnan(out.pm25);
  const bool outdoor_clean = state.clean, outdoor_smoky = state.restricted;
  char aqi_txt[24] = "";
  if (outdoor_known) snprintf(aqi_txt, sizeof(aqi_txt), "AQI %d", out.aqi);

  // Ventilating helps with gases; outside air decides how much
  auto ventilate = [&](Mood mood, Topic topic, const char *headline, const std::string &detail) {
    a.mood = mood;
    a.topic = topic;
    a.detail = detail;
    if (topic == Topic::NOx) {
      a.headline = headline;
      if (outdoor_smoky) a.outdoor = "Outdoor AQI is high. Keep the windows shut.";
    } else if (outdoor_smoky) {
      a.headline = "Air out briefly.";
      a.outdoor = std::string("Outside is ") + aqi_word(out.aqi) + " (" + aqi_txt +
                  "). Close the windows again after a few minutes.";
    } else {
      a.headline = window && mood == Mood::Urgent ? "Keep the window open." : headline;
      if (window && outdoor_known) {
        a.outdoor = std::string("Outside is ") + aqi_word(out.aqi) + " (" + aqi_txt + ").";
      } else if (outdoor_clean) {
        a.outdoor = std::string("Outside is clean (") + aqi_txt + "), so it's a good time to air out.";
      } else if (outdoor_known) {
        a.outdoor = std::string("Outside is ") + aqi_word(out.aqi) + " (" + aqi_txt + "). A short airing is fine.";
      }
    }
  };
  auto co2_detail = [&]() {
    const auto change = trend(h, Metric::CO2);
    if (change.direction())
      return std::string("CO₂ is ") + (change.delta > 0 ? "up " : "down ") + with_commas(std::abs(change.delta)) +
             " ppm in " + std::to_string(change.minutes) + " minutes.";
    const int minutes = h.minutes_above(Metric::CO2, targets.co2);
    if (minutes >= 30)
      return "CO₂ has stayed above " + with_commas(targets.co2) + " ppm for " + duration_words(minutes) + ".";
    return "CO₂ is at " + with_commas(co2) + " ppm.";
  };
  auto particles = [&](Mood mood) {
    a.mood = mood;
    a.topic = Topic::Particles;
    a.headline = "Run the air purifier.";
    a.detail = (mood == Mood::Urgent ? "Lots of fine particles indoors (" : "Fine particles are up (") +
               fmt("%.0f", pm25) + " µg/m³).";
    if (state.preferOutside) {
      a.outdoor = std::string("Outside is cleaner (") + aqi_txt + "), so opening a window helps too.";
    } else if (have_out_pm25 || outdoor_smoky) {
      a.outdoor = std::string("Outside is ") + aqi_word(out.aqi) + " (" + aqi_txt + "). Keep the windows shut.";
    }
  };

  // Most urgent first
  if (state.level(Metric::CO2) == A::Urgent) {
    ventilate(Mood::Urgent, Topic::CO2, "Open a window now.", "CO₂ is very high: " + with_commas(co2) + " ppm.");
  } else if (state.level(Metric::PM25) == A::Urgent) {
    particles(Mood::Urgent);
  } else if (state.primary == Topic::HCHO) {
    ventilate(Mood::Act, Topic::HCHO, "Air out the room.", "Formaldehyde is high: " + fmt("%.0f", hcho) + " ppb.");
  } else if (state.primary == Topic::Particles) {
    particles(Mood::Act);
  } else if (state.primary == Topic::VOC) {
    ventilate(Mood::Act, Topic::VOC, "Air out the room.",
              "Strong smells or fumes (VOC index " + fmt("%.0f", voc) + ").");
  } else if (state.primary == Topic::NOx) {
    ventilate(Mood::Act, Topic::NOx, "Turn on the kitchen fan.",
              "Combustion gases are up, often from a gas stove (NOx index " + fmt("%.0f", nox) + ").");
  } else if (state.primary == Topic::CO2) {
    ventilate(Mood::Act, Topic::CO2, "Open a window.", co2_detail());
  } else if (state.outsideBad) {
    a = {Mood::Fine, Topic::OutdoorSmoke, "Keep the windows shut.",
         std::string("It's ") + aqi_word(out.aqi) + " outside (" + aqi_txt + "). The air inside is fine.", ""};
  } else if (state.level(Metric::CO2) == A::Watch) {
    a = {Mood::Fine, Topic::CO2, "The air is fine.", "CO₂ is slightly elevated (" + with_commas(co2) + " ppm).", ""};
  } else if (state.level(Metric::PM25) || state.level(Metric::HCHO) || state.level(Metric::VOC) ||
             state.level(Metric::NOx)) {
    a = {Mood::Fine, Topic::None, "The air is fine.", "A little above its usual level, nothing to do yet.", ""};
  } else {
    a = {Mood::Fresh, Topic::None, "The air is fresh.", "Nothing to do.", ""};
  }

  a.assessment = state;
  if (a.topic == Topic::Particles && purifier) {
    a.headline = state.pmFalling ? "Particles are falling." : "Purifier running.";
  }
  if (a.topic == Topic::CO2 && a.mood == Mood::Act && !state.restricted) {
    if (state.co2Falling)
      a.headline = "CO₂ is falling.";
    else if (window)
      a.headline = "Window open. CO₂ is high.";
    else if (hvac)
      a.detail += " HVAC is running.";
  }
  if (a.mood == Mood::Fresh && co2_alerts && state.co2Falling) {
    a.headline = "The air is clearing.";
    a.detail = "CO₂ is down " + with_commas(-fall.delta) + " ppm in " + std::to_string(fall.minutes) + " minutes.";
  }
  if (state.active.find(',') != std::string::npos) a.detail = "Elevated indoors · " + state.active + ".";
  // Nothing to act on: just say what it's like outside (its AQI is already at the top of the screen)
  if (a.outdoor.empty() && outdoor_known && a.topic != Topic::OutdoorSmoke) {
    if (a.mood == Mood::Fresh || a.mood == Mood::Fine) {
      a.outdoor =
          outdoor_clean ? std::string("Outside is clean too.") : std::string("Outside is ") + aqi_word(out.aqi) + ".";
    }
  }
  return a;
}

}  // namespace air
