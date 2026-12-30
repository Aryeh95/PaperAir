#include "sensor_manager.h"
#include "settings.h"
#include "config.h"
#if defined(BOARD_XIAO_EE05)
#include "epd_ee05.h"
#include <Wire.h>
#else
#include <M5Unified.h>
#endif
#include "sensors.h"
#include "humidity.h"
#include <LittleFS.h>
using air::Metric;
namespace {
bool history_fs = false;
bool elapsed(unsigned long since, unsigned long ms) { return millis() - since >= ms; }
#if defined(BOARD_XIAO_EE05)
Sen66 sen66(Wire);
Sfa40 sfa40(Wire);
#else
Sen66 sen66(m5::In_I2C);  // not M5.In_I2C: that reference is only set once M5 is constructed,
                          // which may be after these globals
Sfa40 sfa40(m5::In_I2C);
#endif

air::Readings latest;
bool sensor_seen = false;
unsigned long sensor_ms = 0;      // last good SEN66 reading
unsigned long sensor_try_ms = 0;  // last attempt to start the SEN66
bool sfa40_seen = false;
air::Sfa40Values sfa_reading{NAN, NAN, NAN, true, false};
unsigned long hcho_ms = 0;
unsigned long sfa40_try_ms = 0;

// What the SEN66 says is wrong with itself ("" = nothing), once it has said so twice in a row
const char *sensor_fault = "";

// What the SEN66's VOC algorithm has learnt about the room. It forgets when it loses power, so a
// copy is kept here and in flash and given back after a short interruption.
uint16_t voc_state[4];
bool voc_state_have = false;
unsigned long voc_state_ms = 0;  // when the copy was read from the sensor
bool voc_learnt = false;         // it has run long enough for the state to be worth keeping
unsigned long voc_since_ms = 0;  // when it started learning
constexpr unsigned long kVocLearnMs = 3UL * 60UL * 60UL * 1000UL;
constexpr unsigned long kVocSaveMs = 5UL * 60UL * 1000UL;
constexpr const char *kVocFile = "/voc.bin";
struct VocFile {
  uint32_t magic, saved_at;  // saved_at: Unix seconds
  uint16_t state[4];
};
constexpr uint32_t kVocMagic = 0x31434F56;  // "VOC1"
VocFile voc_file = {};                      // as found in flash at boot; magic 0 = none, or used

// ---- The SEN66's VOC state --------------------------------------------------------------

void load_voc_state() {
  if (!history_fs) return;
  File f = LittleFS.open(kVocFile, "r");
  if (!f) return;
  VocFile v;
  if (f.read(reinterpret_cast<uint8_t *>(&v), sizeof v) == sizeof v && v.magic == kVocMagic) voc_file = v;
  f.close();
}

// The state to start the SEN66 with, or nullptr if there is none recent enough
const uint16_t *recent_voc_state() {
  const time_t t = time(nullptr);
  if (voc_file.magic == kVocMagic && t > 1700000000) {  // from before the restart: now its age is known
    const int64_t age_s = (int64_t)t - voc_file.saved_at;
    if (!voc_state_have && air::voc_state_usable(age_s)) {
      memcpy(voc_state, voc_file.state, sizeof voc_state);
      voc_state_ms = millis() - (unsigned long)age_s * 1000UL;
      voc_state_have = true;
    }
  }
  voc_file.magic = 0;
  return voc_state_have && air::voc_state_usable((millis() - voc_state_ms) / 1000) ? voc_state : nullptr;
}

bool start_sen66() {
  const uint16_t *state = recent_voc_state();
  if (!sen66.begin(state)) return false;
  voc_learnt = state != nullptr;
  voc_since_ms = millis();
  sensor_fault = "";
  Serial.println(state ? "SEN66 started, carrying on with what it knew about VOCs" : "SEN66 started");
  return true;
}

void save_voc(bool force) {
  if (!voc_learnt && elapsed(voc_since_ms, kVocLearnMs)) voc_learnt = true;
  if (!voc_learnt || !sensor_seen || elapsed(sensor_ms, 5000)) return;
  static unsigned long try_ms = 0;
  if (!force && !elapsed(try_ms, kVocSaveMs)) return;
  try_ms = millis();
  uint16_t w[4];
  if (!sen66.voc_state(w)) return;
  memcpy(voc_state, w, sizeof voc_state);
  voc_state_ms = millis();
  voc_state_have = true;
  const time_t t = time(nullptr);
  if (!history_fs || t < 1700000000) return;
  VocFile v = {kVocMagic, (uint32_t)t, {w[0], w[1], w[2], w[3]}};
  File f = LittleFS.open("/voc.tmp", "w");
  if (!f) return;
  const bool ok = f.write(reinterpret_cast<const uint8_t *>(&v), sizeof v) == sizeof v;
  f.close();
  if (ok) LittleFS.rename("/voc.tmp", kVocFile);
}

// ---- Trouble with the SEN66 -------------------------------------------------------------

void check_sensor_status(bool &redraw_now) {
  static unsigned long check_ms = 0;
  static const char *last = "";
  if (!elapsed(check_ms, 30000)) return;
  check_ms = millis();
  uint32_t status;
  if (!sen66.status(status)) return;
  const char *fault = air::sen66_fault(status);
  // Twice in a row (the flags are cleared by reading them), so a blip isn't shown
  const char *shown = strcmp(fault, last) == 0 ? fault : (*fault ? sensor_fault : "");
  if (strcmp(shown, sensor_fault) != 0) {
    if (*shown)
      Serial.printf("SEN66: it reports a fault: %s\n", shown);
    else
      Serial.println("SEN66: the fault has cleared");
    sensor_fault = shown;
    redraw_now = true;
  }
  last = fault;
}

#if defined(BOARD_XIAO_EE05)
// The sensor carrier can switch the sensors' power. When starting the SEN66 again doesn't bring
// it back, turn them off for a second. The SFA40 is on the same supply and has to warm up again,
// so this waits longer each time, and happens only once if there has never been a SEN66.
void power_cycle_sensors() {
  static unsigned long done_ms = 0, wait_ms = 0;
  static bool done = false;
  if (epd_ee05::kPinSensEn < 0) return;
  const unsigned long since = sensor_seen ? sensor_ms : 0;  // 0 = boot
  if (!elapsed(since, 60000)) {
    if (sensor_seen) done = false;  // working
    return;
  }
  if (done && (!sensor_seen || !elapsed(done_ms, wait_ms))) return;
  if (done)
    wait_ms = std::min(wait_ms * 2, 60UL * 60UL * 1000UL);
  else
    wait_ms = 5UL * 60UL * 1000UL;
  Serial.println("SEN66: no answer, turning the sensors' power off and on");
  // Both bus lines low while the power is off, so it can't leak in through them
  Wire.end();
  for (const uint8_t pin : {epd_ee05::kPinSda, epd_ee05::kPinScl}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  digitalWrite(epd_ee05::kPinSensEn, LOW);
  delay(1000);
  for (const uint8_t pin : {epd_ee05::kPinSda, epd_ee05::kPinScl}) pinMode(pin, INPUT);
  digitalWrite(epd_ee05::kPinSensEn, HIGH);
  delay(200);  // the SEN66 answers 100 ms after power-on
  Wire.begin(epd_ee05::kPinSda, epd_ee05::kPinScl, 100000);
  sen66.reset();
  sfa40.reset();
  if (!sfa40_seen) sfa40_seen = sfa40.begin();  // it may have been stuck at boot too
  sfa_reading = {NAN, NAN, NAN, true, false};
  hcho_ms = millis();
  sensor_try_ms = sfa40_try_ms = millis() - 10000;  // start both straight away
  done = true;
  done_ms = millis();
}
#endif

}  // namespace
void read_sensors(air::History &history, bool &redraw_now) {
  static unsigned long read_ms = 0;
  if (!elapsed(read_ms, 1000)) return;
  read_ms = millis();

#if defined(BOARD_XIAO_EE05)
  power_cycle_sensors();
#endif
  // A saved VOC state is only good if it's recent, which takes the time from the time server: give
  // it up to 30 seconds after a restart before starting the SEN66 without
  if (sensor_try_ms == 0 && voc_file.magic == kVocMagic && time(nullptr) < 1700000000 && millis() < 30000) return;

  const unsigned long last_sen = sensor_seen ? sensor_ms : sensor_try_ms;
  if (sen66.started() && elapsed(last_sen, 15000) && elapsed(sensor_try_ms, 15000)) {
    sen66.reset();  // stopped answering (e.g. a brief power dip reset it to idle): start it again
  }
  if (!sen66.started() && (sensor_try_ms == 0 || elapsed(sensor_try_ms, 10000))) {
    sensor_try_ms = millis();
    if (!start_sen66()) Serial.println("No SEN66 found");
  }
  if (sfa40_seen) {
    if (sfa40.found() && elapsed(hcho_ms, 15000) && elapsed(sfa40_try_ms, 15000)) sfa40.reset();
    if (!sfa40.found() && elapsed(sfa40_try_ms, 10000)) {
      sfa40_try_ms = millis();
      if (sfa40.begin()) Serial.println("SFA40 restarted");
    }
    air::Sfa40Values f;
    if (sfa40.read(f)) {
      sfa_reading = f;  // NAN for the first 10 minutes while it warms up
      hcho_ms = millis();
    }
  }

  air::Sen66Values s;
  if (!sen66.read(s)) {
    if (elapsed(sensor_ms, 30000)) {
      air::Readings partial;
      if (sfa40_seen && !elapsed(hcho_ms, 30000)) partial[Metric::HCHO] = sfa_reading.hcho;
      history.add(millis(), partial);
    }
    return;
  }
  sensor_seen = true;
  sensor_ms = millis();

  air::Readings r;
  r[Metric::CO2] = s.co2;
  r[Metric::PM1] = s.pm1;
  r[Metric::PM25] = s.pm25;
  r[Metric::PM10] = s.pm10;
  r[Metric::VOC] = s.voc;
  r[Metric::NOx] = s.nox;
  r[Metric::Temp] = air::compensate_temperature(s.temperature, settings.temperature_offset_c);
  r[Metric::Humidity] = air::compensate_humidity(s.humidity, s.temperature, settings.temperature_offset_c);
  r[Metric::HCHO] = sfa40.found() && !elapsed(hcho_ms, 30000) ? sfa_reading.hcho : NAN;
  latest = r;
  history.add(millis(), r);
  check_sensor_status(redraw_now);
  keep_voc_state();
}

void sensors_begin(bool mounted) {
  history_fs = mounted;
  sfa40_seen = sfa40.begin();
  if (sfa40_seen) hcho_ms = sfa40_try_ms = millis();
  Serial.println(sfa40_seen ? "SFA40 found (formaldehyde readings start after 10 minutes)" : "No SFA40");

  load_voc_state();
}
void sensors_storage(bool mounted) { history_fs = mounted; }
void keep_voc_state(bool force) { save_voc(force); }
static String ago_text(unsigned long ms) {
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

String sen66_status() {
  if (sensor_seen) {
    const bool stopped = elapsed(sensor_ms, 30000);
    return (stopped ? "stopped, " : "reading, ") + ago_text(millis() - sensor_ms) +
           (!stopped && *sensor_fault ? String(", fault: ") + sensor_fault : String());
  }
  return sen66.started() ? (millis() < 120000 ? "warming up" : "not responding") : "not found";
}

const char *sen66_problem() {
  return !sensor_seen || elapsed(sensor_ms, 30000) ? "not answering" : *sensor_fault ? sensor_fault : "none";
}
void sensor_snapshot(ui::ScreenData &d) {
  static bool startup_expired = false;
  if (millis() >= 120000) startup_expired = true;
  d.sfa = air::sfa_status(sfa40_seen, millis() - hcho_ms, sfa_reading);
  d.hcho_fitted = sfa40_seen;
  d.sensor_seen = sensor_seen || startup_expired;
  d.sensor_ok = sensor_seen && !elapsed(sensor_ms, 30000);
  d.now = d.sensor_ok ? latest : air::Readings{};
  d.now[Metric::HCHO] = d.sfa == air::SfaStatus::Ready ? sfa_reading.hcho : NAN;
  d.fault = *sensor_fault || (!d.sensor_ok && d.sensor_seen);
}
