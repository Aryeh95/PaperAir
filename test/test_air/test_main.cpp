// Unit tests for the air library. Run on a PC with: pio test -e native
#include <unity.h>

#include <cstring>
#include <string>

#include "advice.h"
#include "airnow.h"
#include "aqi.h"
#include "humidity.h"
#include "purpleair.h"
#include "readings.h"
#include "sensirion.h"

using namespace air;

void setUp() {}
void tearDown() {}

// ---- US AQI ----------------------------------------------------------------
static void test_aqi_breakpoints() {
  TEST_ASSERT_EQUAL(0, aqi_from_pm25(0));
  TEST_ASSERT_EQUAL(50, aqi_from_pm25(9.0f));
  TEST_ASSERT_EQUAL(50, aqi_from_pm25(9.05f));  // truncated to 9.0
  TEST_ASSERT_EQUAL(51, aqi_from_pm25(9.1f));
  TEST_ASSERT_EQUAL(100, aqi_from_pm25(35.4f));
  TEST_ASSERT_EQUAL(101, aqi_from_pm25(35.5f));
  TEST_ASSERT_EQUAL(150, aqi_from_pm25(55.4f));
  TEST_ASSERT_EQUAL(200, aqi_from_pm25(125.4f));
  TEST_ASSERT_EQUAL(500, aqi_from_pm25(325.4f));
  TEST_ASSERT_EQUAL(500, aqi_from_pm25(900));
  TEST_ASSERT_EQUAL(-1, aqi_from_pm25(NAN));
}

static void test_aqi_round_trip() {
  for (int a = 0; a <= 500; a++) {
    const int b = aqi_from_pm25(pm25_from_aqi(a) + 0.001f);
    TEST_ASSERT_INT_WITHIN(1, a, b);
  }
  TEST_ASSERT_TRUE(std::isnan(pm25_from_aqi(-1)));
  TEST_ASSERT_EQUAL_STRING("clean", aqi_word(26));
  TEST_ASSERT_EQUAL_STRING("unhealthy", aqi_word(160));
}

// ---- Humidity --------------------------------------------------------------
static void test_humidity_compensation() {
  TEST_ASSERT_EQUAL_FLOAT(25, compensate_temperature(25, 0));
  TEST_ASSERT_EQUAL_FLOAT(23, compensate_temperature(25, -2));  // sensor 2 C warm: real temp is lower
  TEST_ASSERT_TRUE(std::isnan(compensate_temperature(NAN, -2)));
  TEST_ASSERT_EQUAL_FLOAT(40, compensate_humidity(40, 25, 0));
  const float rh = compensate_humidity(40, 25, -2);  // sensor 2 C warm: real RH is higher
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 45.1f, rh);
  TEST_ASSERT_EQUAL_FLOAT(100, compensate_humidity(99, 25, -10));
}

// ---- PurpleAir -------------------------------------------------------------
static void test_epa_correction() {
  for (float x : {30.0f, 50.0f, 210.0f, 260.0f}) {  // continuous where the formula changes
    TEST_ASSERT_FLOAT_WITHIN(0.05f, epa_correct_purpleair(x - 0.001f, 50), epa_correct_purpleair(x + 0.001f, 50));
  }
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.68f, epa_correct_purpleair(10, 50));  // 5.24 - 4.31 + 5.75
  TEST_ASSERT_EQUAL_FLOAT(0, epa_correct_purpleair(1, 90));
  TEST_ASSERT_TRUE(std::isnan(epa_correct_purpleair(10, NAN)));
}

static void test_channel_agreement() {
  TEST_ASSERT_TRUE(purpleair_channels_agree(3, 7.9f));  // under 5 apart
  TEST_ASSERT_FALSE(purpleair_channels_agree(2, 20));   // far apart
  TEST_ASSERT_TRUE(purpleair_channels_agree(50, 60));   // 10 apart but only 18%
  TEST_ASSERT_FALSE(purpleair_channels_agree(NAN, 3));
}

static PurpleAirReading pa(const char *json) { return parse_purpleair(json, strlen(json)); }

static void test_parse_purpleair() {
  auto r = pa(R"({"data_time_stamp":1000,"sensor":{"name":"Test St","location_type":0,"last_seen":990,
      "humidity":40,"pm2.5_cf_1":10.2,"pm2.5_cf_1_a":10.0,"pm2.5_cf_1_b":10.4}})");
  TEST_ASSERT_TRUE(r.ok);
  TEST_ASSERT_EQUAL_STRING("Test St", r.name.c_str());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.2f, r.raw_cf1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, epa_correct_purpleair(10.2f, 40), r.pm25);

  r = pa(R"({"sensor":{"name":"In","location_type":1,"pm2.5_cf_1":3}})");
  TEST_ASSERT_FALSE(r.ok);  // indoor sensor

  r = pa(R"({"data_time_stamp":10000,"sensor":{"location_type":0,"last_seen":1000,"pm2.5_cf_1":3,"humidity":40}})");
  TEST_ASSERT_FALSE(r.ok);  // stale

  r = pa(R"({"sensor":{"location_type":0,"pm2.5_cf_1_a":2,"pm2.5_cf_1_b":20,"humidity":40}})");
  TEST_ASSERT_FALSE(r.ok);  // channels disagree

  r = pa(R"({"sensor":{"location_type":0,"pm2.5_cf_1":8}})");
  TEST_ASSERT_TRUE(r.ok);  // no humidity: assumed 50%
  TEST_ASSERT_TRUE(r.humidity_assumed);

  r = pa(R"({"error":"InvalidApiKeyError","description":"Invalid API key."})");
  TEST_ASSERT_FALSE(r.ok);
  TEST_ASSERT_EQUAL_STRING("Invalid API key.", r.error.c_str());
}

// ---- AirNow ----------------------------------------------------------------
static AirNowReading an(const char *json) { return parse_airnow(json, strlen(json)); }

static void test_parse_airnow() {
  // Current service (since October 2026)
  auto r = an(R"([{"parameterName":"PM2.5","nowcastAQI":14,"aqiCategoryName":"Good"},
                  {"parameterName":"OZONE","nowcastAQI":42,"aqiCategoryName":"Good"}])");
  TEST_ASSERT_TRUE(r.ok);
  TEST_ASSERT_EQUAL(42, r.aqi);
  TEST_ASSERT_EQUAL(14, r.pm25_aqi);
  // Retired service's field names still work
  r = an(R"([{"ParameterName":"PM2.5","AQI":51}])");
  TEST_ASSERT_EQUAL(51, r.pm25_aqi);
  // Errors come back as an object
  r = an(R"({"WebServiceError":[{"Message":"No observations were found."}]})");
  TEST_ASSERT_FALSE(r.ok);
  TEST_ASSERT_EQUAL_STRING("No observations were found.", r.error.c_str());
}

// ---- History ---------------------------------------------------------------
static void test_history() {
  History h;
  Readings r;
  r[Metric::CO2] = 900;
  h.add(0, r);
  r[Metric::CO2] = 1100;
  h.add(60 * 1000, r);
  TEST_ASSERT_EQUAL(1, h.size());
  TEST_ASSERT_EQUAL_FLOAT(1000, h.at(Metric::CO2, 0));  // average of the open 5 minutes
  h.add(History::kBucketMs * 3, r);                     // two empty periods in between
  TEST_ASSERT_EQUAL(4, h.size());
  TEST_ASSERT_TRUE(std::isnan(h.at(Metric::CO2, 1)));
  TEST_ASSERT_EQUAL_FLOAT(1000, h.at(Metric::CO2, 3));
}

static void test_history_save_restore() {
  History h;
  Readings r;
  for (int i = 0; i < 10; i++) {
    r[Metric::CO2] = 500 + i * 10;
    h.push_for_preview(r);
  }
  r[Metric::CO2] = 777;
  h.add(1000, r);  // an open period too
  static uint8_t buf[History::kSaveSize];
  const uint32_t t = 1700000000;
  const size_t n = h.save(buf, sizeof buf, t);
  TEST_ASSERT_EQUAL(16 + 11 * kMetrics * sizeof(float), n);

  // Back after 20 minutes off, with the sensor already reading for 30 s before the clock was set
  History g;
  r[Metric::CO2] = 888;
  g.add(30 * 1000, r);
  TEST_ASSERT_TRUE(g.restore(buf, n, t + 20 * 60 + 30, 30 * 1000));
  TEST_ASSERT_EQUAL(1 + 4 + 11, g.size());  // open, 4 empty, 11 saved
  TEST_ASSERT_EQUAL_FLOAT(888, g.at(Metric::CO2, 0));
  TEST_ASSERT_TRUE(std::isnan(g.at(Metric::CO2, 1)));
  TEST_ASSERT_TRUE(std::isnan(g.at(Metric::CO2, 4)));
  TEST_ASSERT_EQUAL_FLOAT(777, g.at(Metric::CO2, 5));  // the period that was open when saved
  TEST_ASSERT_EQUAL_FLOAT(590, g.at(Metric::CO2, 6));
  TEST_ASSERT_EQUAL_FLOAT(500, g.at(Metric::CO2, 15));

  // Back after 20 minutes off, with NTP arriving 11 minutes after boot (two finished post-boot periods + one open)
  History late;
  r[Metric::CO2] = 700;
  late.add(1000, r);
  r[Metric::CO2] = 710;
  late.add(History::kBucketMs + 1000, r);
  r[Metric::CO2] = 720;
  late.add(History::kBucketMs * 2 + 1000, r);
  TEST_ASSERT_TRUE(late.restore(buf, n, t + 20 * 60 + 11 * 60, 11 * 60 * 1000));
  TEST_ASSERT_EQUAL(1 + 2 + 4 + 11, late.size());
  TEST_ASSERT_EQUAL_FLOAT(720, late.at(Metric::CO2, 0));
  TEST_ASSERT_EQUAL_FLOAT(710, late.at(Metric::CO2, 1));
  TEST_ASSERT_EQUAL_FLOAT(700, late.at(Metric::CO2, 2));
  TEST_ASSERT_TRUE(std::isnan(late.at(Metric::CO2, 3)));
  TEST_ASSERT_EQUAL_FLOAT(777, late.at(Metric::CO2, 7));
  TEST_ASSERT_EQUAL_FLOAT(500, late.at(Metric::CO2, 17));

  // Small 1-second rounding across an immediate restart still restores
  History skew;
  TEST_ASSERT_TRUE(skew.restore(buf, n, t + 2, 3000));

  // Full 24-hour buffer (288 finished periods) plus an open period (size() == 289) still fits in kSaveSize
  History full;
  for (int i = 0; i < History::kSlots; i++) {
    r[Metric::CO2] = 600 + (i % 100);
    full.push_for_preview(r);
  }
  r[Metric::CO2] = 999;
  full.add(1000, r);
  TEST_ASSERT_EQUAL(History::kSlots + 1, full.size());
  const size_t fn = full.save(buf, sizeof buf, t);
  TEST_ASSERT_EQUAL(History::kSaveSize, fn);
  History full_back;
  TEST_ASSERT_TRUE(full_back.restore(buf, fn, t + 60, 10 * 1000));
  TEST_ASSERT_EQUAL(History::kSlots, full_back.size());
  TEST_ASSERT_EQUAL_FLOAT(999, full_back.at(Metric::CO2, 0));

  // Too old, far in the future, bad data, or already restored once: nothing changes
  History x;
  TEST_ASSERT_FALSE(x.restore(buf, n, t + 25 * 3600, 0));
  TEST_ASSERT_FALSE(x.restore(buf, n, t, 120 * 1000));
  buf[0] ^= 1;
  TEST_ASSERT_FALSE(x.restore(buf, n, t + 60, 0));
  buf[0] ^= 1;
  TEST_ASSERT_FALSE(g.restore(buf, n, t + 60, 0));
  TEST_ASSERT_EQUAL(0, x.size());
}

static void test_minutes_above() {
  History h;
  Readings r;
  for (int i = 0; i < 40; i++) {  // 40 periods: 10 at 600, then 30 at 1,100 ppm
    r[Metric::CO2] = i < 10 ? 600 : 1100;
    h.push_for_preview(r);
  }
  TEST_ASSERT_EQUAL(150, h.minutes_above(Metric::CO2, 800));
  TEST_ASSERT_EQUAL(0, h.minutes_above(Metric::CO2, 1200));
}

// ---- Advice ----------------------------------------------------------------
static Readings room(float co2, float pm25, float rh = 45, float voc = 100, float nox = 1, float hcho = NAN) {
  Readings r;
  r[Metric::CO2] = co2;
  r[Metric::PM25] = pm25;
  r[Metric::Humidity] = rh;
  r[Metric::VOC] = voc;
  r[Metric::NOx] = nox;
  r[Metric::HCHO] = hcho;
  r[Metric::Temp] = 22;
  return r;
}
static Outdoor outside(int aqi) {
  Outdoor o;
  o.ok = true;
  o.aqi = aqi;
  o.pm25 = pm25_from_aqi(aqi);
  return o;
}

static void test_advice_states() {
  History h;
  auto a = advise(Readings(), h, Outdoor(), false, false);
  TEST_ASSERT_EQUAL(Mood::Starting, a.mood);
  a = advise(Readings(), h, Outdoor(), true, false);
  TEST_ASSERT_EQUAL(Mood::NoSensor, a.mood);

  a = advise(room(520, 3), h, outside(26), true, true);
  TEST_ASSERT_EQUAL(Mood::Fresh, a.mood);
  TEST_ASSERT_EQUAL_STRING("The air is fresh.", a.headline.c_str());
  TEST_ASSERT_EQUAL_STRING("Outside is clean too.", a.outdoor.c_str());

  a = advise(room(1180, 5), h, outside(26), true, true);
  TEST_ASSERT_EQUAL(Mood::Act, a.mood);
  TEST_ASSERT_EQUAL(Topic::CO2, a.topic);
  TEST_ASSERT_EQUAL_STRING("Open a window.", a.headline.c_str());
  TEST_ASSERT_EQUAL_STRING("CO₂ is at 1,180 ppm.", a.detail.c_str());
  TEST_ASSERT_EQUAL_STRING("Outside is clean (AQI 26), so it's a good time to air out.", a.outdoor.c_str());

  a = advise(room(1600, 5), h, outside(160), true, true);  // urgent, but smoky outside
  TEST_ASSERT_EQUAL(Mood::Urgent, a.mood);
  TEST_ASSERT_EQUAL_STRING("Air out briefly.", a.headline.c_str());

  a = advise(room(600, 22), h, outside(26), true, true);  // particles, clean outside
  TEST_ASSERT_EQUAL(Topic::Particles, a.topic);
  TEST_ASSERT_EQUAL_STRING("Run the air purifier.", a.headline.c_str());
  TEST_ASSERT_EQUAL_STRING("Fine particles are up (22 µg/m³).", a.detail.c_str());
  TEST_ASSERT_EQUAL_STRING("Outside is cleaner (AQI 26), so opening a window helps too.", a.outdoor.c_str());

  a = advise(room(600, 5), h, outside(170), true, true);  // fine inside, smoke outside
  TEST_ASSERT_EQUAL(Topic::OutdoorSmoke, a.topic);
  TEST_ASSERT_EQUAL_STRING("Keep the windows shut.", a.headline.c_str());
  TEST_ASSERT_TRUE(a.outdoor.empty());

  Outdoor ozone_only{true, 165, NAN, "AirNow"};  // AirNow with no PM2.5 monitor nearby
  a = advise(room(600, 5), h, ozone_only, true, true);
  TEST_ASSERT_EQUAL(Topic::OutdoorSmoke, a.topic);
  TEST_ASSERT_EQUAL_STRING("Keep the windows shut.", a.headline.c_str());

  a = advise(room(600, 5, 45, 100, 1, 95), h, outside(26), true, true);
  TEST_ASSERT_EQUAL(Topic::HCHO, a.topic);
  a = advise(room(600, 5, 22), h, Outdoor(), true, true);  // dry: not advised on, the sensor runs warm
  TEST_ASSERT_EQUAL(Topic::None, a.topic);
  a = advise(room(600, 5, 45, 100, 64), h, Outdoor(), true, true);
  TEST_ASSERT_EQUAL(Topic::NOx, a.topic);
  a = advise(room(600, 5, 45, 300), h, Outdoor(), true, true);
  TEST_ASSERT_EQUAL(Topic::VOC, a.topic);
  a = advise(room(600, 5, 45, 300), h, Outdoor(), true, true, false);  // VOC alerts off
  TEST_ASSERT_EQUAL(Topic::None, a.topic);
  TEST_ASSERT_EQUAL(Mood::Fresh, a.mood);
  a = advise(room(1600, 5), h, Outdoor(), true, true, true, false);  // CO2 alerts off
  TEST_ASSERT_EQUAL(Topic::None, a.topic);
  TEST_ASSERT_EQUAL(Mood::Fresh, a.mood);
}

static void test_advice_hysteresis() {
  History h;
  // Crosses 800 ppm -> Fine; hovering at 785 stays Fine; drops to 765 -> clears back to Fresh
  auto a = advise(room(810, 3), h, outside(26), true, true);
  TEST_ASSERT_EQUAL(Mood::Fine, a.mood);
  a = advise(room(785, 3), h, outside(26), true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Mood::Fine, a.mood);
  a = advise(room(765, 3), h, outside(26), true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Mood::Fresh, a.mood);

  // Crosses 1000 ppm -> Act; hovering at 975 stays Act; drops to 955 -> clears to Fine
  a = advise(room(1010, 3), h, outside(26), true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Mood::Act, a.mood);
  TEST_ASSERT_EQUAL(Topic::CO2, a.topic);
  a = advise(room(975, 3), h, outside(26), true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Mood::Act, a.mood);
  a = advise(room(955, 3), h, outside(26), true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Mood::Fine, a.mood);
}

static void test_advice_duration() {
  History h;
  Readings r = room(1180, 5);
  for (int i = 0; i < 36; i++) h.push_for_preview(r);  // 3 hours above 800 ppm
  auto a = advise(r, h, Outdoor(), true, true);
  TEST_ASSERT_EQUAL_STRING("CO₂ has stayed above 1,000 ppm for about 3 hours.", a.detail.c_str());
}

static void test_formatting() {
  TEST_ASSERT_EQUAL_STRING("1,180", with_commas(1180).c_str());
  TEST_ASSERT_EQUAL_STRING("980", with_commas(980).c_str());
  TEST_ASSERT_EQUAL_STRING("12,345", with_commas(12345).c_str());
  TEST_ASSERT_EQUAL_STRING("40 minutes", duration_words(40).c_str());
  TEST_ASSERT_EQUAL_STRING("about 1 hour", duration_words(70).c_str());
}

// ---- Sensirion protocol -------------------------------------------------------
static void test_sensirion_crc() {
  const uint8_t beef[] = {0xBE, 0xEF};  // the datasheets' worked example
  TEST_ASSERT_EQUAL_HEX8(0x92, sensirion_crc(beef, 2));
  uint8_t bytes[6];
  const uint16_t words[] = {0xBEEF, 0x0123};
  sensirion_pack(words, 2, bytes);
  uint16_t back[2];
  TEST_ASSERT_TRUE(sensirion_unpack(bytes, 2, back));
  TEST_ASSERT_EQUAL_HEX16(0x0123, back[1]);
  bytes[4] ^= 1;  // corrupt the second word
  TEST_ASSERT_FALSE(sensirion_unpack(bytes, 2, back));
}

static void test_decode_sen66() {
  const uint16_t w[9] = {32, 58, 70, 94, 4123, (uint16_t)4360, 1120, 10, 1180};
  Sen66Values s = decode_sen66(w);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5.8f, s.pm25);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 41.23f, s.humidity);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 21.8f, s.temperature);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 112, s.voc);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1180, s.co2);
  const uint16_t neg[9] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0x7FFF, (uint16_t)-400, 0x7FFF, 0x7FFF, 0xFFFF};
  s = decode_sen66(neg);
  TEST_ASSERT_TRUE(std::isnan(s.pm25));
  TEST_ASSERT_TRUE(std::isnan(s.co2));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -2, s.temperature);
}

static void test_sen66_fault() {
  TEST_ASSERT_EQUAL_STRING("", sen66_fault(0));
  TEST_ASSERT_EQUAL_STRING("", sen66_fault(1UL << 10));  // formaldehyde: other SEN6x models only
  TEST_ASSERT_EQUAL_STRING("fan", sen66_fault(1UL << 4));
  TEST_ASSERT_EQUAL_STRING("fan speed", sen66_fault(1UL << 21));
  TEST_ASSERT_EQUAL_STRING("fan", sen66_fault(1UL << 21 | 1UL << 4 | 1UL << 11));  // the cause, not the effect
  TEST_ASSERT_EQUAL_STRING("CO₂ sensor", sen66_fault(1UL << 9));

  Advice a = {Mood::Fresh, Topic::None, "The air is fresh.", "", ""};
  note_sensor_fault(a, "");
  TEST_ASSERT_EQUAL_STRING("The air is fresh.", a.headline.c_str());
  note_sensor_fault(a, "fan");
  TEST_ASSERT_EQUAL_STRING("Check the sensor.", a.headline.c_str());
  a = {Mood::Act, Topic::CO2, "Open a window.", "", ""};
  note_sensor_fault(a, "fan");
  TEST_ASSERT_EQUAL_STRING("Open a window.", a.headline.c_str());
}

static void test_voc_state_age() {
  TEST_ASSERT_TRUE(voc_state_usable(0));
  TEST_ASSERT_TRUE(voc_state_usable(600));
  TEST_ASSERT_FALSE(voc_state_usable(601));
  TEST_ASSERT_FALSE(voc_state_usable(-5));  // saved by another clock
}

static void test_decode_sfa40() {
  const uint16_t ready[4] = {235, 32768, 26214, 0x0000};
  Sfa40Values s = decode_sfa40(ready);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 23.5f, s.hcho);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 56.5f, s.humidity);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 25.0f, s.temperature);
  const uint16_t warming[4] = {235, 32768, 26214, 0x0100};
  s = decode_sfa40(warming);
  TEST_ASSERT_TRUE(s.warming_up);
  TEST_ASSERT_TRUE(std::isnan(s.hcho));
}

static void test_mixed_outdoor() {
  const char body[] = R"([{"parameterName":"OZONE","nowcastAQI":168},{"parameterName":"PM2.5","nowcastAQI":26}])";
  auto reading = parse_airnow(body, sizeof body - 1);
  TEST_ASSERT_EQUAL_STRING("OZONE", reading.dominant.c_str());
  Outdoor out{true, reading.aqi, pm25_from_aqi(reading.pm25_aqi), "AirNow", reading.dominant, true};
  History h;
  auto a = advise(room(1180, 3), h, out, true, true);
  TEST_ASSERT_TRUE(a.assessment.restricted);
  TEST_ASSERT_FALSE(a.assessment.clean);
  a = advise(room(600, 25), h, out, true, true);
  TEST_ASSERT_FALSE(a.assessment.preferOutside);
  TEST_ASSERT_TRUE(a.outdoor.find("opening") == std::string::npos);
}
static void test_independent_alerts() {
  History h;
  auto a = advise(room(620, 20), h, {}, true, true);
  a = advise(room(780, 5), h, {}, true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Mood::Fresh, a.mood);
  a = advise(room(1600, 21), h, {}, true, true);
  TEST_ASSERT_TRUE(a.assessment.active.find("PM2.5") != std::string::npos);
  a = advise(room(700, 14), h, {}, true, true, true, true, &a);
  TEST_ASSERT_EQUAL(Topic::Particles, a.topic);
  Targets targets;
  targets.co2 = 900;
  a = advise(room(930, 5), h, {}, true, true, true, true, nullptr, targets);
  TEST_ASSERT_EQUAL(Mood::Act, a.mood);
}
static void test_falling_and_gap() {
  History h;
  for (int i = 0; i < 6; i++) h.push_for_preview(room(1400 - i * 60, 5));
  auto a = advise(room(1100, 5), h, {}, true, true);
  TEST_ASSERT_TRUE(a.detail.find("down 300") != std::string::npos);
  h.push_for_preview({});
  h.push_for_preview(room(650, 5));
  TEST_ASSERT_EQUAL(0, trend(h, Metric::CO2).direction());
  TEST_ASSERT_TRUE(expired(300, UINT32_MAX - 20, 320));
  TEST_ASSERT_FALSE(expired(300, UINT32_MAX - 20, 322));
  TEST_ASSERT_FALSE(expired(3599999, 0, 3600000));
  TEST_ASSERT_TRUE(expired(3600000, 0, 3600000));
}
static void test_boundaries_and_recovery() {
  History h;
  h.add(0, room(1200, 4));
  TEST_ASSERT_EQUAL(0, h.minutes_above(Metric::CO2, 1000));
  h.add(360000, room(1200, 4));
  TEST_ASSERT_EQUAL(6, h.minutes_above(Metric::CO2, 1000));
  TEST_ASSERT_EQUAL(Mood::Fine, advise(room(1000, 15), h, {}, true, true).mood);
  TEST_ASSERT_EQUAL(Mood::Urgent, advise(room(600, 35.5f), h, {}, true, true).mood);
  TEST_ASSERT_EQUAL(Mood::Act, advise(room(600, 5, 45, 250), h, {}, true, true).mood);
  auto missing = advise({}, h, {}, true, false);
  auto recovered = advise(room(600, 4), h, {}, true, true, true, true, &missing);
  TEST_ASSERT_EQUAL(Mood::Fresh, recovered.mood);
  auto on = advise(room(600, 20), h, {}, true, true, true, true, nullptr, {}, true);
  TEST_ASSERT_EQUAL_STRING("Purifier running.", on.headline.c_str());
  auto window = advise(room(1100, 5), h, {}, true, true, true, true, nullptr, {}, false, true);
  TEST_ASSERT_EQUAL_STRING("Window open. CO₂ is high.", window.headline.c_str());
}
static void test_optional_sensor() {
  Sfa40Values f{NAN, 40, 21, true, false};
  TEST_ASSERT_EQUAL(SfaStatus::Absent, sfa_status(false, 0, f));
  TEST_ASSERT_EQUAL(SfaStatus::Warming, sfa_status(true, 0, f));
  f.out_of_spec = true;
  TEST_ASSERT_EQUAL(SfaStatus::Range, sfa_status(true, 0, f));
  TEST_ASSERT_EQUAL(SfaStatus::Offline, sfa_status(true, 30000, f));
  f = {21, 45, 20, false, false};
  TEST_ASSERT_EQUAL(SfaStatus::Ready, sfa_status(true, 0, f));
}
static void test_falling_wording_is_steady() {
  // A drop hovering around 150 ppm: the wording starts at 150 and holds until it's under 100
  auto at = [](float now, const Advice *prev) {
    History h;
    for (int i = 0; i < 7; i++) h.push_for_preview(room(i == 6 ? now : 1400, 5));
    return advise(room(now, 5), h, {}, true, true, true, true, prev);
  };
  auto a = at(1255, nullptr);
  TEST_ASSERT_EQUAL_STRING("Open a window.", a.headline.c_str());
  a = at(1245, &a);
  TEST_ASSERT_EQUAL_STRING("CO₂ is falling.", a.headline.c_str());
  a = at(1255, &a);
  TEST_ASSERT_EQUAL_STRING("CO₂ is falling.", a.headline.c_str());
  a = at(1305, &a);
  TEST_ASSERT_EQUAL_STRING("Open a window.", a.headline.c_str());
}
static void test_window_already_open() {
  History h;
  const Outdoor clean{true, 26, 5}, bad{true, 168, 88};
  auto open = [&](float co2, const Outdoor &o) {
    return advise(room(co2, 5), h, o, true, true, true, true, nullptr, {}, false, true);
  };
  auto a = open(1700, clean);
  TEST_ASSERT_EQUAL(Mood::Urgent, a.mood);
  TEST_ASSERT_EQUAL_STRING("Keep the window open.", a.headline.c_str());
  TEST_ASSERT_EQUAL_STRING("Outside is clean (AQI 26).", a.outdoor.c_str());
  a = open(1200, clean);
  TEST_ASSERT_EQUAL_STRING("Window open. CO₂ is high.", a.headline.c_str());
  TEST_ASSERT_TRUE(a.outdoor.find("good time") == std::string::npos);
  a = open(1700, bad);
  TEST_ASSERT_EQUAL_STRING("Air out briefly.", a.headline.c_str());
}
static void test_night() {
  History h;
  for (int i = 0; i < 109; i++) h.push_for_preview(room(1100, 3));
  auto n = overnight(h, 420, 22, 7, 1000);
  TEST_ASSERT_EQUAL(108, n.samples);
  TEST_ASSERT_EQUAL(540, n.over);
  TEST_ASSERT_EQUAL_FLOAT(1100, n.average());
  TEST_ASSERT_EQUAL(0, overnight(h, 420, 8, 10, 1000).samples);
  TEST_ASSERT_TRUE(night_in_history(420, 22, 7));
  TEST_ASSERT_TRUE(night_in_history(22 * 60, 22, 7));  // the next evening: all of it, only just
  TEST_ASSERT_FALSE(night_in_history(22 * 60 + 5, 22, 7));
  TEST_ASSERT_FALSE(night_in_history(120, 22, 7));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_mixed_outdoor);
  RUN_TEST(test_independent_alerts);
  RUN_TEST(test_falling_and_gap);
  RUN_TEST(test_falling_wording_is_steady);
  RUN_TEST(test_window_already_open);
  RUN_TEST(test_night);
  RUN_TEST(test_optional_sensor);
  RUN_TEST(test_boundaries_and_recovery);
  RUN_TEST(test_aqi_breakpoints);
  RUN_TEST(test_aqi_round_trip);
  RUN_TEST(test_humidity_compensation);
  RUN_TEST(test_epa_correction);
  RUN_TEST(test_channel_agreement);
  RUN_TEST(test_parse_purpleair);
  RUN_TEST(test_parse_airnow);
  RUN_TEST(test_history);
  RUN_TEST(test_history_save_restore);
  RUN_TEST(test_minutes_above);
  RUN_TEST(test_advice_states);
  RUN_TEST(test_advice_hysteresis);
  RUN_TEST(test_advice_duration);
  RUN_TEST(test_formatting);
  RUN_TEST(test_sensirion_crc);
  RUN_TEST(test_decode_sen66);
  RUN_TEST(test_sen66_fault);
  RUN_TEST(test_voc_state_age);
  RUN_TEST(test_decode_sfa40);
  return UNITY_END();
}
