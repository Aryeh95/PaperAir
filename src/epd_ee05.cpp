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

// High-contrast tone LUT tuned for Good Display GDEQ0426T82 (EE05 4.26") 4-grey glass.
// Measured CIE L* relative to panel white (from seeed_xiao_ee05_testcard, 2026-10-18):
//   0   (Black)      : L* = 15.6
//   0+1 (K + DG)     : L* = 39.1
//   1   (Dark Grey)  : L* = 69.1  (much lighter than its name — keep for areas/dividers, not text)
//   2   (Light Grey) : L* = 81.3
//   3   (White)      : L* = 100.0
//
// PaperAir's UI draws text at grey(0) (v=0), grey(5) (v=85), and grey(6) (v=102), baselines at
// grey(8) (v=136), dividers at grey(12) (v=204), and chart fills at grey(13) (v=221).
// Linear L* quantization mapped grey(5)/grey(6) onto a K+LG checkerboard (L* 46.9), breaking up
// thin 1-2 px strokes and eroding VLW anti-aliased glyph edges. Keeping v <= 130 solid black
// restores crisp, unbroken text and full headline stroke weight while reserving DG/LG for solid
// grain-free dividers, chart fills, and smooth anti-aliased edges.
struct LutEntry {
  uint16_t even_color;
  uint16_t odd_color;
};

LutEntry g_lut[256];
bool g_lut_ready = false;

void build_lut() {
  if (g_lut_ready) return;
  for (int v = 0; v < 256; v++) {
    if (v <= 130) {
      g_lut[v] = {GxEPD_BLACK, GxEPD_BLACK};
    } else if (v <= 168) {
      g_lut[v] = {GxEPD_BLACK, GxEPD_DARKGREY};
    } else if (v <= 210) {
      g_lut[v] = {GxEPD_DARKGREY, GxEPD_DARKGREY};
    } else if (v <= 236) {
      g_lut[v] = {GxEPD_LIGHTGREY, GxEPD_LIGHTGREY};
    } else {
      g_lut[v] = {GxEPD_WHITE, GxEPD_WHITE};
    }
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

void push(const M5Canvas &canvas, bool clean_refresh) {
  build_lut();
  const int w = canvas.width();
  const int h = canvas.height();
  const size_t stride = canvas.bufferLength() / static_cast<size_t>(h);
  const auto *buf = static_cast<const uint8_t *>(canvas.getBuffer());

  if (clean_refresh) {
    // Factory OTP full black -> white flash clears ghosting and resets particle state before 4G.
    epd.epd2.clearScreen(0x00);
    epd.epd2.clearScreen(0xFF);
  }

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

  // Deep-sleep the SSD1677 between updates (reduces idle heat near sensors and forces a fresh
  // _Init_4G() / LUT load on the next update).
  epd.hibernate();
}

}  // namespace epd_ee05

#endif  // BOARD_XIAO_EE05
