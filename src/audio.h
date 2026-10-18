// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Printer sound synthesis on the DAC pin, driven by the emulator's mechanical
// events (pin firing, carriage movement, paper feed, beeper). When real-time
// mode is on, the event queue also paces printing to the speed of a real LX-80.
#pragma once
#include "core/sinks.h"

namespace audio {

void begin();
void configure(bool sound, uint8_t volume, bool realtime);
MechSink* sink();
bool busy();  // events still being played

}  // namespace audio
