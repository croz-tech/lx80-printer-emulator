// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "text_writer.h"

#include <math.h>
#include <string.h>

void TextWriter::begin(ByteSink* out) {
    out_ = out;
    n_ = 0;
    endX_ = 0;
    micro_ = 0;
    written_ = 0;
    bufLen_ = 0;
}

void TextWriter::end() {
    if (n_ > 0) {
        flushLine();
        put("\n", 1);
    }
    if (out_ && bufLen_) out_->write((const uint8_t*)buf_, bufLen_);
    bufLen_ = 0;
    out_ = nullptr;
}

void TextWriter::placeChar(float x, float width, uint32_t cp) {
    if (width <= 0) width = 24;
    micro_ = 0;
    if (n_ == 0 || x >= endX_ - width * 0.5f) {
        int spaces = n_ == 0 ? (int)lroundf(x / width) : (int)lroundf((x - endX_) / width);
        float sx = n_ == 0 ? 0 : endX_;
        for (int i = 0; i < spaces && n_ < MAX_COLS - 1; i++) {
            cps_[n_] = ' ';
            xs_[n_] = sx + i * width;
            n_++;
        }
        if (n_ >= MAX_COLS) return;
        cps_[n_] = cp;
        xs_[n_] = x;
        n_++;
        endX_ = x + width;
        return;
    }
    // Over-strike: find the column under this position.
    int i = 0;
    for (int k = 0; k < n_; k++) {
        if (xs_[k] <= x + width * 0.5f) i = k;
        else break;
    }
    if (cp == ' ') return;
    if (cp == '_' && cps_[i] != ' ') return;  // underlining by over-strike
    cps_[i] = cp;
}

void TextWriter::lineFeed() {
    flushLine();
    put("\n", 1);
    micro_ = 0;
}

void TextWriter::microFeed(int rows216) {
    micro_ += rows216;
    if (micro_ >= 24) {
        int lines = micro_ / 36;
        if (lines < 1) lines = 1;
        flushLine();
        for (int i = 0; i < lines; i++) put("\n", 1);
        micro_ = 0;
    }
}

void TextWriter::formFeed() {
    if (n_ > 0) {
        flushLine();
        put("\n", 1);
    }
    put("\f", 1);
    micro_ = 0;
}

void TextWriter::flushLine() {
    int n = n_;
    while (n > 0 && cps_[n - 1] == ' ') n--;
    for (int i = 0; i < n; i++) putUtf8(cps_[i]);
    n_ = 0;
    endX_ = 0;
}

void TextWriter::putUtf8(uint32_t cp) {
    char b[4];
    int n;
    if (cp < 0x80) {
        b[0] = (char)cp;
        n = 1;
    } else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    } else {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    }
    put(b, n);
}

void TextWriter::put(const char* s, int n) {
    if (!out_) return;
    written_ += n;
    if (bufLen_ + n > (int)sizeof(buf_)) {
        out_->write((const uint8_t*)buf_, bufLen_);
        bufLen_ = 0;
    }
    memcpy(buf_ + bufLen_, s, n);
    bufLen_ += n;
}
