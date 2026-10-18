// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "raster.h"

#include <math.h>
#include <string.h>

static constexpr int CROP_MARGIN_ROWS = Raster::DPI / 4;  // keep 1/4 inch below the last ink when cropping

Raster::Raster() { reset(); }

void Raster::reset() {
    memset(band_, 0, sizeof(band_));
    memset(dirty_, 0, sizeof(dirty_));
    head_ = 0;
    base_ = 0;
    emitted_ = 0;
    open_ = false;
    discard_ = false;
    pendingBlank_ = 0;
}

void Raster::dot(float x240, int y) {
    y += topOffset_;
    if (y < base_) return;  // row already streamed out
    if (y + 3 > base_ + BAND_ROWS) emitUntil(y + 3 - BAND_ROWS);

    int cx = (int)lroundf(LEFT_OFFSET_PX + x240 * (float)DPI / 240.0f);
    int x0 = cx - 1, x1 = cx + 1;
    if (x1 < 0 || x0 >= PAPER_WIDTH_PX) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= PAPER_WIDTH_PX) x1 = PAPER_WIDTH_PX - 1;

    for (int r = 0; r < 3; r++) {
        int slot = (head_ + (y + r - base_)) % BAND_ROWS;
        uint8_t* row = band_[slot];
        for (int x = x0; x <= x1; x++) row[x >> 3] |= (uint8_t)(0x80 >> (x & 7));
        dirty_[slot] = true;
    }
}

// Rows above y + topOffset are final as well, but keeping the extra rows in
// the band means a page break can never have been streamed past already.
void Raster::releaseAbove(int y) { emitUntil(y); }

void Raster::emitUntil(int row) {
    while (base_ < row) {
        emitRow(band_[head_], !dirty_[head_]);
        memset(band_[head_], 0, ROW_BYTES);
        dirty_[head_] = false;
        head_ = (head_ + 1) % BAND_ROWS;
        base_++;
    }
}

void Raster::emitRow(const uint8_t* bits, bool blank) {
    emitted_++;
    if (blank) {
        pendingBlank_++;
        return;
    }
    if (discard_) return;
    if (!open_) {
        open_ = listener_ && listener_->pageBegin();
        if (!open_) {
            discard_ = true;
            return;
        }
    }
    writeBlankRows(pendingBlank_);
    pendingBlank_ = 0;
    listener_->pageRow(bits);
}

void Raster::writeBlankRows(int n) {
    static const uint8_t blank[ROW_BYTES] = {0};
    for (int i = 0; i < n; i++) listener_->pageRow(blank);
}

bool Raster::inkInBand() const {
    for (int i = 0; i < BAND_ROWS; i++) {
        if (dirty_[i]) return true;
    }
    return false;
}

void Raster::finishPage(int pageRows) {
    emitUntil(pageRows);
    if (open_) {
        int tail = pendingBlank_;
        if (crop_ && tail > CROP_MARGIN_ROWS) tail = CROP_MARGIN_ROWS;
        writeBlankRows(tail);
        listener_->pageEnd();
    }
    open_ = false;
    discard_ = false;
    pendingBlank_ = 0;
    emitted_ = 0;
    base_ -= pageRows;
    if (base_ < 0) base_ = 0;
}
