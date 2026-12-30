#pragma once
#include "screen.h"
#include <Arduino.h>
void setup_display();
void update_screen(ui::ScreenData (*screen_data)(), bool &redraw_now, bool &clean_now);
