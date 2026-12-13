#if defined(BOARD_XIAO_EE05)

#include "epd_ee05.h"

#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_4G_4G.h>

#include <cmath>
#include <cstdint>

namespace epd_ee05 {
namespace {

using Panel426 = GxEPD2_426_GDEQ0426T82;

// 4 bands of 120 rows (24,000 bytes/band): a full-page 96,000-byte buffer overflows
// GxEPD2_4G's uint16_t fillScreen() loop counter.
GxEPD2_4G_4G<Panel426, Panel426::HEIGHT / 4> epd(Panel426(kPinCs, kPinDc, kPinRst, kPinBusy));

// Measured reflectances (linear RGB from seeed_xiao_ee05_testcard, 2026-10-18)
// converted to CIE L* relative to panel white level[3] = (0.65487, 0.69582, 0.67452):
//   0   (Black)      : Y = 0.01395 -> L* = 15.6
//   0+1 (K + DG)     : Y = 0.07368 -> L* = 39.1
//   0+2 (K + LG)     : Y = 0.10935 -> L* = 46.9
//   1   (Dark Grey)  : Y = 0.27081 -> L* = 69.1
//   1+2 (DG + LG)    : Y = 0.32346 -> L* = 74.3
//   2   (Light Grey) : Y = 0.40472 -> L* = 81.3
//   1+3 (DG + W)     : Y = 0.51370 -> L* = 89.3
//   2+3 (LG + W)     : Y = 0.56258 -> L* = 92.6
//   3   (White)      : Y = 0.68592 -> L* = 100.0
// (0+3 is omitted because its L* = 67.5 is nearly identical to solid Dark Grey L* = 69.1
//  without the checkerboard grain.)
struct Tone {
  float lstar;
  uint16_t even_color;
  uint16_t odd_color;
};

constexpr Tone kTones[] = {
    {15.6f,  GxEPD_BLACK,     GxEPD_BLACK},      // 0
    {39.1f,  GxEPD_BLACK,     GxEPD_DARKGREY},   // 0+1
    {46.9f,  GxEPD_BLACK,     GxEPD_LIGHTGREY},  // 0+2
    {69.1f,  GxEPD_DARKGREY,  GxEPD_DARKGREY},   // 1
    {74.3f,  GxEPD_DARKGREY,  GxEPD_LIGHTGREY},  // 1+2
    {81.3f,  GxEPD_LIGHTGREY, GxEPD_LIGHTGREY},  // 2
    {89.3f,  GxEPD_DARKGREY,  GxEPD_WHITE},      // 1+3
    {92.6f,  GxEPD_LIGHTGREY, GxEPD_WHITE},      // 2+3
    {100.0f, GxEPD_WHITE,     GxEPD_WHITE},      // 3
};

struct LutEntry {
  uint16_t even_color;
  uint16_t odd_color;
};

LutEntry g_lut[256];
bool g_lut_ready = false;

void build_lut() {
  if (g_lut_ready) return;
  constexpr float kLMin = 15.6f;
  constexpr float kLMax = 100.0f;
  constexpr int kNumTones = sizeof(kTones) / sizeof(kTones[0]);

  for (int v = 0; v < 256; v++) {
    // Map 8-bit perceptual grey (0=black .. 255=white) linearly into the panel's L* gamut
    const float target = kLMin + (static_cast<float>(v) / 255.0f) * (kLMax - kLMin);
    int best = 0;
    float best_err = std::fabs(target - kTones[0].lstar);
    for (int i = 1; i < kNumTones; i++) {
      const float err = std::fabs(target - kTones[i].lstar);
      if (err < best_err) {
        best_err = err;
        best = i;
      }
    }
    g_lut[v] = {kTones[best].even_color, kTones[best].odd_color};
  }
  g_lut_ready = true;
}

}  // namespace

void begin(bool flip_screen) {
  build_lut();

  pinMode(kPinPwr, OUTPUT);
  digitalWrite(kPinPwr, HIGH);
  delay(20);

  SPI.end();
  SPI.begin(kPinSck, kPinMiso, kPinMosi, kPinCs);

  // Not "initial": that would wipe the panel white with a full refresh of its own before the
  // first picture. A full refresh doesn't depend on what the panel showed before.
  epd.init(115200, false, 10, false, SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));
  // On EE05, rotation 2 puts row 0 at the top with the FPC on the right (matching weathergov-epd).
  epd.setRotation(flip_screen ? 2 : 0);
}

void push(const M5Canvas &canvas, bool /*clean_refresh*/) {
  build_lut();
  const int w = canvas.width();
  const int h = canvas.height();
  const size_t stride = canvas.bufferLength() / static_cast<size_t>(h);
  const auto *buf = static_cast<const uint8_t *>(canvas.getBuffer());

  // GxEPD2_4G_4G always executes a full 4-grey waveform refresh across its 4 bands,
  // which naturally clears ghosting on GDEQ0426T82 (~4 s).
  epd.setFullWindow();
  epd.firstPage();
  do {
    for (int y = 0; y < h; y++) {
      const uint8_t *row = buf + static_cast<size_t>(y) * stride;
      for (int x = 0; x < w; x++) {
        const LutEntry &e = g_lut[row[x]];
        epd.drawPixel(x, y, ((x ^ y) & 1) ? e.odd_color : e.even_color);
      }
    }
  } while (epd.nextPage());
}

}  // namespace epd_ee05

#endif  // BOARD_XIAO_EE05
