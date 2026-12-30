#pragma once
#include "screen.h"
#include <Arduino.h>
void sensors_begin(bool mounted);
void sensors_storage(bool mounted);  // the file system came up after sensors_begin()
void read_sensors(air::History &history, bool &redraw_now);
void keep_voc_state(bool force = false);
String sen66_status();
const char *sen66_problem();
void sensor_snapshot(ui::ScreenData &d);
