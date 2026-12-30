#include "history_store.h"
#include <LittleFS.h>
#include <esp_partition.h>
#include "settings.h"

bool mount_history() {
  if (LittleFS.begin(false, "/littlefs", 4, "spiffs")) return true;
  // Only format a factory-blank partition. A transient mount error must
  // never erase the history or the SEN66 state on an existing device.
  const auto *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  if (!part) return false;
  uint8_t buffer[512];
  for (size_t offset = 0; offset < part->size; offset += sizeof buffer) {
    if (esp_partition_read(part, offset, buffer, sizeof buffer) != ESP_OK) return false;
    for (uint8_t byte : buffer)
      if (byte != 0xff) return false;
  }
  return LittleFS.begin(true, "/littlefs", 4, "spiffs");
}

bool repair_history() {
  // The failure at startup may have been a passing one: then nothing needs erasing
  return LittleFS.begin(false, "/littlefs", 4, "spiffs") || LittleFS.begin(true, "/littlefs", 4, "spiffs");
}

static bool history_restored = false;
static unsigned long history_saved_ms = 0;

namespace {
// Fixed-size rings indexed by UTC interval. A missing or overwritten timestamp is a gap.
// Each interval is recomputed from the 5-minute samples, avoiding averages of averages.
struct Bin {
  uint32_t id = 0;
  air::Readings r;
};
struct Tier {
  int seconds, count;
  const char *path;
  uint32_t written = 0;
};
Tier tiers[] = {{1800, 336, "/week.bin"}, {7200, 360, "/month.bin"}, {86400, 365, "/year.bin"}};

struct SavedNight {
  uint32_t end = 0;
  int start_hour = 0, end_hour = 0;
  float target = 0;
  air::Night report;
};
SavedNight nights[2];

// Changed sleep hours or CO2 limit: the last report can only be redone while the history still
// covers that whole night. Until then keep the full report, shown with the hours and limit it used.
bool keep_night(uint32_t now, int minute) {
  const auto &n = nights[0];
  if (!n.end || n.end > now || now - n.end >= 90000) return false;
  return !air::night_in_history(minute, settings.sleep_start, settings.sleep_end);
}

void archive(const air::History &history, time_t now) {
  static uint32_t tick = 0;
  if (now / 300 == tick) return;
  tick = now / 300;
  for (auto &tier : tiers) {
    uint32_t id = now / tier.seconds - 1;
    if (id == tier.written) continue;
    File f = LittleFS.open(tier.path, LittleFS.exists(tier.path) ? "r+" : "w+");
    if (!f) continue;
    size_t pos = (id % tier.count) * sizeof(Bin);
    Bin bin;
    if (f.seek(pos) && f.read((uint8_t *)&bin, sizeof bin) == sizeof bin && bin.id == id) {
      tier.written = id;
      continue;
    }
    bin.id = id;
    int skip = (now % tier.seconds) / 300;
    bool any = false;
    for (int i = 0; i < air::kMetrics; i++) {
      float total = 0;
      int n = 0;
      for (int j = 1; j <= tier.seconds / 300; j++) {
        float v = history.at((air::Metric)i, j + skip);
        if (std::isfinite(v)) {
          total += v;
          n++;
        }
      }
      bin.r.v[i] = n ? total / n : NAN;
      any |= n > 0;
    }
    if (!any) continue;
    // Commit the timestamp last so a partial write is never accepted as a new bin.
    bin.id = 0;
    if (f.seek(pos) && f.write((uint8_t *)&bin, sizeof bin) == sizeof bin) {
      f.flush();
      if (f.seek(pos) && f.write((uint8_t *)&id, sizeof id) == sizeof id) tier.written = id;
    }
  }
  static bool loaded = false;
  if (!loaded) {
    File file = LittleFS.open("/nights.bin", "r");
    if (file && file.size() == sizeof nights) file.read((uint8_t *)nights, sizeof nights);
    loaded = true;
  }
  tm t;
  localtime_r(&now, &t);
  int minute = t.tm_hour * 60 + t.tm_min;
  uint32_t end = now - t.tm_sec - ((minute - settings.sleep_end * 60 + 1440) % 1440) * 60;
  if (nights[0].end == end && nights[0].start_hour == settings.sleep_start &&
      nights[0].end_hour == settings.sleep_end && nights[0].target == settings.targets.co2)
    return;
  if (keep_night(now, minute)) return;
  auto report = air::overnight(history, minute, settings.sleep_start, settings.sleep_end, settings.targets.co2);
  if (!report.samples) return;
  // A new night, not the same one with other hours (or moved an hour by daylight saving)
  if (end > nights[0].end && end - nights[0].end >= 43200) nights[1] = nights[0];
  nights[0] = {end, settings.sleep_start, settings.sleep_end, settings.targets.co2, report};
  File file = LittleFS.open("/nights.tmp", "w");
  bool ok = file && file.write((const uint8_t *)nights, sizeof nights) == sizeof nights;
  file.close();
  if (ok) LittleFS.rename("/nights.tmp", "/nights.bin");
}
}  // namespace

void night_report(ui::ScreenData &d, time_t now) {
  auto &n = nights[0];
  const int minute = d.local_time.tm_hour * 60 + d.local_time.tm_min;
  d.night_start = d.sleep_start;
  d.night_end = d.sleep_end;
  d.night_target = d.targets.co2;
  const bool same = n.start_hour == d.sleep_start && n.end_hour == d.sleep_end && n.target == d.targets.co2;
  if (n.end <= now && now - n.end < 90000 && (same || keep_night(now, minute))) {
    d.night = n.report;
    d.night_start = n.start_hour;
    d.night_end = n.end_hour;
    d.night_target = n.target;
    if (n.end - nights[1].end >= 82800 && n.end - nights[1].end <= 90000 && nights[1].start_hour == n.start_hour &&
        nights[1].end_hour == n.end_hour)
      d.previous_night = nights[1].report.average();
  } else
    d.night = air::overnight(*d.history, minute, d.sleep_start, d.sleep_end, d.targets.co2);
}

int archive_slots(int interval) {
  for (auto &tier : tiers)
    if (interval == tier.seconds) return tier.count;
  return 0;
}

void read_archive(int interval, uint32_t end, void (*emit)(const air::Readings &)) {
  for (auto &tier : tiers)
    if (interval == tier.seconds) {
      File f = LittleFS.open(tier.path, "r");
      for (int i = tier.count; i > 0; i--) {
        uint32_t id = end / interval - i;
        Bin b;
        if (f && f.seek((id % tier.count) * sizeof(Bin)) && f.read((uint8_t *)&b, sizeof b) == sizeof b && b.id == id)
          emit(b.r);
        else
          emit({});
      }
    }
}

// The history is kept against the clock so it can be carried over a restart: loaded once the
// time server has set the clock, saved every 5 minutes after that. It goes in a file on the
// 3.4 MB data partition: at 10 KB it was too big for the 20 KB settings store (NVS), which needs
// room for the new copy before it drops the old one, so every save after the first failed.
constexpr const char *kHistoryFile = "/history.bin";

static size_t read_history(Preferences &store, bool history_fs, uint8_t *buf, size_t cap) {
  if (history_fs) {
    File f = LittleFS.open(kHistoryFile, "r");
    if (f) {
      const size_t n = f.read(buf, cap);
      f.close();
      return n;
    }
  }
  // Firmware before 1.8 kept it in NVS: use that once, then free the space
  const size_t n = store.getBytes("history", buf, cap);
  if (store.isKey("history")) store.remove("history");
  return n;
}

static bool write_history(bool history_fs, const uint8_t *buf, size_t n) {
  if (!history_fs) return false;
  // Written beside the old copy and renamed over it, so a restart mid-write keeps the old one
  File f = LittleFS.open("/history.tmp", "w");
  if (!f) return false;
  const bool ok = f.write(buf, n) == n;
  f.close();
  return ok && LittleFS.rename("/history.tmp", kHistoryFile);
}

static void save_history_now(air::History &history, bool history_fs, time_t t) {
  static uint8_t buf[air::History::kSaveSize];
  const size_t n = history.save(buf, sizeof buf, (uint32_t)t);
  if (n && !write_history(history_fs, buf, n)) Serial.println("History: could not save to flash");
  history_saved_ms = millis();
}

void keep_history(air::History &history, Preferences &store, bool history_fs, bool force) {
  const time_t t = time(nullptr);
  if (t < 1700000000) return;
  if (!history_restored) {
    history_restored = true;
    static uint8_t buf[air::History::kSaveSize];
    const size_t n = read_history(store, history_fs, buf, sizeof buf);
    if (n && history.restore(buf, n, (uint32_t)t, millis()))
      Serial.println("History restored from flash");
    else if (n)
      Serial.println("History in flash was too old (or from another clock) to use");
    history_saved_ms = millis();
    if (force) save_history_now(history, history_fs, t);
  } else if (force || millis() - history_saved_ms >= air::History::kBucketMs) {
    save_history_now(history, history_fs, t);
  }
  if (history_fs) archive(history, t);
}
