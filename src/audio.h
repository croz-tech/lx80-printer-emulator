// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Printer sound synthesis, played through a MAX98357 I2S amplifier module,
// driven by the emulator's mechanical events (pin firing, carriage movement, paper feed, beeper). When real-time
// mode is on, the event queue also paces printing to the speed of a real LX-80.
#pragma once
#include "core/sinks.h"

namespace audio {

// Sets up the I2S output and starts the synthesiser task on core 0.
void begin();
// sound: output on/off; volume: 0-100, logarithmic (0.5 dB per step, 0 = silent); realtime: pace printing at LX-80
// speed (only effective while sound is on). Takes effect immediately.
void configure(bool sound, uint8_t volume, bool realtime);
// The sink to give the emulator (EscpPrinter::setMechSink).
MechSink* sink();
bool busy();  // events still being played

}  // namespace audio
