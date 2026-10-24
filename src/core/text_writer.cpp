// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Plain-text capture; see text_writer.h.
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

// Called by the emulator for every printed character, with its position and
// width in 1/240 inch.
void TextWriter::placeChar(float x, float width, uint32_t cp) {
    if (width <= 0) width = 24;  // 1/10 inch, pica
    micro_ = 0;
    // To the right of what is already on the line (allowing half a character
    // of overlap): fill the gap with as many spaces as characters of this
    // width would fit, then append.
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
    // Further left: the character is being printed over one already on the
    // line (after a CR or backspace). Find the column under this position.
    int i = 0;
    for (int k = 0; k < n_; k++) {
        if (xs_[k] <= x + width * 0.5f) i = k;
        else break;
    }
    if (cp == ' ') return;                    // printing a space changes nothing
    if (cp == '_' && cps_[i] != ' ') return;  // underlining by over-strike keeps the letter
    cps_[i] = cp;
}

void TextWriter::lineFeed() {
    flushLine();
    put("\n", 1);
    micro_ = 0;
}

// Small paper movements (ESC J, often used in graphics or for fine line
// spacing). They are added up; once they reach 1/9 inch (24/216) the line is
// ended, with one line break per 1/6 inch moved (at least one).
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

// Writes the line, without trailing spaces.
void TextWriter::flushLine() {
    int n = n_;
    while (n > 0 && cps_[n - 1] == ' ') n--;
    for (int i = 0; i < n; i++) putUtf8(cps_[i]);
    n_ = 0;
    endX_ = 0;
}

// Encodes a character as UTF-8 (1-3 bytes; the printer's characters are all
// in the Basic Multilingual Plane).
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
