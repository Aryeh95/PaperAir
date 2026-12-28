// EE05 4.26" Custom-LUT Greyscale Calibration & Sample UI Test Card.
//
// Renders:
//   - Row 1: 5 solid grey levels (0=K, 1=DG/L3, 4=MG/L2, 2=LG/L1, 3=W) for reflectance measurement
//   - Row 2: All 6 1x1 checkerboard mixes (0+1, 0+2, 0+3, 1+2, 1+3, 2+3) matching measured_426.json
//   - Row 3: Real PaperAir UI elements (headline, hero number, 3-band shaded chart, side plot, dividers,
//            and small-text contrast ladder)
//
// Controls:
//   - KEY2 (GPIO3, left / REFRESH): Clean4G (black->white clean + custom LUT)
//   - KEY3 (GPIO8, right / PAGE)  : Fast4G  (flashless revert -> B&W diff -> custom LUT)
#include <Arduino.h>
#include <M5GFX.h>
#include <esp_heap_caps.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "config.h"
#include "epd_ee05.h"
#include "fonts/fonts.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

constexpr int kW = 800;
constexpr int kH = 480;

// Level encoding for epd_ee05::push_levels:
//   0 = Black (L0), 1 = Dark Gray (L3), 2 = Light Gray (L1), 3 = White (L0), 4 = Mid Gray (L2)
constexpr uint8_t kK  = 0;
constexpr uint8_t kDG = 1;
constexpr uint8_t kLG = 2;
constexpr uint8_t kW0 = 3;
constexpr uint8_t kMG = 4;

M5Canvas canvas;
uint8_t *g_levels = nullptr;
int g_pass = 0;

void fill_rect_lvl(int x0, int y0, int w, int h, uint8_t even_lvl, uint8_t odd_lvl) {
  for (int y = max(0, y0); y < min(kH, y0 + h); y++) {
    uint8_t *row = g_levels + static_cast<size_t>(y) * kW;
    for (int x = max(0, x0); x < min(kW, x0 + w); x++) {
      row[x] = ((x ^ y) & 1) ? odd_lvl : even_lvl;
    }
  }
}

void draw_box_border(int x0, int y0, int w, int h, uint8_t lvl = kK) {
  fill_rect_lvl(x0, y0, w, 1, lvl, lvl);
  fill_rect_lvl(x0, y0 + h - 1, w, 1, lvl, lvl);
  fill_rect_lvl(x0, y0, 1, h, lvl, lvl);
  fill_rect_lvl(x0 + w - 1, y0, 1, h, lvl, lvl);
}

// Rasterize anti-aliased text via M5Canvas onto a white scratch area, then blit into g_levels
// using PaperAir's exact 5-level epd_ee05 quantization (v<=55 K, <=125 DG, <=180 MG, <=236 LG, >236 W)
// or a forced flat shade for contrast-ladder comparison.
void blit_canvas_to_levels(int x0, int y0, int w, int h, int forced_even = -1, int forced_odd = -1) {
  const size_t stride = canvas.bufferLength() / static_cast<size_t>(kH);
  const auto *buf = static_cast<const uint8_t *>(canvas.getBuffer());
  for (int y = max(0, y0); y < min(kH, y0 + h); y++) {
    const uint8_t *src = buf + static_cast<size_t>(y) * stride;
    uint8_t *dst = g_levels + static_cast<size_t>(y) * kW;
    for (int x = max(0, x0); x < min(kW, x0 + w); x++) {
      const uint8_t v = src[x];
      if (v > 236) continue;  // transparent white
      if (forced_even >= 0) {
        if (v <= 125) dst[x] = ((x ^ y) & 1) ? static_cast<uint8_t>(forced_odd) : static_cast<uint8_t>(forced_even);
      } else {
        if (v <= 55)       dst[x] = kK;
        else if (v <= 125) dst[x] = kDG;
        else if (v <= 180) dst[x] = kMG;
        else               dst[x] = kLG;
      }
    }
  }
}

void draw_text(const uint8_t *font, const char *s, int x, int y, textdatum_t datum = textdatum_t::baseline_left,
               int forced_even = -1, int forced_odd = -1) {
  canvas.fillScreen(0xFFFFFF);
  canvas.loadFont(font);
  canvas.setTextColor(0x000000);
  canvas.setTextDatum(datum);
  canvas.drawString(s, x, y);
  canvas.unloadFont();
  blit_canvas_to_levels(0, max(0, y - 80), kW, 110, forced_even, forced_odd);
}

void render_card(bool clean) {
  g_pass++;
  memset(g_levels, kW0, kW * kH);

  // --- Header ---
  char hdr[96];
  snprintf(hdr, sizeof(hdr), "EE05 CUSTOM-LUT TEST CARD  ·  %s #%d  ·  KEY2=CLEAN  KEY3=FAST",
           clean ? "CLEAN" : "FAST", g_pass);
  draw_text(sans_caps, hdr, 20, 22);

  // --- Row 1: 5 Solid Swatches (K, DG/L3, MG/L2, LG/L1, W) ---
  struct SolidPatch { const char *label; uint8_t lvl; };
  const SolidPatch solids[5] = {
      {"0: K (Black)",   kK},
      {"1: DG (L3)",     kDG},
      {"4: MG (L2)",     kMG},
      {"2: LG (L1)",     kLG},
      {"3: W (White)",   kW0},
  };
  const int s_w = 140, s_h = 74, s_gap = 15, s_x0 = 20, s_y0 = 32;
  for (int i = 0; i < 5; i++) {
    const int x = s_x0 + i * (s_w + s_gap);
    fill_rect_lvl(x, s_y0, s_w, s_h, solids[i].lvl, solids[i].lvl);
    draw_box_border(x, s_y0, s_w, s_h, kK);
    draw_text(sans_small, solids[i].label, x + s_w / 2, s_y0 + s_h + 18, textdatum_t::baseline_center);
  }

  // --- Row 2: 6 Checkerboard Mixes (exact measured_426.json keys) ---
  struct MixPatch { const char *label; uint8_t a; uint8_t b; };
  const MixPatch mixes[6] = {
      {"0+1 (K+DG)",  kK,  kDG},
      {"0+2 (K+LG)",  kK,  kLG},
      {"0+3 (K+W)",   kK,  kW0},
      {"1+2 (DG+LG)", kDG, kLG},
      {"1+3 (DG+W)",  kDG, kW0},
      {"2+3 (LG+W)",  kLG, kW0},
  };
  const int m_w = 118, m_h = 62, m_gap = 10, m_x0 = 20, m_y0 = 138;
  for (int i = 0; i < 6; i++) {
    const int x = m_x0 + i * (m_w + m_gap);
    fill_rect_lvl(x, m_y0, m_w, m_h, mixes[i].a, mixes[i].b);
    draw_box_border(x, m_y0, m_w, m_h, kK);
    draw_text(sans_small, mixes[i].label, x + m_w / 2, m_y0 + m_h + 17, textdatum_t::baseline_center);
  }

  // Horizontal separator above UI preview
  fill_rect_lvl(20, 232, 760, 2, kDG, kDG);

  // --- Row 3 Left: Sample PaperAir Headline + Hero + 3-Shade Chart Comparison ---
  draw_text(serif_head, "Open a window.", 24, 266);
  draw_text(sans_body, "CO2 has been building for about 2 hours.", 24, 290, textdatum_t::baseline_left, kDG, kDG);
  draw_text(serif_hero, "1,180", 20, 356);
  draw_text(sans_strong, "ppm CO2", 205, 356);

  // 3-band shaded chart comparison (LG/L1 | MG/L2 | LG+W 2+3)
  const int cx0 = 24, cy0 = 376, cw = 432, ch = 68;
  // Dashed limit line
  for (int xx = cx0; xx < cx0 + cw; xx += 14) {
    fill_rect_lvl(xx, cy0 + 22, min(7, cx0 + cw - xx), 2, kK, kK);
  }
  draw_text(sans_small, "1,000 ppm", cx0, cy0 + 16);

  static int curve_y[cw];
  for (int i = 0; i < cw; i++) {
    const float t = static_cast<float>(i) / (cw - 1);
    const float val = 0.25f + 0.55f * t * t + 0.14f * sinf(t * 9.0f);
    curve_y[i] = cy0 + ch - static_cast<int>(lroundf(val * (ch - 8)));
    const uint8_t fill_a = (i < cw / 3) ? kLG : (i < (2 * cw) / 3 ? kMG : kLG);
    const uint8_t fill_b = (i < cw / 3) ? kLG : (i < (2 * cw) / 3 ? kMG : kW0);
    fill_rect_lvl(cx0 + i, curve_y[i], 1, cy0 + ch - curve_y[i], fill_a, fill_b);
  }
  // 3 px black curve line
  for (int i = 0; i < cw; i++) {
    fill_rect_lvl(cx0 + i, curve_y[i] - 1, 1, 3, kK, kK);
  }
  // Baseline (2 px DG) + end dot
  fill_rect_lvl(cx0, cy0 + ch, cw, 2, kDG, kDG);
  const int dx = cx0 + cw - 1, dy = curve_y[cw - 1];
  for (int yy = -9; yy <= 9; yy++) {
    for (int xx = -9; xx <= 9; xx++) {
      const int d2 = xx * xx + yy * yy;
      if (d2 <= 81 && dx + xx < kW) g_levels[(dy + yy) * kW + (dx + xx)] = (d2 <= 49) ? kK : kW0;
    }
  }
  draw_text(sans_small, "LG (L1)",    cx0 + cw / 6,       cy0 + ch + 20, textdatum_t::baseline_center);
  draw_text(sans_small, "MG (L2)",    cx0 + cw / 2,       cy0 + ch + 20, textdatum_t::baseline_center);
  draw_text(sans_small, "LG+W (2+3)", cx0 + (5 * cw) / 6, cy0 + ch + 20, textdatum_t::baseline_center);

  // --- Row 3 Divider Samples (DG vs MG vs LG) ---
  fill_rect_lvl(478, 246, 2, 220, kDG, kDG);
  fill_rect_lvl(490, 246, 2, 220, kMG, kMG);
  fill_rect_lvl(502, 246, 2, 220, kLG, kLG);

  // --- Row 3 Right: Mini Side Plot + Text Contrast Ladder ---
  const int rx = 522, rw = 254;
  draw_text(sans_caps, "PM2.5", rx, 266);
  draw_text(serif_value, "18.4", rx + rw, 270, textdatum_t::baseline_right);
  const int sy0 = 282, sh = 56;
  for (int i = 0; i < rw; i++) {
    const float t = static_cast<float>(i) / (rw - 1);
    const int py = sy0 + sh - static_cast<int>(lroundf((0.2f + 0.65f * expf(-powf((t - 0.85f) * 3.5f, 2.0f))) * (sh - 6)));
    fill_rect_lvl(rx + i, py, 1, sy0 + sh - py, kLG, kLG);
    fill_rect_lvl(rx + i, py - 1, 1, 2, kK, kK);
  }
  fill_rect_lvl(rx, sy0 + sh, rw, 2, kDG, kDG);

  // Small text contrast ladder (K, K+DG, DG, MG)
  draw_text(sans_caps,  "LABEL CONTRAST LADDER", rx, 368);
  draw_text(sans_small, "0: K (Black)  HCHO 3 ppb · AQI 11", rx, 392, textdatum_t::baseline_left, kK,  kK);
  draw_text(sans_small, "0+1: K+DG     HCHO 3 ppb · AQI 11", rx, 414, textdatum_t::baseline_left, kK,  kDG);
  draw_text(sans_small, "1: DG (L3)    HCHO 3 ppb · AQI 11", rx, 436, textdatum_t::baseline_left, kDG, kDG);
  draw_text(sans_small, "4: MG (L2)    HCHO 3 ppb · AQI 11", rx, 458, textdatum_t::baseline_left, kMG, kMG);

  epd_ee05::push_levels(g_levels, clean ? epd_ee05::RefreshMode::Clean : epd_ee05::RefreshMode::Fast);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(epd_ee05::kPinBtnRefresh, INPUT_PULLUP);
  pinMode(epd_ee05::kPinBtnPage, INPUT_PULLUP);

  epd_ee05::begin(config::kFlipScreen);

  canvas.setColorDepth(lgfx::color_depth_t::grayscale_8bit);
  canvas.setPsram(true);
  canvas.createSprite(kW, kH);
  g_levels = static_cast<uint8_t *>(heap_caps_malloc(kW * kH, MALLOC_CAP_SPIRAM));

  Serial.println("EE05 Custom-LUT Test Card starting (KEY2=Clean4G, KEY3=Fast4G)");
  render_card(true);
}

void loop() {
  static bool last_ref = true, last_page = true;
  const bool ref = digitalRead(epd_ee05::kPinBtnRefresh) == HIGH;
  const bool pg  = digitalRead(epd_ee05::kPinBtnPage) == HIGH;
  if (!ref && last_ref) {
    delay(40);
    if (digitalRead(epd_ee05::kPinBtnRefresh) == LOW) render_card(true);
  }
  if (!pg && last_page) {
    delay(40);
    if (digitalRead(epd_ee05::kPinBtnPage) == LOW) render_card(false);
  }
  last_ref = ref;
  last_page = pg;
  delay(20);
}
