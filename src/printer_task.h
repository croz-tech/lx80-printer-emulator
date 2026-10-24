// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// The emulator task: consumes the parallel-port buffer, runs the LX-80
// interpreter and stores each print job as image pages / text / raw data.
#pragma once
#include <Arduino.h>

namespace printer {

// A snapshot for the web page's status display.
struct Status {
    bool jobActive;
    uint32_t jobNumber;     // current or last job
    uint32_t jobBytes;      // bytes received in that job
    uint16_t jobPages;      // page images saved in that job so far
    uint32_t jobsCompleted; // since boot
    bool storageFull;       // waiting for flash space (the computer sees paper out)
};

void begin();               // creates the emulator and starts the task on core 1
Status status();
void requestEndJob();       // finish the current job now instead of after the idle timeout
void applySettings();       // DIP switches take effect at the next reset/job
// True if `name` (a file in PRINTS_DIR) belongs to the job being written.
bool fileInUse(const String& name);

}  // namespace printer
