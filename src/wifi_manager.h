#pragma once
#include "screen.h"
#include <Arduino.h>
void network_begin();
void network_changed(bool wifi_changed, bool outdoor_changed);
void network_loop(bool &redraw);
bool in_setup();
void enter_setup(bool manual = true);
void leave_setup();
unsigned long outdoor_age();
void network_snapshot(ui::ScreenData &d);
void setup_instructions(ui::ScreenData &d);
