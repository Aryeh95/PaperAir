// Minimal stubs so M5GFX offscreen sprites (M5Canvas) link on desktop without SDL2.
#include <M5GFX.h>

namespace lgfx {
inline namespace v1 {
void delay(unsigned long) {}
unsigned long millis() { return 0; }
void gpio_hi(uint32_t) {}
void gpio_lo(uint32_t) {}
bool gpio_in(uint32_t) { return false; }
void pinMode(int_fast16_t, pin_mode_t) {}
void lgfxPinMode(int_fast16_t, pin_mode_t) {}
Panel_Device::Panel_Device() {}
bool Panel_Device::init(bool) { return false; }
void Panel_Device::initBus() {}
void Panel_Device::releaseBus() {}
void Panel_Device::setBrightness(uint8_t) {}
bool Panel_Device::initTouch() { return false; }
void Panel_Device::setCalibrate(uint16_t *) {}
uint_fast8_t Panel_Device::getTouchRaw(touch_point_t *, uint_fast8_t) { return 0; }
void Panel_Device::init_cs() {}
void Panel_Device::cs_control(bool) {}
void Panel_Device::init_rst() {}
void Panel_Device::rst_control(bool) {}
void Panel_Device::writeCommand(uint32_t, uint_fast8_t) {}
void Panel_Device::writeData(uint32_t, uint_fast8_t) {}
void Panel_Device::initDMA() {}
void Panel_Device::waitDMA() {}
bool Panel_Device::dmaBusy() { return false; }
void Panel_Device::display(uint_fast16_t, uint_fast16_t, uint_fast16_t, uint_fast16_t) {}
void Panel_Device::writeImageARGB(uint_fast16_t, uint_fast16_t, uint_fast16_t, uint_fast16_t, pixelcopy_t *) {}
void Panel_Device::copyRect(uint_fast16_t, uint_fast16_t, uint_fast16_t, uint_fast16_t, uint_fast16_t, uint_fast16_t) {}
}  // namespace v1
}  // namespace lgfx
