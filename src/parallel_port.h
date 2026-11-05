// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Centronics parallel port, printer side.
//
// How a byte gets from the computer to the emulator
// -------------------------------------------------
// The Centronics handshake is:
//
//   1. The computer waits until BUSY is low, puts a byte on D0-D7 and pulses
//      /STROBE low for about 1 us.
//   2. The printer raises BUSY, takes the byte, then pulses /ACKNLG low and
//      drops BUSY to say "ready for the next one".
//
// A fast computer (a DOS PC printing through the BIOS, or Windows 95) checks
// BUSY and changes the data lines within a few microseconds of the strobe.
// An ESP32 interrupt cannot be relied on to react that quickly, so the
// time-critical part is done in hardware (see README.md, "Wiring"):
//
//   * U4, a 74HCT74 flip-flop, produces BUSY. /STROBE drives its /PRE input,
//     so BUSY goes high within nanoseconds of the strobe, before the computer
//     can look at it. GPIO16 (PIN_BUSY_CLR) drives its /CLR input; pulsing it
//     low is the only way BUSY goes low again.
//   * U1, a 74LVC573 latch, carries D0-D7 to the ESP32. Its latch-enable
//     input is driven from the flip-flop's /Q output, so the latch is
//     transparent while BUSY is low and freezes the byte the moment BUSY goes
//     high. The byte stays frozen until the firmware clears the flip-flop.
//
// The firmware's part is therefore relaxed: a /STROBE interrupt reads the
// frozen byte from U1, stores it in a ring buffer, pulses /ACKNLG and clears
// the flip-flop. When the ring buffer is nearly full it simply does not clear
// the flip-flop, and BUSY stays high until the emulator has caught up; that is
// how the computer is slowed down to printing speed.
//
// /INIT is also watched by an interrupt; it is passed to the emulator through
// the same ring buffer (as INIT_MARKER) so that it takes effect in the right
// place relative to the bytes around it.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace parport {

// Ring-buffer entry meaning "the computer pulsed /INIT here". It is outside
// the 0-255 range of data bytes, which is why the buffer holds uint16_t.
constexpr uint16_t INIT_MARKER = 0x100;

// Flag added to bytes that were put in the ring buffer by inject() (the
// self-test page and files printed from the web page) rather than received
// from the computer. The printer task uses it to ignore the computer's
// /AUTO FEED XT line for those bytes: they did not come from the computer, and
// with the computer switched off or unplugged that line can read as asserted,
// which would double-space the page. The data byte is in the low 8 bits.
constexpr uint16_t INJECTED = 0x200;

// Sets up the pins and interrupts and clears the BUSY flip-flop.
void begin();

// Copies up to `max` entries (data bytes, possibly flagged INJECTED, or
// INIT_MARKER) out of the ring
// buffer. Never blocks; returns 0 when the buffer is empty.
int read(uint16_t* out, int max);

// Housekeeping that releases BUSY when it is safe to do so. Call it often;
// the printer task calls it after each read() and the main loop calls it
// every couple of milliseconds:
//   * after the buffer was full, acknowledges the waiting byte once there is
//     room again;
//   * finishes a release that had to wait for /STROBE to go high;
//   * as a safety net, clears BUSY if it could have been left set with
//     nothing to acknowledge.
void service();

// Puts bytes into the ring buffer as if they had arrived on the port. Used for
// files uploaded through the web page and for the built-in self-test page.
// Blocks (sleeping 5 ms at a time) while the buffer is too full.
void inject(const uint8_t* data, size_t len);

// Reports "paper out" (PE high, /ERROR low, SLCT low) to the computer. Used
// when flash storage runs low. While it is set, no byte is acknowledged, so
// BUSY stays high after the next byte arrives and the computer waits.
void setPaperOut(bool out);
bool paperOut();

// True while the computer holds /AUTO FEED XT low (it asks for a line feed
// after every carriage return).
bool autoFeedAsserted();

// Total data bytes received through the port since boot.
uint32_t bytesReceived();

// Entries waiting in the ring buffer.
size_t buffered();

// Handshake statistics for diagnosing communication problems. They are shown
// on the serial log at the end of each job and in /api/status.
struct Stats {
    bool holding;             // BUSY is being held because the buffer is full
    uint32_t holdCount;       // times BUSY was held since the job started
    uint32_t maxHoldMs;       // longest of those holds
    uint32_t maxStrobeGapMs;  // longest pause between two bytes from the computer
    uint32_t msSinceStrobe;   // time since the last byte arrived
    uint32_t longStrobes;     // strobes still low when BUSY was due to be
                              // cleared, so the release had to be deferred
};
Stats stats();
void resetStats();  // called at the start of each job

}  // namespace parport
