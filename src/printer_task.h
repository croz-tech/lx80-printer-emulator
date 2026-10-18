// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// The emulator task: consumes the parallel-port buffer, runs the LX-80
// interpreter and stores each print job as image pages / text / raw data.
#pragma once
#include <Arduino.h>

namespace printer {

struct Status {
    bool jobActive;
    uint32_t jobNumber;     // current or last job
    uint32_t jobBytes;
    uint16_t jobPages;
    uint32_t jobsCompleted; // since boot
    bool storageFull;
};

void begin();
Status status();
void requestEndJob();       // finish the current job now
void applySettings();       // DIP switches take effect at the next reset/job
// True if `name` (a file in PRINTS_DIR) belongs to the job being written.
bool fileInUse(const String& name);

}  // namespace printer
