// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Plain-text capture (UTF-8). Characters are laid out on a line by their
// horizontal position so that tabs, margins and absolute positioning turn into
// spaces, and over-striking (CR without LF, backspace) merges into one line.
#pragma once
#include <stdint.h>

#include "sinks.h"

class TextWriter : public TextSink {
public:
    void begin(ByteSink* out);
    void end();  // flushes the last line
    uint32_t bytesWritten() const { return written_; }

    void placeChar(float x, float width, uint32_t codepoint) override;
    void lineFeed() override;
    void microFeed(int rows216) override;
    void formFeed() override;

private:
    void flushLine();
    void put(const char* s, int n);
    void putUtf8(uint32_t cp);

    static constexpr int MAX_COLS = 256;  // characters per line kept (condensed elite has 160)
    ByteSink* out_ = nullptr;
    // The line being built: the character in each column and the horizontal
    // position (1/240 inch) at which it was printed.
    uint32_t cps_[MAX_COLS];
    float xs_[MAX_COLS];
    int n_ = 0;          // columns used
    float endX_ = 0;     // right edge of the last character
    int micro_ = 0;      // small paper movements (1/216 inch) not yet turned into line breaks
    uint32_t written_ = 0;
    char buf_[256];      // output is written in blocks of up to 256 bytes
    int bufLen_ = 0;
};
