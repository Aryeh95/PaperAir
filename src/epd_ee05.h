#pragma once
#if defined(BOARD_XIAO_EE05)

#include <M5GFX.h>

namespace epd_ee05 {

// Seeed Studio XIAO ePaper Display Board EE05 (V1.0 schematic)
constexpr uint8_t kPinBusy = 4;
constexpr uint8_t kPinCs   = 44;  // UART0 RX
constexpr uint8_t kPinRst  = 38;
constexpr uint8_t kPinDc   = 10;
constexpr uint8_t kPinSck  = 7;
constexpr int8_t  kPinMiso = -1;  // GPIO8 is KEY3 on EE05
constexpr uint8_t kPinMosi = 9;
constexpr uint8_t kPinPwr  = 43;  // Panel & extension 3V3 load switch

// Sensor I2C + LDO enable.
// Default: PaperAir EE05 B2B Sensor Carrier (hardware/ee05_sensor_board/) on the XIAO 30-pin B2B port.
// Add -DEE05_EXT_I2C to build_flags if wiring sensors to the EE05 D4/D5 extension header instead.
#if defined(EE05_EXT_I2C)
constexpr uint8_t kPinSda    = 5;
constexpr uint8_t kPinScl    = 6;
constexpr int8_t  kPinSensEn = -1;
#else
constexpr uint8_t kPinSda    = 17;
constexpr uint8_t kPinScl    = 18;
constexpr int8_t  kPinSensEn = 16;  // Carrier U1 3.3 V LDO enable (100k pull-up on PCB; active HIGH)
#endif

// Accessible top-edge user buttons on EE05 (+Y edge, active LOW with external 10k pull-ups)
constexpr uint8_t kPinBtnRefresh = 3;  // KEY2 (left top button)  -> Refresh (hold 3s = Setup AP)
constexpr uint8_t kPinBtnPage    = 8;  // KEY3 (right top button) -> Next Page (Main <-> Trends)

enum class RefreshMode {
  Fast,   // Flashless (~0.9 s) custom-LUT 5-level greyscale update (B&W base, then grey overlay, changed pixels only)
  Clean,  // Factory black -> white clean + custom-LUT 5-level greyscale draw (clears ghosting)
};

// Initialize panel power, SPI bus, and GxEPD2_4G controller.
void begin(bool flip_screen);

// Push an 800x480 8-bit greyscale M5Canvas to the 4.26" GDEQ0426T82 panel.
void push(const M5Canvas &canvas, RefreshMode mode);

// Push a raw 800x480 level map directly through the custom-LUT pipeline (for calibration test cards):
//   0 = Black (L0), 1 = Dark Gray (L3), 2 = Light Gray (L1), 3 = White (L0), 4 = Mid Gray (L2).
void push_levels(const uint8_t *levels, RefreshMode mode);

}  // namespace epd_ee05

#endif  // BOARD_XIAO_EE05
