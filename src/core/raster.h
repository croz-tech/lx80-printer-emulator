// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Banded page raster.
//
// The emulated paper only ever moves forward, so the whole page never needs
// to be held in RAM: a ring of BAND_ROWS rows covers the print head and rows
// that scroll out of the band are streamed to a PageListener (PNG/BMP writer).
// Row coordinates passed in are relative to the current top of form; the
// page image starts `topOffset` rows above it (the paper above the first
// print line), so each image still spans exactly one form length.
#pragma once
#include <stdint.h>

#include "sinks.h"

class Raster {
public:
    // Resolution of the page image, in pixels per inch, both ways. 1/216 inch
    // is the finest paper step of the LX-80 (ESC J / ESC 3), so vertical
    // positions map exactly. Horizontally the printer works in 1/240 inch; the
    // 216 dpi grid is close enough that dots land within half a pixel.
    static constexpr int DPI = 216;
    static constexpr int PAPER_WIDTH_PX = 1836;  // 8.5 inch paper
    static constexpr int LEFT_OFFSET_PX = 54;    // print column 0 is 0.25 inch from the left edge
    static constexpr int MAX_TOP_OFFSET = DPI / 2;  // 0.5 inch
    // Band height: the largest top offset, plus the print head's 9 pins at
    // 1/72 inch (24 rows), plus margin for super/subscript and graphics.
    static constexpr int BAND_ROWS = MAX_TOP_OFFSET + 52;
    static constexpr int ROW_BYTES = (PAPER_WIDTH_PX + 7) / 8;  // 1 bit per pixel

    Raster();

    void setListener(PageListener* l) { listener_ = l; }
    // Crop: end the page image shortly after the last printed row instead of
    // padding it to the full form length.
    void setCrop(bool crop) { crop_ = crop; }
    // Paper above the top-of-form line, in 1/216 inch rows (0..MAX_TOP_OFFSET).
    // Set before the first dot of a job.
    void setTopOffset(int rows) { topOffset_ = rows < 0 ? 0 : rows > MAX_TOP_OFFSET ? MAX_TOP_OFFSET : rows; }

    // Plots one print-head dot (3x3 pixels, 1/72 inch) centred horizontally on
    // x (1/240 inch from column 0) with its top edge at row y.
    void dot(float x240, int y);

    // Rows above y can no longer receive ink; stream them out.
    void releaseAbove(int y);

    // Ends the current page at row `pageRows`. Rows already plotted below it
    // carry over to the top of the next page.
    void finishPage(int pageRows);

    // Drops everything (no output).
    void reset();

    bool pageHasInk() const { return open_ || discard_ || inkInBand(); }
    int rowBytes() const { return ROW_BYTES; }

private:
    void emitUntil(int row);
    void emitRow(const uint8_t* bits, bool blank);
    void writeBlankRows(int n);
    bool inkInBand() const;

    PageListener* listener_ = nullptr;
    bool crop_ = false;
    int topOffset_ = DPI / 4;

    uint8_t band_[BAND_ROWS][ROW_BYTES];  // the ring of row buffers (about 37 KB)
    bool dirty_[BAND_ROWS];               // the slot has at least one dot
    int head_ = 0;      // ring index of row `base_`
    int base_ = 0;      // page row held in ring slot `head_`

    int emitted_ = 0;      // rows of the current page already streamed (incl. pending)
    bool open_ = false;    // listener has an open page
    bool discard_ = false; // listener declined this page
    int pendingBlank_ = 0; // blank rows not yet written
};
