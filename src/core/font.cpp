// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Character shapes for the LX-80 emulation; see font.h.
//
// Characters are designed on a 5-column grid and placed on every other one
// of the 12 positions of the cell (positions 1, 3, 5, 7, 9). Like the real
// print head, a pin cannot fire at two neighbouring positions, so adjacent
// columns are always a whole dot apart; the free positions in between are
// used by NLQ, emphasized and double-width printing.
#include "font.h"

#include <string.h>

namespace font {

// 5 columns x 7 rows, bit 0 = top row. Characters 0x20..0x7E.
static const uint8_t ASCII5[95][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00},  // ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00},  // !
    {0x00, 0x07, 0x00, 0x07, 0x00},  // "
    {0x14, 0x7F, 0x14, 0x7F, 0x14},  // #
    {0x24, 0x2A, 0x7F, 0x2A, 0x12},  // $
    {0x23, 0x13, 0x08, 0x64, 0x62},  // %
    {0x36, 0x49, 0x55, 0x22, 0x50},  // &
    {0x00, 0x05, 0x03, 0x00, 0x00},  // '
    {0x00, 0x1C, 0x22, 0x41, 0x00},  // (
    {0x00, 0x41, 0x22, 0x1C, 0x00},  // )
    {0x14, 0x08, 0x3E, 0x08, 0x14},  // *
    {0x08, 0x08, 0x3E, 0x08, 0x08},  // +
    {0x00, 0x50, 0x30, 0x00, 0x00},  // ,
    {0x08, 0x08, 0x08, 0x08, 0x08},  // -
    {0x00, 0x60, 0x60, 0x00, 0x00},  // .
    {0x20, 0x10, 0x08, 0x04, 0x02},  // /
    {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 0 (unslashed; slashed variant below)
    {0x00, 0x42, 0x7F, 0x40, 0x00},  // 1
    {0x42, 0x61, 0x51, 0x49, 0x46},  // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31},  // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10},  // 4
    {0x27, 0x45, 0x45, 0x45, 0x39},  // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30},  // 6
    {0x01, 0x71, 0x09, 0x05, 0x03},  // 7
    {0x36, 0x49, 0x49, 0x49, 0x36},  // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E},  // 9
    {0x00, 0x36, 0x36, 0x00, 0x00},  // :
    {0x00, 0x56, 0x36, 0x00, 0x00},  // ;
    {0x08, 0x14, 0x22, 0x41, 0x00},  // <
    {0x14, 0x14, 0x14, 0x14, 0x14},  // =
    {0x00, 0x41, 0x22, 0x14, 0x08},  // >
    {0x02, 0x01, 0x51, 0x09, 0x06},  // ?
    {0x32, 0x49, 0x79, 0x41, 0x3E},  // @
    {0x7E, 0x11, 0x11, 0x11, 0x7E},  // A
    {0x7F, 0x49, 0x49, 0x49, 0x36},  // B
    {0x3E, 0x41, 0x41, 0x41, 0x22},  // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C},  // D
    {0x7F, 0x49, 0x49, 0x49, 0x41},  // E
    {0x7F, 0x09, 0x09, 0x09, 0x01},  // F
    {0x3E, 0x41, 0x49, 0x49, 0x7A},  // G
    {0x7F, 0x08, 0x08, 0x08, 0x7F},  // H
    {0x00, 0x41, 0x7F, 0x41, 0x00},  // I
    {0x20, 0x40, 0x41, 0x3F, 0x01},  // J
    {0x7F, 0x08, 0x14, 0x22, 0x41},  // K
    {0x7F, 0x40, 0x40, 0x40, 0x40},  // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F},  // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E},  // O
    {0x7F, 0x09, 0x09, 0x09, 0x06},  // P
    {0x3E, 0x41, 0x51, 0x21, 0x5E},  // Q
    {0x7F, 0x09, 0x19, 0x29, 0x46},  // R
    {0x46, 0x49, 0x49, 0x49, 0x31},  // S
    {0x01, 0x01, 0x7F, 0x01, 0x01},  // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F},  // U
    {0x1F, 0x20, 0x40, 0x20, 0x1F},  // V
    {0x3F, 0x40, 0x38, 0x40, 0x3F},  // W
    {0x63, 0x14, 0x08, 0x14, 0x63},  // X
    {0x07, 0x08, 0x70, 0x08, 0x07},  // Y
    {0x61, 0x51, 0x49, 0x45, 0x43},  // Z
    {0x00, 0x7F, 0x41, 0x41, 0x00},  // [
    {0x02, 0x04, 0x08, 0x10, 0x20},  // backslash
    {0x00, 0x41, 0x41, 0x7F, 0x00},  // ]
    {0x04, 0x02, 0x01, 0x02, 0x04},  // ^
    {0x40, 0x40, 0x40, 0x40, 0x40},  // _ (replaced by pin-9 version below)
    {0x00, 0x01, 0x02, 0x04, 0x00},  // `
    {0x20, 0x54, 0x54, 0x54, 0x78},  // a
    {0x7F, 0x48, 0x44, 0x44, 0x38},  // b
    {0x38, 0x44, 0x44, 0x44, 0x20},  // c
    {0x38, 0x44, 0x44, 0x48, 0x7F},  // d
    {0x38, 0x54, 0x54, 0x54, 0x18},  // e
    {0x08, 0x7E, 0x09, 0x01, 0x02},  // f
    {0x00, 0x00, 0x00, 0x00, 0x00},  // g (9-row glyph below)
    {0x7F, 0x08, 0x04, 0x04, 0x78},  // h
    {0x00, 0x44, 0x7D, 0x40, 0x00},  // i
    {0x00, 0x00, 0x00, 0x00, 0x00},  // j (9-row glyph below)
    {0x7F, 0x10, 0x28, 0x44, 0x00},  // k
    {0x00, 0x41, 0x7F, 0x40, 0x00},  // l
    {0x7C, 0x04, 0x18, 0x04, 0x78},  // m
    {0x7C, 0x08, 0x04, 0x04, 0x78},  // n
    {0x38, 0x44, 0x44, 0x44, 0x38},  // o
    {0x00, 0x00, 0x00, 0x00, 0x00},  // p (9-row glyph below)
    {0x00, 0x00, 0x00, 0x00, 0x00},  // q (9-row glyph below)
    {0x7C, 0x08, 0x04, 0x04, 0x08},  // r
    {0x48, 0x54, 0x54, 0x54, 0x24},  // s
    {0x04, 0x3F, 0x44, 0x40, 0x20},  // t
    {0x3C, 0x40, 0x40, 0x20, 0x7C},  // u
    {0x1C, 0x20, 0x40, 0x20, 0x1C},  // v
    {0x3C, 0x40, 0x30, 0x40, 0x3C},  // w
    {0x44, 0x28, 0x10, 0x28, 0x44},  // x
    {0x00, 0x00, 0x00, 0x00, 0x00},  // y (9-row glyph below)
    {0x44, 0x64, 0x54, 0x4C, 0x44},  // z
    {0x00, 0x08, 0x36, 0x41, 0x00},  // {
    {0x00, 0x00, 0x77, 0x00, 0x00},  // |
    {0x00, 0x41, 0x36, 0x08, 0x00},  // }
    {0x08, 0x04, 0x08, 0x10, 0x08},  // ~
};

// Glyphs that use the two lower (descender) pins: 5 columns x 9 rows.
struct Glyph9 {
    char ch;
    uint16_t c[5];
};
static const Glyph9 DESCENDERS[] = {
    {'g', {0x098, 0x124, 0x124, 0x124, 0x0FC}},
    {'j', {0x080, 0x100, 0x104, 0x0FD, 0x000}},
    {'p', {0x1FC, 0x044, 0x044, 0x044, 0x038}},
    {'q', {0x038, 0x044, 0x044, 0x044, 0x1FC}},
    {'y', {0x03C, 0x140, 0x140, 0x140, 0x0FC}},
    {',', {0x000, 0x100, 0x0E0, 0x060, 0x000}},
    {';', {0x000, 0x100, 0x0EC, 0x06C, 0x000}},
    {'_', {0x100, 0x100, 0x100, 0x100, 0x100}},
};

static const uint16_t SLASHED_ZERO[5] = {0x3E, 0x51, 0x49, 0x45, 0x3E};

// International characters (5 columns x 9 rows).
enum {
    I_A_GRAVE, I_DEGREE, I_C_CEDILLA, I_SECTION, I_E_ACUTE, I_U_GRAVE, I_E_GRAVE, I_DIAERESIS,
    I_A_UML_UC, I_O_UML_UC, I_U_UML_UC, I_A_UML, I_O_UML, I_U_UML, I_SHARP_S, I_POUND,
    I_AE_UC, I_O_SLASH_UC, I_A_RING_UC, I_AE, I_O_SLASH, I_A_RING, I_CURRENCY, I_E_ACUTE_UC,
    I_O_GRAVE, I_I_GRAVE, I_PESETA, I_INV_EXCL, I_N_TILDE_UC, I_INV_QUEST, I_N_TILDE, I_YEN,
    I_COUNT
};

static const uint16_t INTL5[I_COUNT][5] = {
    {0x20, 0x55, 0x56, 0x54, 0x78},  // à
    {0x00, 0x06, 0x09, 0x09, 0x06},  // °
    {0x38, 0x144, 0x1C4, 0x44, 0x20},  // ç
    {0x0A, 0x55, 0x55, 0x55, 0x28},  // §
    {0x38, 0x54, 0x56, 0x55, 0x18},  // é
    {0x3C, 0x41, 0x42, 0x20, 0x7C},  // ù
    {0x38, 0x55, 0x56, 0x54, 0x18},  // è
    {0x00, 0x01, 0x00, 0x01, 0x00},  // ¨
    {0x78, 0x15, 0x14, 0x15, 0x78},  // Ä
    {0x38, 0x45, 0x44, 0x45, 0x38},  // Ö
    {0x3C, 0x41, 0x40, 0x41, 0x3C},  // Ü
    {0x20, 0x55, 0x54, 0x55, 0x78},  // ä
    {0x38, 0x45, 0x44, 0x45, 0x38},  // ö
    {0x3C, 0x41, 0x40, 0x21, 0x7C},  // ü
    {0x7E, 0x01, 0x49, 0x56, 0x20},  // ß
    {0x48, 0x7E, 0x49, 0x49, 0x42},  // £
    {0x7E, 0x09, 0x7F, 0x49, 0x41},  // Æ
    {0xBE, 0x51, 0x49, 0x45, 0x3F},  // Ø
    {0x78, 0x16, 0x15, 0x16, 0x78},  // Å
    {0x20, 0x54, 0x78, 0x54, 0x58},  // æ
    {0x78, 0x64, 0x54, 0x4C, 0x3C},  // ø
    {0x20, 0x56, 0x55, 0x56, 0x78},  // å
    {0x22, 0x1C, 0x14, 0x1C, 0x22},  // ¤
    {0x7C, 0x54, 0x56, 0x55, 0x44},  // É
    {0x38, 0x45, 0x46, 0x44, 0x38},  // ò
    {0x00, 0x45, 0x7E, 0x40, 0x00},  // ì
    {0x7F, 0x09, 0x06, 0x3F, 0x44},  // Pt
    {0x00, 0x00, 0x7D, 0x00, 0x00},  // ¡
    {0x7C, 0x0A, 0x11, 0x22, 0x7D},  // Ñ
    {0x20, 0x40, 0x45, 0x48, 0x30},  // ¿
    {0x7E, 0x09, 0x06, 0x05, 0x78},  // ñ
    {0x29, 0x2A, 0x7C, 0x2A, 0x29},  // ¥
};

static const uint32_t INTL_UNICODE[I_COUNT] = {
    0xE0, 0xB0, 0xE7, 0xA7, 0xE9, 0xF9, 0xE8, 0xA8, 0xC4, 0xD6, 0xDC, 0xE4, 0xF6, 0xFC, 0xDF, 0xA3,
    0xC6, 0xD8, 0xC5, 0xE6, 0xF8, 0xE5, 0xA4, 0xC9, 0xF2, 0xEC, 0x20A7, 0xA1, 0xD1, 0xBF, 0xF1, 0xA5,
};

// Code positions that change with the international character set.
static const uint8_t INTL_POS[12] = {35, 36, 64, 91, 92, 93, 94, 96, 123, 124, 125, 126};

#define I(n) (uint8_t)(128 + (n))
static const uint8_t COUNTRY_MAP[NUM_COUNTRIES][12] = {
    // #      $              @              [               backslash        ]               ^              `             {          |              }             ~
    {'#', '$', '@', '[', '\\', ']', '^', '`', '{', '|', '}', '~'},                                                     // 0 USA
    {'#', '$', I(I_A_GRAVE), I(I_DEGREE), I(I_C_CEDILLA), I(I_SECTION), '^', '`', I(I_E_ACUTE), I(I_U_GRAVE), I(I_E_GRAVE), I(I_DIAERESIS)},  // 1 France
    {'#', '$', I(I_SECTION), I(I_A_UML_UC), I(I_O_UML_UC), I(I_U_UML_UC), '^', '`', I(I_A_UML), I(I_O_UML), I(I_U_UML), I(I_SHARP_S)},      // 2 Germany
    {I(I_POUND), '$', '@', '[', '\\', ']', '^', '`', '{', '|', '}', '~'},                                              // 3 UK
    {'#', '$', '@', I(I_AE_UC), I(I_O_SLASH_UC), I(I_A_RING_UC), '^', '`', I(I_AE), I(I_O_SLASH), I(I_A_RING), '~'},    // 4 Denmark I
    {'#', I(I_CURRENCY), I(I_E_ACUTE_UC), I(I_A_UML_UC), I(I_O_UML_UC), I(I_A_RING_UC), I(I_U_UML_UC), I(I_E_ACUTE), I(I_A_UML), I(I_O_UML), I(I_A_RING), I(I_U_UML)},  // 5 Sweden
    {'#', '$', '@', I(I_DEGREE), '\\', I(I_E_ACUTE), '^', I(I_U_GRAVE), I(I_A_GRAVE), I(I_O_GRAVE), I(I_E_GRAVE), I(I_I_GRAVE)},  // 6 Italy
    {I(I_PESETA), '$', '@', I(I_INV_EXCL), I(I_N_TILDE_UC), I(I_INV_QUEST), '^', '`', I(I_DIAERESIS), I(I_N_TILDE), '}', '~'},  // 7 Spain
    {'#', '$', '@', '[', I(I_YEN), ']', '^', '`', '{', '|', '}', '~'},                                                 // 8 Japan
    {'#', I(I_CURRENCY), I(I_E_ACUTE_UC), I(I_AE_UC), I(I_O_SLASH_UC), I(I_A_RING_UC), I(I_U_UML_UC), I(I_E_ACUTE), I(I_AE), I(I_O_SLASH), I(I_A_RING), I(I_U_UML)},  // 9 Norway
    {'#', '$', I(I_E_ACUTE_UC), I(I_AE_UC), I(I_O_SLASH_UC), I(I_A_RING_UC), I(I_U_UML_UC), I(I_E_ACUTE), I(I_AE), I(I_O_SLASH), I(I_A_RING), I(I_U_UML)},  // 10 Denmark II
};
#undef I

static const char* const COUNTRY_NAMES[NUM_COUNTRIES] = {
    "USA", "France", "Germany", "United Kingdom", "Denmark I", "Sweden",
    "Italy", "Spain", "Japan", "Norway", "Denmark II",
};

const char* countryName(uint8_t country) {
    return country < NUM_COUNTRIES ? COUNTRY_NAMES[country] : "?";
}

// Resolves a code through the country table: returns the ASCII code (<128)
// or 128 + international index.
static uint8_t mapCountry(uint8_t code, uint8_t country) {
    if (country >= NUM_COUNTRIES) country = 0;
    for (int i = 0; i < 12; i++) {
        if (INTL_POS[i] == code) return COUNTRY_MAP[country][i];
    }
    return code;
}

// Spreads a 5-column design over the 12 cell positions (see the top of this file).
static void place5(const uint16_t c5[5], uint16_t cols[CELL_POSITIONS]) {
    memset(cols, 0, sizeof(uint16_t) * CELL_POSITIONS);
    for (int k = 0; k < 5; k++) cols[1 + 2 * k] = c5[k];
}

// Looks the shape up in order: international character, slashed zero,
// characters with descenders (9 rows), then the basic 7-row ASCII table.
void romGlyph(uint8_t code, uint8_t country, bool slashedZero, uint16_t cols[CELL_POSITIONS]) {
    uint16_t c5[5] = {0, 0, 0, 0, 0};
    uint8_t m = mapCountry(code, country);
    if (m >= 128) {
        memcpy(c5, INTL5[m - 128], sizeof(c5));
    } else if (m == '0' && slashedZero) {
        memcpy(c5, SLASHED_ZERO, sizeof(c5));
    } else if (m >= 32 && m <= 126) {
        bool found = false;
        for (const Glyph9& g : DESCENDERS) {
            if (g.ch == (char)m) {
                memcpy(c5, g.c, sizeof(c5));
                found = true;
                break;
            }
        }
        if (!found) {
            for (int k = 0; k < 5; k++) c5[k] = ASCII5[m - 32][k];
        }
    }
    place5(c5, cols);
}

uint32_t romUnicode(uint8_t code, uint8_t country) {
    uint8_t m = mapCountry(code, country);
    if (m >= 128) return INTL_UNICODE[m - 128];
    return m;
}

// ---------------------------------------------------------------------------
// Special graphics characters (codes 128..159 after ESC m 4).
// Line characters are built from a horizontal stroke on pin 4 and a vertical
// stroke on pins 1..7 so that they join up at 7/72 inch line spacing (ESC 1).

static const uint16_t H_LINE = 0x08;   // pin 4
static const uint16_t V_FULL = 0x7F;   // pins 1..7
static const uint16_t V_UP = 0x0F;     // pins 1..4
static const uint16_t V_DOWN = 0x78;   // pins 4..7
static const int V_POS = 5;

// 6 columns x 7 rows artwork for the symbol characters, mapped onto the even
// cell positions.
struct Art {
    uint8_t index;
    const char* rows[7];
};
static const Art ART[] = {
    {18, {"..##..", ".####.", "######", "######", ".####.", "..##..", ".####."}},  // spade
    {19, {".#..#.", "######", "######", ".####.", "..##..", "......", "......"}},  // heart
    {20, {"......", "..##..", ".####.", "######", ".####.", "..##..", "......"}},  // diamond
    {21, {"..##..", ".####.", "..##..", "######", "######", "..##..", ".####."}},  // club
    {22, {"......", ".####.", "######", "######", "######", ".####.", "......"}},  // filled circle
    {23, {"......", ".####.", "#....#", "#....#", "#....#", ".####.", "......"}},  // circle
    {24, {"..##..", ".####.", "#.##.#", "..##..", "..##..", "..##..", "..##.."}},  // up arrow
    {25, {"..##..", "..##..", "..##..", "..##..", "#.##.#", ".####.", "..##.."}},  // down arrow
    {26, {"......", "..#...", ".#....", "######", ".#....", "..#...", "......"}},  // left arrow
    {27, {"......", "...#..", "....#.", "######", "....#.", "...#..", "......"}},  // right arrow
    {31, {"......", "......", ".####.", ".####.", ".####.", "......", "......"}},  // small square
};

static const uint32_t GRAPHIC_UNICODE[32] = {
    0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524,
    0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
    0x2591, 0x2592, 0x2660, 0x2665, 0x2666, 0x2663, 0x25CF, 0x25CB,
    0x2191, 0x2193, 0x2190, 0x2192, 0x2571, 0x2572, 0x2573, 0x25AA,
};

uint32_t graphicUnicode(uint8_t index) { return GRAPHIC_UNICODE[index & 31]; }

static void hline(uint16_t cols[], int from, int to) {
    for (int p = from; p <= to; p++) cols[p] |= H_LINE;
}

void graphicGlyph(uint8_t index, uint16_t cols[CELL_POSITIONS]) {
    memset(cols, 0, sizeof(uint16_t) * CELL_POSITIONS);
    index &= 31;
    const int L = CELL_POSITIONS - 1;
    switch (index) {
        case 0: hline(cols, 0, L); break;                                   // ─
        case 1: cols[V_POS] = V_FULL; break;                                // │
        case 2: hline(cols, V_POS, L); cols[V_POS] |= V_DOWN; break;        // ┌
        case 3: hline(cols, 0, V_POS); cols[V_POS] |= V_DOWN; break;        // ┐
        case 4: hline(cols, V_POS, L); cols[V_POS] |= V_UP; break;          // └
        case 5: hline(cols, 0, V_POS); cols[V_POS] |= V_UP; break;          // ┘
        case 6: hline(cols, V_POS, L); cols[V_POS] |= V_FULL; break;        // ├
        case 7: hline(cols, 0, V_POS); cols[V_POS] |= V_FULL; break;        // ┤
        case 8: hline(cols, 0, L); cols[V_POS] |= V_DOWN; break;            // ┬
        case 9: hline(cols, 0, L); cols[V_POS] |= V_UP; break;              // ┴
        case 10: hline(cols, 0, L); cols[V_POS] |= V_FULL; break;           // ┼
        case 11: for (int p = 0; p <= L; p++) cols[p] = 0x0F; break;        // ▀
        case 12: for (int p = 0; p <= L; p++) cols[p] = 0x78; break;        // ▄
        case 13: for (int p = 0; p <= L; p++) cols[p] = 0x7F; break;        // █
        case 14: for (int p = 0; p <= 5; p++) cols[p] = 0x7F; break;        // ▌
        case 15: for (int p = 6; p <= L; p++) cols[p] = 0x7F; break;        // ▐
        case 16:                                                            // ░
            for (int p = 0; p <= L; p += 2) cols[p] = (p % 4 == 0) ? 0x11 : 0x44;
            break;
        case 17:                                                            // ▒
            for (int p = 0; p <= L; p += 2) cols[p] = (p % 4 == 0) ? 0x55 : 0x2A;
            break;
        case 28:                                                            // ╱
            for (int p = 0; p <= L; p++) cols[p] = 1 << (6 - (p * 6 + L / 2) / L);
            break;
        case 29:                                                            // ╲
            for (int p = 0; p <= L; p++) cols[p] = 1 << ((p * 6 + L / 2) / L);
            break;
        case 30:                                                            // ╳
            for (int p = 0; p <= L; p++) {
                cols[p] = (1 << (6 - (p * 6 + L / 2) / L)) | (1 << ((p * 6 + L / 2) / L));
            }
            break;
        default:
            for (const Art& a : ART) {
                if (a.index != index) continue;
                for (int r = 0; r < 7; r++) {
                    for (int c = 0; c < 6; c++) {
                        if (a.rows[r][c] == '#') cols[c * 2] |= (1 << r);
                    }
                }
            }
            break;
    }
}

}  // namespace font
