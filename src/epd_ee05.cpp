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

bool g_flip_screen = true;
bool g_has_frame = false;
uint8_t *g_prev_lvl = nullptr;     // 800x480 physical glass level tracker (0=K, 1=DG, 2=LG, 3=W, 4=MG)
uint8_t *g_bw_prev = nullptr;      // 48 KB 1-bit base B&W image currently on the glass
uint8_t *g_bw_curr = nullptr;      // 48 KB 1-bit scratch buffer for new B&W image
uint8_t *g_gray_lsb = nullptr;     // 48 KB 1-bit scratch for grayscale LSB plane (SSD1677 0x24)
uint8_t *g_gray_msb = nullptr;     // 48 KB 1-bit scratch for grayscale MSB plane (SSD1677 0x26)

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

// Inverse LUT: returns ONLY grey pixels back to their exact B&W base state (L1->White, L3->Black)
// before the next differential B&W partial update, leaving L0 (Black/White) completely untouched.
const uint8_t kLutGrayscaleRevert[112] PROGMEM = {
    // L0 (0,0) untouched black/white
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L1 (0,1) Light Gray -> push back to White (10 = VSL)
    0xA8, 0xA8, 0xA8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L2 (1,0) Mid Gray -> push back to Black (01 = VSH1)
    0x54, 0x54, 0x54, 0x54, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L3 (1,1) Dark Gray -> push firmly back to Black (01 = VSH1, full strength)
    0x54, 0x54, 0x54, 0x54, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    // L4 (VCOM)
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    // TP/RP groups
    0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x00,
    0x01, 0x01, 0x01, 0x01, 0x00,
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

bool ensure_buffers() {
  auto alloc = [](uint8_t *&p, size_t n) {
    if (!p) p = static_cast<uint8_t *>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM));
  };
  alloc(g_prev_lvl, kPanelW * kPanelH);
  alloc(g_bw_prev, kBwBytes);
  alloc(g_bw_curr, kBwBytes);
  alloc(g_gray_lsb, kBwBytes);
  alloc(g_gray_msb, kBwBytes);
  return g_prev_lvl && g_bw_prev && g_bw_curr && g_gray_lsb && g_gray_msb;
}

// Low-level SSD1677 helpers (16 MHz SPI; spec 20 MHz).
void epd_wait_busy(uint32_t timeout_ms = 3000) {
  delay(1);
  const unsigned long t0 = millis();
  while (digitalRead(kPinBusy) == HIGH) {
    if (millis() - t0 > timeout_ms) {
      Serial.println("EPD: BUSY timeout");
      break;
    }
    delay(1);
  }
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

void epd_wake_and_init_silent() {
  digitalWrite(kPinRst, HIGH);
  delay(2);
  digitalWrite(kPinRst, LOW);
  delay(10);
  digitalWrite(kPinRst, HIGH);
  delay(10);

  SPI.beginTransaction(SPISettings(16000000, MSBFIRST, SPI_MODE0));
  epd_cmd(0x12);  // SWRESET
  delay(10);
  epd_wait_busy();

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
  epd_wait_busy();
}

void epd_power_off_and_sleep() {
  epd_cmd(0x22);
  epd_data(0x83);
  epd_cmd(0x20);
  epd_wait_busy();
  epd_cmd(0x10);  // Deep sleep (keeps GxEPD2's _hibernating = true in sync!)
  epd_data(0x01);
  SPI.endTransaction();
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

// Diff-only flashless (~0.8 s) 5-level greyscale update with ZERO cumulative drift:
//   Unchanged pixels (new_lvl == old_lvl) get L0=(0,0)=0 V in Pass 1, Pass 2, and Pass 3,
//   so untouched grey text, dividers, and chart fills NEVER fade across consecutive updates.
//   Only pixels whose level actually changed are reverted (Pass 1), B&W-diffed (Pass 2),
//   and overlaid with their new grey shade (Pass 3).
template <typename LevelGetter>
bool push_custom_5g_impl(LevelGetter get_new_lvl, bool from_clean_white, const char *tag) {
  if (!ensure_buffers()) return false;

  if (from_clean_white || !g_has_frame) {
    memset(g_prev_lvl, 3, kPanelW * kPanelH);  // glass was cleaned to White (3)
    memset(g_bw_prev, 0xFF, kBwBytes);
  }

  // Pass 1 prep: build revert planes ONLY for pixels that were grey AND are changing!
  bool any_revert = false;
  bool any_bw_change = false;
  bool any_new_gray = false;
  size_t changed_px = 0;

  for (int ny = 0; ny < kPanelH; ny++) {
    const int cy = g_flip_screen ? (kPanelH - 1 - ny) : ny;
    const size_t row_byte = static_cast<size_t>(ny) * (kPanelW / 8);
    const size_t prev_row_off = static_cast<size_t>(cy) * kPanelW;

    for (int bx = 0; bx < kPanelW / 8; bx++) {
      uint8_t rev_lsb_b = 0, rev_msb_b = 0, bw_b = 0;
      const int nx_base = bx * 8;
      for (int bit = 0; bit < 8; bit++) {
        const int nx = nx_base + bit;
        const int cx = g_flip_screen ? (kPanelW - 1 - nx) : nx;
        const uint8_t old_l = g_prev_lvl[prev_row_off + cx];
        const uint8_t new_l = get_new_lvl(cx, cy);

        bool old_bw, old_lsb, old_msb;
        bool new_bw, new_lsb, new_msb;
        level_to_bits(old_l, old_bw, old_lsb, old_msb);
        level_to_bits(new_l, new_bw, new_lsb, new_msb);

        bool r_lsb = false, r_msb = false;
        if (new_l != old_l) {
          changed_px++;
          if (old_lsb || old_msb) {
            r_lsb = old_lsb;
            r_msb = old_msb;
            any_revert = true;
          }
          if (new_bw != old_bw) any_bw_change = true;
          if (new_lsb || new_msb) any_new_gray = true;
        }
        rev_lsb_b = static_cast<uint8_t>((rev_lsb_b << 1) | (r_lsb ? 1 : 0));
        rev_msb_b = static_cast<uint8_t>((rev_msb_b << 1) | (r_msb ? 1 : 0));
        bw_b      = static_cast<uint8_t>((bw_b      << 1) | (new_bw ? 1 : 0));
      }
      g_gray_lsb[row_byte + bx] = rev_lsb_b;
      g_gray_msb[row_byte + bx] = rev_msb_b;
      g_bw_curr[row_byte + bx]  = bw_b;
    }
  }

  if (changed_px == 0 && !from_clean_white) return true;

  const unsigned long t0 = millis();
  epd_wake_and_init_silent();

  // Pass 1: Revert ONLY changed grey pixels back to their base B&W state
  if (any_revert) {
    epd_set_full_ram_area();
    epd_write_ram(0x24, g_gray_lsb, kBwBytes);
    epd_write_ram(0x26, g_gray_msb, kBwBytes);
    epd_load_custom_lut(kLutGrayscaleRevert);
    epd_cmd(0x21);
    epd_data(0x00);
    epd_data(0x00);
    epd_cmd(0x22);
    epd_data(0x0C);
    epd_cmd(0x20);
    epd_wait_busy();
  }

  // Pass 2: Flashless B&W diff (only if any pixel changed its base B&W polarity)
  if (any_bw_change) {
    epd_set_full_ram_area();
    epd_write_ram(0x26, g_bw_prev, kBwBytes);
    epd_write_ram(0x24, g_bw_curr, kBwBytes);
    epd_cmd(0x21);
    epd_data(0x00);
    epd_data(0x00);
    epd_cmd(0x22);
    epd_data(0x3C);
    epd_cmd(0x20);
    epd_wait_busy();
  }

  // Pass 3: Overlay new greyscale ONLY on pixels that changed to a grey level
  if (any_new_gray) {
    for (int ny = 0; ny < kPanelH; ny++) {
      const int cy = g_flip_screen ? (kPanelH - 1 - ny) : ny;
      const size_t row_byte = static_cast<size_t>(ny) * (kPanelW / 8);
      const size_t prev_row_off = static_cast<size_t>(cy) * kPanelW;
      for (int bx = 0; bx < kPanelW / 8; bx++) {
        uint8_t n_lsb_b = 0, n_msb_b = 0;
        const int nx_base = bx * 8;
        for (int bit = 0; bit < 8; bit++) {
          const int nx = nx_base + bit;
          const int cx = g_flip_screen ? (kPanelW - 1 - nx) : nx;
          const uint8_t old_l = g_prev_lvl[prev_row_off + cx];
          const uint8_t new_l = get_new_lvl(cx, cy);
          bool lsb = false, msb = false, bw_unused = false;
          if (new_l != old_l) level_to_bits(new_l, bw_unused, lsb, msb);
          n_lsb_b = static_cast<uint8_t>((n_lsb_b << 1) | (lsb ? 1 : 0));
          n_msb_b = static_cast<uint8_t>((n_msb_b << 1) | (msb ? 1 : 0));
        }
        g_gray_lsb[row_byte + bx] = n_lsb_b;
        g_gray_msb[row_byte + bx] = n_msb_b;
      }
    }
    epd_set_full_ram_area();
    epd_write_ram(0x24, g_gray_lsb, kBwBytes);
    epd_write_ram(0x26, g_gray_msb, kBwBytes);
    epd_load_custom_lut(kLutGrayscale);
    epd_cmd(0x21);
    epd_data(0x00);
    epd_data(0x00);
    epd_cmd(0x22);
    epd_data(0x0C);
    epd_cmd(0x20);
    epd_wait_busy();
  }

  epd_power_off_and_sleep();

  // Commit new physical glass state
  for (int cy = 0; cy < kPanelH; cy++) {
    uint8_t *dst = g_prev_lvl + static_cast<size_t>(cy) * kPanelW;
    for (int cx = 0; cx < kPanelW; cx++) dst[cx] = get_new_lvl(cx, cy);
  }
  memcpy(g_bw_prev, g_bw_curr, kBwBytes);
  g_has_frame = true;

  Serial.printf("%s: %s (%lu ms, %u px, rev=%d bw=%d gray=%d)\n", tag,
                from_clean_white ? "clean + 5G" : "fast 5G", millis() - t0,
                static_cast<unsigned>(changed_px), any_revert, any_bw_change, any_new_gray);
  return true;
}

}  // namespace

void begin(bool flip_screen) {
  g_flip_screen = flip_screen;
  ensure_buffers();

  pinMode(kPinPwr, OUTPUT);
  digitalWrite(kPinPwr, HIGH);
  delay(20);

  SPI.end();
  SPI.begin(kPinSck, kPinMiso, kPinMosi, kPinCs);

  epd.init(115200, false, 10, false, SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));
  epd.setRotation(flip_screen ? 2 : 0);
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
