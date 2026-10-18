// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Platform-independent output interfaces used by the printer emulation core.
// The ESP32 firmware implements these on top of LittleFS / I2S; the host test
// harness implements them on top of stdio.
#pragma once
#include <stddef.h>
#include <stdint.h>

// A seekable byte output (a file).
class ByteSink {
public:
    virtual ~ByteSink() {}
    virtual size_t write(const uint8_t* data, size_t len) = 0;
    virtual bool seek(uint32_t pos) = 0;
    virtual void close() = 0;
};

// Receives finished raster rows of one page. Rows are MSB-first bit rows,
// 1 = ink, `Raster::rowBytes()` bytes long.
class PageListener {
public:
    virtual ~PageListener() {}
    // Called before the first row of a page that contains ink.
    // Return false to discard the page.
    virtual bool pageBegin() = 0;
    virtual void pageRow(const uint8_t* bits) = 0;
    virtual void pageEnd() = 0;
};

// Receives the printed text stream for plain-text capture.
class TextSink {
public:
    virtual ~TextSink() {}
    // x / width are in 1/240 inch units from the left edge of the print area.
    virtual void placeChar(float x, float width, uint32_t codepoint) = 0;
    virtual void lineFeed() = 0;
    virtual void microFeed(int rows216) = 0;  // small paper advance (ESC J)
    virtual void formFeed() = 0;
};

// Mechanical events used to synthesise printer sound and pace printing.
enum MechType : uint8_t {
    MECH_MOVE = 1,   // carriage slews to x1 without printing
    MECH_FIRE = 2,   // head travels x0 -> x1 firing `ncols` columns, `dots` dots in total
    MECH_FEED = 3,   // paper advances x1 rows of 1/216 inch
    MECH_BEEP = 4,   // beeper
};

enum MechSpeed : uint8_t {
    SPEED_DRAFT = 0,   // 100 cps
    SPEED_HALF = 1,    // 50 cps (ESC s 1, emphasized, double density graphics)
    SPEED_NLQ = 2,     // near letter quality pass
};

struct MechEvent {
    uint8_t type;
    uint8_t speed;
    uint16_t ncols;
    uint16_t x0;   // 1/240 inch
    uint16_t x1;   // 1/240 inch (or rows for FEED)
    uint16_t dots;
};

class MechSink {
public:
    virtual ~MechSink() {}
    virtual void push(const MechEvent& e) = 0;
};
