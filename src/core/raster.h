// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Banded page raster.
//
// The emulated paper only ever moves forward, so the whole page never needs
// to be held in RAM: a ring of BAND_ROWS rows covers the print head and rows
// that scroll out of the band are streamed to a PageListener (PNG/BMP writer).
// Row coordinates are relative to the top of the current page.
#pragma once
#include <stdint.h>

#include "sinks.h"

class Raster {
public:
    static constexpr int DPI = 216;            // 1/216 inch = finest LX-80 paper step
    static constexpr int PAPER_WIDTH_PX = 1836;  // 8.5 inch
    static constexpr int LEFT_OFFSET_PX = 54;    // column 0 at 0.25 inch
    static constexpr int BAND_ROWS = 64;
    static constexpr int ROW_BYTES = (PAPER_WIDTH_PX + 7) / 8;

    Raster();

    void setListener(PageListener* l) { listener_ = l; }
    // Crop: end the page image shortly after the last printed row instead of
    // padding it to the full form length.
    void setCrop(bool crop) { crop_ = crop; }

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

    uint8_t band_[BAND_ROWS][ROW_BYTES];
    bool dirty_[BAND_ROWS];
    int head_ = 0;      // ring index of row `base_`
    int base_ = 0;      // page row held in ring slot `head_`

    int emitted_ = 0;      // rows of the current page already streamed (incl. pending)
    bool open_ = false;    // listener has an open page
    bool discard_ = false; // listener declined this page
    int pendingBlank_ = 0; // blank rows not yet written
};
