// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Centronics parallel port (printer side).
//
// A falling edge on /STROBE latches D0..D7 in an IRAM interrupt handler,
// raises BUSY, queues the byte and pulses /ACKNLG. If the receive buffer is
// nearly full BUSY is left high until the emulator has caught up.
//
// Direct front end (74LVC245): the handler samples the data lines and drives
// BUSY itself, so a fast host can outrun the interrupt latency.
// Latched front end (74LVC573 + 74HCT74): /STROBE sets the BUSY flip-flop in
// hardware and its /Q closes the data latch, so the byte is held until the
// firmware pulses the flip-flop's /CLR (the PIN_BUSY output).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace parport {

constexpr uint16_t INIT_MARKER = 0x100;  // queued when /INIT is pulsed low

void begin(bool latchedFrontEnd);
// Reads up to `max` entries (bytes, or INIT_MARKER). Non-blocking.
int read(uint16_t* out, int max);
// Releases BUSY once there is room again; call after read().
void service();
// Queues data as if it came from the port (web upload / self-test).
// Blocks while the buffer is full.
void inject(const uint8_t* data, size_t len);

void setPaperOut(bool out);
bool paperOut();
bool autoFeedAsserted();
uint32_t bytesReceived();
size_t buffered();

}  // namespace parport
