#if defined(BOARD_XIAO_EE05)

#include "epd_ee05.h"

#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_4G_4G.h>
#include <esp_heap_caps.h>

#include <cmath>
#include <cstdint>
#include <cstring>

namespace epd_ee05 {
namespace {

using Panel426 = GxEPD2_426_GDEQ0426T82;

// 4 bands of 120 rows (24,000 bytes/band): a full-page 96,000-byte buffer overflows
// GxEPD2_4G's uint16_t fillScreen() loop counter.
GxEPD2_4G_4G<Panel426, Panel426::HEIGHT / 4> epd(Panel426(kPinCs, kPinDc, kPinRst, kPinBusy));

constexpr int kPanelW = Panel426::WIDTH;   // 800
constexpr int kPanelH = Panel426::HEIGHT;  // 480
constexpr size_t kBwBytes = (kPanelW * kPanelH) / 8;  // 48,000 bytes

bool g_flip_screen = false;
bool g_has_frame = false;
uint8_t *g_prev_lvl = nullptr;     // 800x480 physical glass level tracker (0=K, 1=DG, 2=LG, 3=W, 4=MG)
uint8_t *g_plane_a = nullptr;      // 48 KB 1-bit scratch (SSD1677 0x26 RED/OLD RAM)
uint8_t *g_plane_b = nullptr;      // 48 KB 1-bit scratch (SSD1677 0x24 BW/NEW RAM)

// Custom SSD1677 LUTs adapted from open-x4-epaper/community-sdk for GDEQ0426T82 (4.26" 800x480).
// Combining the B&W base pass with all 4 LUT rows gives 5 solid, grain-free grey levels
// (measured via ee05_testcard flatbed scan, rel L* against panel white):
//   0: K  (L0, base Black) : L* =  22.6  -> primary headlines, hero numbers, chart curves, dots
//   1: DG (L3, from Black) : L* =  43.3  -> secondary labels, date bar, sublines, bottom bar
//   4: MG (L2, from Black) : L* =  64.6  -> chart baselines & medium anti-aliased edges
//   2: LG (L1, from White) : L* =  77.8  -> vertical divider & solid pale chart fills
//   3: W  (L0, base White) : L* = 100.0  -> background
const uint8_t kLutGrayscale[112] PROGMEM = {
    // L0 (0,0) untouched black/white
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L1 (0,1) Light Gray from White (01 = VSH1, 7 pulses)
    0x54, 0x54, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L2 (1,0) Mid Gray from Black (10 = VSL, 9 pulses)
    0xAA, 0xA0, 0xA8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L3 (1,1) Dark Gray from Black (10 = VSL, 6 pulses)
    0xA2, 0x22, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L4 (VCOM)
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    // TP/RP groups (12 fast frames total, ~150 ms)
    0x01, 0x01, 0x01, 0x01, 0x00,
    0x01, 0x01, 0x01, 0x01, 0x00,
    0x01, 0x01, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,

    // Frame rate
    0x8F, 0x8F, 0x8F, 0x8F, 0x8F,

    // Voltages: VGH, VSH1, VSH2, VSL, VCOM
    0x17, 0x41, 0xA8, 0x32, 0x30,
    0x00, 0x00,
};

// True strict-0V custom B&W partial LUT for Pass 1 (base saturation):
// Unlike factory OTP Mode 2 (0x3C), L0 (0,0) and L3 (1,1) are strictly 0x00 (0 V), so unchanged
// pixels NEVER drift, while every changed pixel (even MG->DG or DG->MG) is driven to 100% full
// Black or 100% full White before Pass 2 overlays the exact grey level — eliminating mottled holes!
//   L0 (0, 0) : Unchanged pixel -> 0 V (untouched!)
//   L1 (0, 1) : Drive to White  -> 2 frames VSH1 pre-shake + 54 frames VSL (White)
//   L2 (1, 0) : Drive to Black  -> 2 frames VSL pre-shake  + 54 frames VSH1 (Black)
//   L3 (1, 1) : Unchanged pixel -> 0 V (untouched!)
const uint8_t kLutPartialBW[112] PROGMEM = {
    // L0 (0,0) untouched -> strict 0 V
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L1 (0,1) drive to full White (2 frames VSH1 pre-shake + 54 frames VSL)
    0x6A, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x00, 0x00, 0x00,
    // L2 (1,0) drive to full Black (2 frames VSL pre-shake + 54 frames VSH1)
    0x95, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x00, 0x00, 0x00,
    // L3 (1,1) untouched -> strict 0 V
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L4 (VCOM)
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    // TP/RP groups (56 fast frames total, ~550 ms for full B&W saturation & zero ghosting)
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x02, 0x02, 0x02, 0x02, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00,

    // Frame rate
    0x8F, 0x8F, 0x8F, 0x8F, 0x8F,

    // Voltages: VGH, VSH1, VSH2, VSL, VCOM (identical rail to kLutGrayscale)
    0x17, 0x41, 0xA8, 0x32, 0x30,
    0x00, 0x00,
};

bool ensure_buffers() {
  auto alloc = [](uint8_t *&p, size_t n) {
    if (!p) p = static_cast<uint8_t *>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM));
  };
  alloc(g_prev_lvl, kPanelW * kPanelH);
  alloc(g_plane_a, kBwBytes);
  alloc(g_plane_b, kBwBytes);
  return g_prev_lvl && g_plane_a && g_plane_b;
}

// Low-level SSD1677 helpers (16 MHz SPI; spec 20 MHz). Returns false on BUSY timeout.
bool epd_wait_busy(uint32_t timeout_ms = 3000) {
  delay(1);
  const unsigned long t0 = millis();
  while (digitalRead(kPinBusy) == HIGH) {
    if (millis() - t0 > timeout_ms) {
      Serial.println("EPD: BUSY timeout");
      return false;
    }
    delay(1);
  }
  return true;
}

void epd_cmd(uint8_t c) {
  digitalWrite(kPinDc, LOW);
  digitalWrite(kPinCs, LOW);
  SPI.transfer(c);
  digitalWrite(kPinCs, HIGH);
  digitalWrite(kPinDc, HIGH);
}

void epd_data(uint8_t d) {
  digitalWrite(kPinDc, HIGH);
  digitalWrite(kPinCs, LOW);
  SPI.transfer(d);
  digitalWrite(kPinCs, HIGH);
}

void epd_write_ram(uint8_t cmd_byte, const uint8_t *buf, size_t len) {
  epd_cmd(cmd_byte);
  digitalWrite(kPinDc, HIGH);
  digitalWrite(kPinCs, LOW);
  SPI.writeBytes(buf, len);
  digitalWrite(kPinCs, HIGH);
}

void epd_set_full_ram_area() {
  epd_cmd(0x11);  // X increment, Y decrement (reversed gates on GDEQ0426T82)
  epd_data(0x01);
  epd_cmd(0x44);
  epd_data(0x00);
  epd_data(0x00);
  epd_data((kPanelW - 1) & 0xFF);
  epd_data((kPanelW - 1) >> 8);
  epd_cmd(0x45);
  epd_data((kPanelH - 1) & 0xFF);
  epd_data((kPanelH - 1) >> 8);
  epd_data(0x00);
  epd_data(0x00);
  epd_cmd(0x4E);
  epd_data(0x00);
  epd_data(0x00);
  epd_cmd(0x4F);
  epd_data((kPanelH - 1) & 0xFF);
  epd_data((kPanelH - 1) >> 8);
}

void epd_load_custom_lut(const uint8_t *lut) {
  epd_cmd(0x32);
  digitalWrite(kPinDc, HIGH);
  digitalWrite(kPinCs, LOW);
  for (int i = 0; i < 105; i++) SPI.transfer(pgm_read_byte(&lut[i]));
  digitalWrite(kPinCs, HIGH);

  epd_cmd(0x03);  // VGH
  epd_data(pgm_read_byte(&lut[105]));
  epd_cmd(0x04);  // VSH1, VSH2, VSL
  epd_data(pgm_read_byte(&lut[106]));
  epd_data(pgm_read_byte(&lut[107]));
  epd_data(pgm_read_byte(&lut[108]));
  epd_cmd(0x2C);  // VCOM
  epd_data(pgm_read_byte(&lut[109]));
}

bool epd_wake_and_init_silent() {
  digitalWrite(kPinRst, HIGH);
  delay(2);
  digitalWrite(kPinRst, LOW);
  delay(10);
  digitalWrite(kPinRst, HIGH);
  delay(10);

  SPI.beginTransaction(SPISettings(16000000, MSBFIRST, SPI_MODE0));
  epd_cmd(0x12);  // SWRESET
  delay(10);
  bool ok = epd_wait_busy();

  epd_cmd(0x0C);  // Booster soft start
  epd_data(0xAE);
  epd_data(0xC7);
  epd_data(0xC3);
  epd_data(0xC0);
  epd_data(0x80);

  epd_cmd(0x01);  // Driver output control
  epd_data((kPanelH - 1) & 0xFF);
  epd_data((kPanelH - 1) >> 8);
  epd_data(0x02);

  epd_cmd(0x3C);  // Floating (Hi-Z) border so border never flashes during partial/custom updates
  epd_data(0x80);

  epd_cmd(0x18);  // Internal temperature sensor
  epd_data(0x80);

  epd_set_full_ram_area();

  // Power on clock + analog rails once for all passes in this update
  epd_cmd(0x22);
  epd_data(0xC0);
  epd_cmd(0x20);
  ok = epd_wait_busy() && ok;
  return ok;
}

bool epd_power_off_and_sleep() {
  epd_cmd(0x22);
  epd_data(0x83);
  epd_cmd(0x20);
  const bool ok = epd_wait_busy();
  epd_cmd(0x10);  // Deep sleep (keeps GxEPD2's _hibernating = true in sync!)
  epd_data(0x01);
  SPI.endTransaction();
  return ok;
}

inline uint8_t quantize_5g(uint8_t v) {
  if (v <= 55)  return 0;  // K  (L0, base Black, L*=22.6)
  if (v <= 125) return 1;  // DG (L3, from Black, L*=43.3)
  if (v <= 180) return 4;  // MG (L2, from Black, L*=64.6)
  if (v <= 236) return 2;  // LG (L1, from White, L*=77.8)
  return 3;                // W  (L0, base White, L*=100.0)
}

inline void level_to_bits(uint8_t lvl, bool &bw, bool &lsb, bool &msb) {
  switch (lvl) {
    case 0: bw = false; lsb = false; msb = false; break;  // K  (L0)
    case 1: bw = false; lsb = true;  msb = true;  break;  // DG (L3)
    case 2: bw = true;  lsb = true;  msb = false; break;  // LG (L1)
    case 4: bw = false; lsb = false; msb = true;  break;  // MG (L2)
    default: bw = true; lsb = false; msb = false; break;  // W  (L0)
  }
}

// 2-pass diff-only flashless (~0.75 s) 5-level greyscale update:
//   - Unchanged pixels (new_l == old_l) receive strict 0 V in BOTH passes -> zero drift or fading.
//   - Every changed pixel (new_l != old_l) is first driven to 100% full Black (for K/DG/MG) or
//     100% full White (for W/LG) in Pass 1 (even across MG<->DG or LG<->W transitions!), and then
//     Pass 2 pulses ONLY changed grey pixels to their exact DG/MG/LG shade from a saturated rail.
template <typename LevelGetter>
bool push_custom_5g_impl(LevelGetter get_new_lvl, bool from_clean_white, const char *tag) {
  if (!ensure_buffers()) return false;

  if (from_clean_white || !g_has_frame) {
    memset(g_prev_lvl, 3, kPanelW * kPanelH);  // glass was cleaned to White (3)
  }

  // Pass 1 prep: drive EVERY changed pixel to 100% full Black (1->0) or 100% full White (0->1);
  // keep every unchanged pixel at (0->0) = strict 0 V!
  bool any_new_gray = false;
  size_t changed_px = 0;

  for (int ny = 0; ny < kPanelH; ny++) {
    const int cy = g_flip_screen ? (kPanelH - 1 - ny) : ny;
    const size_t row_byte = static_cast<size_t>(ny) * (kPanelW / 8);
    const size_t prev_row_off = static_cast<size_t>(cy) * kPanelW;

    for (int bx = 0; bx < kPanelW / 8; bx++) {
      uint8_t red_b = 0, bw_b = 0;
      const int nx_base = bx * 8;
      for (int bit = 0; bit < 8; bit++) {
        const int nx = nx_base + bit;
        const int cx = g_flip_screen ? (kPanelW - 1 - nx) : nx;
        const uint8_t old_l = g_prev_lvl[prev_row_off + cx];
        const uint8_t new_l = get_new_lvl(cx, cy);

        bool r_bit = false, b_bit = false;  // (0,0) = L0 = strict 0 V (unchanged)
        if (new_l != old_l) {
          changed_px++;
          bool new_bw, new_lsb, new_msb;
          level_to_bits(new_l, new_bw, new_lsb, new_msb);
          if (new_bw) {
            // New base is White (W or LG): L1 (RED=0, BW=1) drives 100% full White
            r_bit = false;
            b_bit = true;
          } else {
            // New base is Black (K, DG, or MG): L2 (RED=1, BW=0) drives 100% full Black
            r_bit = true;
            b_bit = false;
          }
          if (new_lsb || new_msb) any_new_gray = true;
        }
        red_b = static_cast<uint8_t>((red_b << 1) | (r_bit ? 1 : 0));
        bw_b  = static_cast<uint8_t>((bw_b  << 1) | (b_bit ? 1 : 0));
      }
      g_plane_a[row_byte + bx] = red_b;
      g_plane_b[row_byte + bx] = bw_b;
    }
  }

  if (changed_px == 0 && !from_clean_white) return true;

  const unsigned long t0 = millis();
  bool ok = epd_wake_and_init_silent();

  // Pass 1: Strict-0V full-saturation B&W base pass on changed pixels only
  if (ok && changed_px > 0) {
    epd_set_full_ram_area();
    epd_write_ram(0x26, g_plane_a, kBwBytes);
    epd_write_ram(0x24, g_plane_b, kBwBytes);
    epd_load_custom_lut(kLutPartialBW);
    epd_cmd(0x21);
    epd_data(0x00);
    epd_data(0x00);
    epd_cmd(0x22);
    epd_data(0x0C);
    epd_cmd(0x20);
    ok = epd_wait_busy() && ok;
  }

  // Pass 2: Overlay exact grey level (DG/MG/LG) ONLY on changed grey pixels
  if (ok && any_new_gray) {
    for (int ny = 0; ny < kPanelH; ny++) {
      const int cy = g_flip_screen ? (kPanelH - 1 - ny) : ny;
      const size_t row_byte = static_cast<size_t>(ny) * (kPanelW / 8);
      const size_t prev_row_off = static_cast<size_t>(cy) * kPanelW;
      for (int bx = 0; bx < kPanelW / 8; bx++) {
        uint8_t n_msb_b = 0, n_lsb_b = 0;
        const int nx_base = bx * 8;
        for (int bit = 0; bit < 8; bit++) {
          const int nx = nx_base + bit;
          const int cx = g_flip_screen ? (kPanelW - 1 - nx) : nx;
          const uint8_t old_l = g_prev_lvl[prev_row_off + cx];
          const uint8_t new_l = get_new_lvl(cx, cy);
          bool lsb = false, msb = false, bw_unused = false;
          if (new_l != old_l) level_to_bits(new_l, bw_unused, lsb, msb);
          n_msb_b = static_cast<uint8_t>((n_msb_b << 1) | (msb ? 1 : 0));
          n_lsb_b = static_cast<uint8_t>((n_lsb_b << 1) | (lsb ? 1 : 0));
        }
        g_plane_a[row_byte + bx] = n_msb_b;  // 0x26 RED = MSB
        g_plane_b[row_byte + bx] = n_lsb_b;  // 0x24 BW  = LSB
      }
    }
    epd_set_full_ram_area();
    epd_write_ram(0x26, g_plane_a, kBwBytes);
    epd_write_ram(0x24, g_plane_b, kBwBytes);
    epd_load_custom_lut(kLutGrayscale);
    epd_cmd(0x21);
    epd_data(0x00);
    epd_data(0x00);
    epd_cmd(0x22);
    epd_data(0x0C);
    epd_cmd(0x20);
    ok = epd_wait_busy() && ok;
  }

  ok = epd_power_off_and_sleep() && ok;

  if (!ok) {
    // Panel timed out mid-update: invalidate tracked state so the next push forces a Clean refresh.
    g_has_frame = false;
    Serial.printf("%s: TIMEOUT after %lu ms — next update will force Clean\n", tag, millis() - t0);
    return false;
  }

  // Commit new physical glass state
  for (int cy = 0; cy < kPanelH; cy++) {
    uint8_t *dst = g_prev_lvl + static_cast<size_t>(cy) * kPanelW;
    for (int cx = 0; cx < kPanelW; cx++) dst[cx] = get_new_lvl(cx, cy);
  }
  g_has_frame = true;

  Serial.printf("%s: %s (%lu ms, %u px, gray=%d)\n", tag,
                from_clean_white ? "clean + 5G" : "fast 5G", millis() - t0,
                static_cast<unsigned>(changed_px), any_new_gray);
  return true;
}

}  // namespace

void begin(bool flip_screen) {
  // In the EE05 enclosure (buttons on top, USB-C on left, FPC on right), native panel scan
  // orientation is right-side-up when config::kFlipScreen is true (matching the PaperDIY enclosure).
  g_flip_screen = !flip_screen;
  ensure_buffers();

  pinMode(kPinPwr, OUTPUT);
  digitalWrite(kPinPwr, HIGH);
  delay(20);

  SPI.end();
  SPI.begin(kPinSck, kPinMiso, kPinMosi, kPinCs);

  epd.init(115200, false, 10, false, SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));
  epd.setRotation(g_flip_screen ? 2 : 0);
}

void push(const M5Canvas &canvas, RefreshMode mode) {
  if (canvas.width() != kPanelW || canvas.height() != kPanelH) return;
  const size_t stride = canvas.bufferLength() / static_cast<size_t>(kPanelH);
  const auto *buf = static_cast<const uint8_t *>(canvas.getBuffer());

  const bool clean = (mode == RefreshMode::Clean || !g_has_frame);
  if (clean) {
    epd.epd2.clearScreen(0x00);
    epd.epd2.clearScreen(0xFF);
    epd.hibernate();
  }

  push_custom_5g_impl([buf, stride](int cx, int cy) {
    return quantize_5g(buf[static_cast<size_t>(cy) * stride + cx]);
  }, clean, "Display");
}

void push_levels(const uint8_t *levels, RefreshMode mode) {
  if (!levels) return;
  const bool clean = (mode == RefreshMode::Clean || !g_has_frame);
  if (clean) {
    epd.epd2.clearScreen(0x00);
    epd.epd2.clearScreen(0xFF);
    epd.hibernate();
  }

  push_custom_5g_impl([levels](int cx, int cy) {
    return levels[static_cast<size_t>(cy) * kPanelW + cx];
  }, clean, "TestCard");
}

}  // namespace epd_ee05

#endif  // BOARD_XIAO_EE05
