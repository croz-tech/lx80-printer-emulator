// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Banded page raster; see raster.h.
//
// Coordinates: "page rows" count from the top edge of the page image (which
// is topOffset_ rows above the top-of-form line). The band is a ring of
// BAND_ROWS row buffers; slot head_ holds page row base_, the next slot row
// base_ + 1, and so on. Rows above base_ have already been passed to the
// listener. Blank rows are not written straight away but counted in
// pendingBlank_, so that blank paper after the last printed line can be
// dropped when cropping, and so that a page with no ink at all is never
// started.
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
    y += topOffset_;        // top-of-form coordinates to page rows
    if (y < base_) return;  // row already streamed out (cannot happen in normal printing)
    // If the dot falls below the band, scroll the band down far enough. The
    // emulator never prints far below the head, so this only streams out rows
    // that are already final.
    if (y + 3 > base_ + BAND_ROWS) emitUntil(y + 3 - BAND_ROWS);

    // Horizontal position: 1/240 inch units to 1/216 inch pixels, plus the
    // left paper margin. The dot is 3 pixels wide, centred on cx.
    int cx = (int)lroundf(LEFT_OFFSET_PX + x240 * (float)DPI / 240.0f);
    int x0 = cx - 1, x1 = cx + 1;
    if (x1 < 0 || x0 >= PAPER_WIDTH_PX) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= PAPER_WIDTH_PX) x1 = PAPER_WIDTH_PX - 1;

    // Set the 3x3 block of pixels (most significant bit = leftmost pixel).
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

// Streams out page rows base_ .. row-1, clearing their slots for reuse.
void Raster::emitUntil(int row) {
    while (base_ < row) {
        emitRow(band_[head_], !dirty_[head_]);
        memset(band_[head_], 0, ROW_BYTES);
        dirty_[head_] = false;
        head_ = (head_ + 1) % BAND_ROWS;
        base_++;
    }
}

// Passes one row to the listener. The page is opened on its first inked row;
// blank rows before it (and between inked rows) are written out only once a
// later row turns out to have ink.
void Raster::emitRow(const uint8_t* bits, bool blank) {
    emitted_++;
    if (blank) {
        pendingBlank_++;
        return;
    }
    if (discard_) return;
    if (!open_) {
        // First ink on this page: ask the listener to open a file. If it
        // declines (images turned off, no room), drop the rest of the page.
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

// Ends the page at page row `pageRows` (the form length plus the top offset
// already counted in by the caller). Rows below it stay in the band and
// become the top rows of the next page, as on continuous paper.
void Raster::finishPage(int pageRows) {
    emitUntil(pageRows);
    if (open_) {
        // Pad the image to the full page with the remaining blank rows, or
        // with just a small margin when cropping.
        int tail = pendingBlank_;
        if (crop_ && tail > CROP_MARGIN_ROWS) tail = CROP_MARGIN_ROWS;
        writeBlankRows(tail);
        listener_->pageEnd();
    }
    open_ = false;
    discard_ = false;
    pendingBlank_ = 0;
    emitted_ = 0;
    // Renumber the rows still in the band relative to the new page.
    base_ -= pageRows;
    if (base_ < 0) base_ = 0;
}
