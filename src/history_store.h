#pragma once
#include <Preferences.h>
#include "screen.h"

bool mount_history();
bool repair_history();  // mounts the file system, erasing it only if it still can't be mounted
void keep_history(air::History &, Preferences &, bool, bool force = false);
void night_report(ui::ScreenData &, time_t);
int archive_slots(int interval);
void read_archive(int interval, uint32_t end, void (*emit)(const air::Readings &));
