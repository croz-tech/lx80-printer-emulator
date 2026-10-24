// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "testpage.h"

#include <math.h>
#include <stdint.h>

namespace {

const char ESC = 27;

// Builds the printer data with chainable helpers: t() adds text, esc() adds
// an ESC command with optional parameter bytes, b() adds a raw byte.
struct Doc {
    std::string s;
    Doc& t(const char* text) {
        s += text;
        return *this;
    }
    Doc& esc(char c) {
        s += ESC;
        s += c;
        return *this;
    }
    Doc& esc(char c, int n) {
        esc(c);
        s += (char)n;
        return *this;
    }
    Doc& b(int v) {
        s += (char)v;
        return *this;
    }
    Doc& nl() { return t("\r\n"); }
};

}  // namespace

std::string buildTestPage() {
    Doc d;
    d.esc('@');

    d.esc('W', 1).esc('E').t("EPSON LX-80 EMULATOR").esc('W', 0).esc('F').nl();
    d.t("Self-test page").nl().nl();

    d.t("Pica 10 cpi:        The quick brown fox jumps over the lazy dog").nl();
    d.esc('M').t("Elite 12 cpi:       The quick brown fox jumps over the lazy dog 0123456789").esc('P').nl();
    d.b(15).t("Compressed 17.16 cpi: The quick brown fox jumps over the lazy dog 0123456789 !\"#$%&'()*+,-./").b(18).nl();
    d.esc('M').b(15).t("Compressed elite 20 cpi: The quick brown fox jumps over the lazy dog 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ")
        .b(18).esc('P').nl();
    d.t("Expanded:           ").b(14).t("Expanded").b(20).t(" and ").esc('W', 1).t("ESC W").esc('W', 0).nl();
    d.t("Emphasized:         ").esc('E').t("Emphasized printing").esc('F').nl();
    d.t("Double-strike:      ").esc('G').t("Double-strike printing").esc('H').nl();
    d.t("Italic:             ").esc('4').t("Italic printing 0123456789").esc('5').nl();
    d.t("Underline:          ").esc('-', 1).t("Underlined text").esc('-', 0).nl();
    d.t("Scripts:            E = mc").esc('S', 0).t("2").esc('T').t("   H").esc('S', 1).t("2").esc('T').t("O").nl();
    d.t("NLQ:                ").esc('x', 1).t("Near Letter Quality printing").esc('x', 0).nl();
    d.t("Master select 224:  ").esc('!', 224).t("Expanded italic underline").esc('!', 0).nl();
    d.t("Bold italic:        ").esc('E').esc('G').esc('4').t("Emphasized double-strike italic").esc('!', 0).nl();
    d.nl();

    // Character set
    d.t("ASCII: ");
    for (int c = 32; c < 127; c++) {
        d.b(c);
        if (c == 79) d.nl().t("       ");
    }
    d.nl();
    d.t("Italic: ");
    for (int c = 160; c < 255; c++) {
        d.b(c);
        if (c == 207) d.nl().t("        ");
    }
    d.nl().nl();

    // International sets
    static const char* names[11] = {"USA", "France", "Germany", "UK", "Denmark I", "Sweden",
                                    "Italy", "Spain", "Japan", "Norway", "Denmark II"};
    for (int n = 0; n < 11; n++) {
        d.esc('R', n);
        std::string label = names[n];
        while (label.size() < 12) label += ' ';
        d.t(label.c_str()).t(" # $ @ [ \\ ] ^ ` { | } ~").nl();
    }
    d.esc('R', 0).nl();

    // Graphics characters
    d.esc('1').esc('m', 4);
    d.t("Graphics characters: ");
    for (int c = 128; c < 160; c++) d.b(c);
    d.nl();
    d.t("Box: ").b(130).b(128).b(128).b(128).b(136).b(128).b(128).b(128).b(131).nl();
    d.t("     ").b(129).t("ABC").b(129).t("DEF").b(129).nl();
    d.t("     ").b(134).b(128).b(128).b(128).b(138).b(128).b(128).b(128).b(135).nl();
    d.t("     ").b(129).t("123").b(129).t("456").b(129).nl();
    d.t("     ").b(132).b(128).b(128).b(128).b(137).b(128).b(128).b(128).b(133).nl();
    d.esc('m', 0).esc('2').nl();

    // User-defined character: a sigma at code 60 ('<')
    d.esc('&').b(0).b(60).b(60);
    d.b(0x8B);  // top 8 pins, columns 0..11
    static const uint8_t sigma[11] = {0x00, 0x82, 0x00, 0xC6, 0x00, 0xAA, 0x00, 0x92, 0x00, 0x82, 0x00};
    for (uint8_t v : sigma) d.b(v);
    d.t("User-defined (ESC &): ").esc('%', 1).b(0).t("<<< ").esc('%', 0).b(0).t("(sigma at code 60)").nl().nl();

    // Bit-image graphics: a sine wave over three 8-pin bands at 120 dpi.
    d.t("Graphics ESC L (120 dpi), ESC K (60 dpi), ESC Z (240 dpi), ESC ^ (9-pin):").nl();
    d.esc('3', 24);
    const int cols = 720;
    for (int band = 0; band < 3; band++) {
        d.esc('L').b(cols & 0xFF).b(cols >> 8);
        for (int x = 0; x < cols; x++) {
            double y = 11.5 + 11.0 * sin(x * 2 * M_PI / 240.0);
            int v = 0;
            for (int bit = 0; bit < 8; bit++) {
                int row = band * 8 + bit;
                bool on = fabs(row - y) < 1.0 || row == 0 || row == 23 || x == 0 || x == cols - 1;
                if (on) v |= 0x80 >> bit;
            }
            d.b(v);
        }
        d.nl();
    }
    // 60 dpi gradient blocks
    d.esc('K').b(240).b(0);
    for (int x = 0; x < 240; x++) {
        int level = x / 30;  // 0..7
        int v = 0;
        for (int bit = 0; bit < 8; bit++) {
            if (((x + bit) % 8) < level) v |= 0x80 >> bit;
        }
        d.b(v);
    }
    d.nl();
    // 240 dpi fine stripes
    d.esc('Z').b(0x80).b(0x03);  // 896 columns
    for (int x = 0; x < 896; x++) d.b((x / 4) % 2 ? 0xFF : 0x00);
    d.nl();
    // 9-pin graphics: diagonal using all nine pins
    d.esc('^').b(1).b(216).b(0);
    for (int x = 0; x < 216; x++) {
        int pin = (x / 3) % 9;
        uint16_t pins = 1 << pin;
        uint8_t first = 0, second = 0;
        for (int p = 0; p < 8; p++) {
            if (pins & (1 << p)) first |= 0x80 >> p;
        }
        if (pins & (1 << 8)) second = 0x80;
        d.b(first).b(second);
    }
    d.nl();
    d.esc('2').nl();

    d.t("Tabs:").b(9).t("col 8").b(9).t("col 16").b(9).t("col 24").b(9).t("col 32").nl();
    d.esc('a', 1).esc('x', 1).t("Centred NLQ text").nl().esc('a', 2).t("Right-justified NLQ text").nl();
    d.esc('a', 0).esc('x', 0).nl();
    d.t("Over-strike: ABCDEF").b(13).t("             ______").nl();
    d.b(7);  // beep
    d.t("End of self-test.").nl();
    d.b(12);
    return d.s;
}
