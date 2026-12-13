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

// I2C on EE05 extension port / XIAO D4 & D5
constexpr uint8_t kPinSda  = 5;
constexpr uint8_t kPinScl  = 6;

// Accessible top-edge user buttons on EE05 (+Y edge, active LOW with external 10k pull-ups)
constexpr uint8_t kPinBtnRefresh = 3;  // KEY2 (left top button)  -> Refresh (hold 3s = Setup AP)
constexpr uint8_t kPinBtnPage    = 8;  // KEY3 (right top button) -> Next Page (Main <-> Trends)

// Initialize panel power, SPI bus, and GxEPD2_4G controller.
void begin(bool flip_screen);

// Push an 800x480 8-bit greyscale M5Canvas to the 4.26" GDEQ0426T82 panel using
// perceptually calibrated 9-tone (4 native greys + 5 measured checkerboard mixes) dithering.
void push(const M5Canvas &canvas, bool clean_refresh);

}  // namespace epd_ee05

#endif  // BOARD_XIAO_EE05
