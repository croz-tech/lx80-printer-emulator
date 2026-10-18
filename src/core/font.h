// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Character generator for the LX-80 emulation.
//
// Glyphs are returned as 12 "positions" across the character cell (each 1/12
// of the cell width, i.e. 1/120 inch in pica). Each position holds a 9-bit
// mask of print-head pins, bit 0 = top pin.
#pragma once
#include <stdint.h>

namespace font {

constexpr int CELL_POSITIONS = 12;
constexpr int NUM_COUNTRIES = 11;

// ROM character, code 32..126, with the international substitution of the
// given country (ESC R n, 0..10) applied.
void romGlyph(uint8_t code, uint8_t country, bool slashedZero, uint16_t cols[CELL_POSITIONS]);

// Special graphics character (ESC m 4), index 0..31 for codes 128..159.
void graphicGlyph(uint8_t index, uint16_t cols[CELL_POSITIONS]);

// Unicode equivalents used for the text capture.
uint32_t romUnicode(uint8_t code, uint8_t country);
uint32_t graphicUnicode(uint8_t index);

const char* countryName(uint8_t country);

}  // namespace font
