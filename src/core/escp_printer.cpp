// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Epson LX-80 command interpreter; see escp_printer.h for an overview.
// Section and page references are to the LX-80 User's Manual (1984).
#include "escp_printer.h"

#include <math.h>
#include <string.h>

#include "font.h"

namespace {

constexpr uint8_t NUL = 0, BEL = 7, BS = 8, HT = 9, LF = 10, VT = 11, FF = 12, CR = 13, SO = 14,
                  SI = 15, DC1 = 17, DC2 = 18, DC3 = 19, DC4 = 20, CAN = 24, EM = 25, ESC = 27,
                  DEL = 127;

constexpr int ROWS_PER_INCH = 216;
constexpr int PIN_ROWS = 3;                    // 1/72 inch between pins
constexpr float MAX_RIGHT = 8.0f * 240.0f;     // 8 inch print line
constexpr float CONDENSED_PITCH = 240.0f / 17.16f;
constexpr int GRAPHICS_CHUNK = 24;             // columns per mechanical event

// Bit-image densities (ESC * m, and what ESC K/L/Y/Z map to): the distance
// between columns in 1/240 inch.
float densityStep(int mode) {
    switch (mode) {
        case 0: return 4.0f;              // 60 dpi
        case 1: return 2.0f;              // 120 dpi
        case 2: return 2.0f;              // 120 dpi high speed
        case 3: return 1.0f;              // 240 dpi
        case 4: return 3.0f;              // 80 dpi (QX-10 screen)
        case 5: return 240.0f / 72.0f;    // 72 dpi (plotter)
        case 6: return 240.0f / 90.0f;    // 90 dpi
        default: return 4.0f;
    }
}

uint8_t densitySpeed(int mode) {
    // Low-speed double density and quadruple density run the carriage slower.
    return (mode == 1 || mode == 3) ? SPEED_HALF : SPEED_DRAFT;
}

// Control codes that 128..159 mirror when the graphics set is not active.
bool isHighControl(uint8_t c) {
    switch (c) {
        case NUL: case BEL: case BS: case HT: case LF: case VT: case FF: case CR:
        case SO: case SI: case DC2: case DC4: case CAN: case EM: case ESC:
            return true;
        default:
            return false;
    }
}

}  // namespace

EscpPrinter::EscpPrinter(Raster& raster) : raster_(raster) { powerOn(); }

// ---------------------------------------------------------------------------
// Reset and job boundaries

// Everything back to the power-on state; the paper position becomes top of form.
void EscpPrinter::powerOn() {
    memset(ram_, 0, sizeof(ram_));
    state_ = S_NORMAL;
    deselected_ = false;
    lineN_ = 0;
    vpos_ = 0;
    mechX_ = 0;
    resetModes();
}

void EscpPrinter::initSignal() {
    // Like power-on, but the paper stays where it is: the current position
    // becomes top of form and anything already printed is kept.
    memset(ram_, 0, sizeof(ram_));
    state_ = S_NORMAL;
    deselected_ = false;
    lineN_ = 0;
    setTopOfForm();
    resetModes();
}

// Print modes and formats back to their defaults (ESC @, /INIT, power-on).
// The DIP switches decide some of them.
void EscpPrinter::resetModes() {
    elite_ = false;
    cond_ = dip_.condensed;
    emph_ = ds_ = expW_ = expSO_ = italic_ = ul_ = false;
    nlq_ = dip_.nlq;
    script_ = 0;
    halfSpeed_ = unidir_ = unidirOnce_ = graphChars_ = ramSet_ = false;
    country_ = dip_.country < font::NUM_COUNTRIES ? dip_.country : 0;
    justify_ = 0;
    graphMap_[0] = 0;
    graphMap_[1] = 1;
    graphMap_[2] = 2;
    graphMap_[3] = 3;

    lineSpacing_ = 36;  // 1/6 inch
    pageLen_ = (dip_.formLength12 ? 12 : 11) * ROWS_PER_INCH;
    skipPerf_ = 0;
    leftMargin_ = 0;
    rightMargin_ = MAX_RIGHT;
    // Default tab stops every 8 pica characters.
    nTabs_ = 0;
    for (int i = 0; i < 32; i++) {
        float t = (i + 1) * 8 * 24.0f;
        if (t >= MAX_RIGHT) break;
        tabs_[nTabs_++] = t;
    }
    memset(nVtabs_, 0, sizeof(nVtabs_));
    vChannel_ = 0;
    hpos_ = leftMargin_;
}

// The computer has stopped sending. Print what is left, finish the page and
// park the head, so that the next job starts on a fresh page.
void EscpPrinter::endJob() {
    flushLine();
    if (state_ == S_GRAPHICS) flushGraphicsChunk(true);
    state_ = S_NORMAL;
    if (raster_.pageHasInk()) raster_.finishPage(pageLen_);
    raster_.reset();
    vpos_ = 0;
    hpos_ = leftMargin_;
    expSO_ = false;
    if (mechX_ > 0) mech(MECH_MOVE, SPEED_DRAFT, mechX_, 0, 0, 0);
    mechX_ = 0;
}

// ---------------------------------------------------------------------------
// Byte dispatch

// Every byte from the computer comes through here and is handed on according
// to the parser state.
void EscpPrinter::feed(uint8_t b) {
    switch (state_) {
        case S_NORMAL: normal(b); break;
        case S_ESC: state_ = S_NORMAL; escape(b); break;
        case S_ARGS:
            args_[have_++] = b;
            if (have_ >= need_) {
                state_ = S_NORMAL;
                execArgs();
            }
            break;
        case S_TABS: tabByte(b); break;
        case S_GRAPHICS: graphicsByte(b); break;
        case S_USERCHAR: userCharByte(b); break;
    }
}

// A byte outside any command: a character or a control code.
//   0-31     control codes
//   32-126   characters
//   127      DEL: removes the last character of the line
//   128-159  the special graphics characters if selected (ESC m 4),
//            otherwise the same control codes as 0-31
//   160-254  italic versions of 32-126
void EscpPrinter::normal(uint8_t b) {
    if (deselected_) {  // after DC3 only DC1 is listened to
        if (b == DC1) deselected_ = false;
        return;
    }
    if (b < 32) {
        control(b);
    } else if (b == DEL) {
        if (lineN_ > 0) {
            lineN_--;
            hpos_ = line_[lineN_].x;
        }
    } else if (b < 128) {
        printChar(b, 0);
    } else if (b < 160) {
        if (graphChars_) printChar(b - 128, F_GRAPHIC);
        else if (isHighControl(b - 128)) control(b - 128);
    } else if (b < 255) {
        printChar(b - 128, F_ITALIC);
    }
}

// Control codes (manual, appendix B).
void EscpPrinter::control(uint8_t c) {
    switch (c) {
        case BEL:
            if (dip_.beeper) mech(MECH_BEEP, 0, 0, 0, 0, 0);
            break;
        case BS: {  // back one character, to print over it
            flushLine();
            hpos_ -= cellWidth(currentFlags());
            if (hpos_ < leftMargin_) hpos_ = leftMargin_;
            break;
        }
        case HT: {  // to the next tab stop, if there is one before the right margin
            flushLine();
            for (int i = 0; i < nTabs_; i++) {
                float t = leftMargin_ + tabs_[i];
                if (t > hpos_ + 0.01f) {
                    if (t < rightMargin_) hpos_ = t;
                    break;
                }
            }
            break;
        }
        case LF:
            flushLine();
            lineFeed();
            break;
        case VT:
            flushLine();
            verticalTab();
            break;
        case FF:
            flushLine();
            formFeed();
            break;
        case CR:  // back to the left margin; a line feed too if switched on or asked for by /AUTO FEED XT
            flushLine();
            carriageReturn();
            if (dip_.autoLineFeed || autoFeedPin_) lineFeed();
            break;
        case SO: expSO_ = true; break;  // expanded for the rest of the line
        case SI:                         // condensed on
            flushLine();
            cond_ = true;
            break;
        case DC2: cond_ = false; break;   // condensed off
        case DC4: expSO_ = false; break;  // one-line expanded off
        case DC3:                         // deselect: ignore data until DC1
            if (dip_.softwareSelect) {
                flushLine();
                deselected_ = true;
            }
            break;
        case CAN:  // discard the line so far
            if (lineN_ > 0) hpos_ = line_[0].x;
            lineN_ = 0;
            break;
        case ESC: state_ = S_ESC; break;
        default: break;  // NUL, DC1 and unused codes are ignored
    }
}

// The command `cmd` takes `n` parameter bytes; collect them, then execArgs().
void EscpPrinter::needArgs(uint8_t cmd, int n) {
    cmd_ = cmd;
    need_ = n;
    have_ = 0;
    state_ = S_ARGS;
}

// The byte after ESC. Commands without parameters are carried out here;
// the others start collecting their parameters.
void EscpPrinter::escape(uint8_t c) {
    switch (c) {
        case SO: expSO_ = true; break;
        case SI:
            flushLine();
            cond_ = true;
            break;
        case '0': lineSpacing_ = 27; break;  // 1/8 inch
        case '1': lineSpacing_ = 21; break;  // 7/72 inch
        case '2': lineSpacing_ = 36; break;  // 1/6 inch
        case '4': italic_ = true; break;
        case '5': italic_ = false; break;
        case '8': case '9': break;  // paper-out sensor: always "paper present"
        case '<': unidirOnce_ = true; break;  // print the next line left to right
        case '@':                              // initialise the printer
            lineN_ = 0;
            resetModes();
            setTopOfForm();
            break;
        case 'E': emph_ = true; break;
        case 'F': emph_ = false; break;
        case 'G': ds_ = true; break;
        case 'H': ds_ = false; break;
        case 'M': elite_ = true; break;
        case 'P': elite_ = false; break;
        case 'O': skipPerf_ = 0; break;  // skip-over-perforation off
        case 'T': script_ = 0; break;    // super/subscript off

        // Commands followed by 1, 2 or 3 parameter bytes.
        case '!': case '-': case '/': case '3': case 'A': case 'J': case 'N': case 'Q':
        case 'R': case 'S': case 'U': case 'W': case 'a': case 'b': case 'l': case 'm':
        case 's': case 'x': case 'C': case EM:
            needArgs(c, 1);
            break;
        case '%': case '?': case 'e': case 'f': case 'K': case 'L': case 'Y': case 'Z':
            needArgs(c, 2);
            break;
        case '&': case '*': case ':': case '^':
            needArgs(c, 3);
            break;
        // Lists of tab stops ending in NUL.
        case 'B':  // vertical tabs (channel 0)
            tabCmd_ = 'B';
            tabChannel_ = 0;
            tabCount_ = 0;
            tabLast_ = 0;
            state_ = S_TABS;
            break;
        case 'D':  // horizontal tabs
            tabCmd_ = 'D';
            tabCount_ = 0;
            tabLast_ = 0;
            state_ = S_TABS;
            break;
        default: break;  // unknown ESC sequences are ignored
    }
}

// All parameters of cmd_ have arrived in args_.
void EscpPrinter::execArgs() {
    uint8_t n = args_[0];
    switch (cmd_) {
        case '!':  // Master Select: several modes at once, one bit each
            elite_ = n & 1;
            cond_ = n & 4;
            emph_ = n & 8;
            ds_ = n & 16;
            expW_ = n & 32;
            italic_ = n & 64;
            ul_ = n & 128;
            break;
        case '-': ul_ = n & 1; break;                  // underline
        case '/': vChannel_ = n & 7; break;            // vertical tab channel
        case '3': lineSpacing_ = n; break;             // line spacing n/216 inch
        case 'A': lineSpacing_ = n * PIN_ROWS; break;  // line spacing n/72 inch
        case 'J':                                      // feed paper n/216 inch now
            flushLine();
            advance(n);
            if (text_) text_->microFeed(n);
            break;
        case 'N': skipPerf_ = n * lineSpacing_; break;  // skip n lines over the perforation
        case 'Q': {                                       // right margin at column n
            float m = n * pitch();
            if (m > MAX_RIGHT) m = MAX_RIGHT;
            if (m > leftMargin_) {
                lineN_ = 0;  // ESC Q cancels the text in the buffer
                rightMargin_ = m;
            }
            break;
        }
        case 'l': {  // left margin at column n
            float m = n * pitch();
            if (m < rightMargin_) {
                leftMargin_ = m;
                if (hpos_ < leftMargin_) hpos_ = leftMargin_;
            }
            break;
        }
        case 'R': if (n < font::NUM_COUNTRIES) country_ = n; break;  // international character set
        case 'S': script_ = (n & 1) ? 2 : 1; break;  // 0 superscript, 1 subscript
        case 'U': unidir_ = n & 1; break;            // unidirectional printing
        case 'W': expW_ = n & 1; break;              // expanded
        case 'a': justify_ = n & 3; break;           // NLQ: 0 left, 1 centre, 2 right, 3 full
        case 'm': graphChars_ = (n & 4) != 0; break; // ESC m 4: 128-159 are graphics characters
        case 's': halfSpeed_ = n & 1; break;         // half-speed (quiet) printing
        case 'x': nlq_ = n & 1; break;               // NLQ on/off
        case EM: break;  // cut-sheet feeder
        case 'b':  // vertical tabs for channel n; the list follows
            tabCmd_ = 'b';
            tabChannel_ = n & 7;
            tabCount_ = 0;
            tabLast_ = 0;
            state_ = S_TABS;
            break;
        case 'C':  // form length: ESC C n (lines) or ESC C 0 n (inches)
            if (have_ == 1 && n == 0) {
                needArgs('C', 2);  // ESC C 0 n: length in inches
                args_[0] = 0;
                have_ = 1;
                break;
            }
            if (have_ == 2) {
                int inches = args_[1];
                if (inches >= 1 && inches <= 22) {
                    pageLen_ = inches * ROWS_PER_INCH;
                    setTopOfForm();
                }
            } else if (n >= 1 && n <= 127) {
                pageLen_ = n * lineSpacing_;
                if (pageLen_ < PIN_ROWS * 9) pageLen_ = PIN_ROWS * 9;
                setTopOfForm();
            }
            break;
        case '%': ramSet_ = n & 1; break;  // select the user-defined (RAM) characters
        case '?': {                        // change the density used by ESC K/L/Y/Z
            int idx = -1;
            switch (args_[0]) {
                case 'K': idx = 0; break;
                case 'L': idx = 1; break;
                case 'Y': idx = 2; break;
                case 'Z': idx = 3; break;
            }
            if (idx >= 0 && args_[1] <= 6) graphMap_[idx] = args_[1];
            break;
        }
        case 'e': {  // tab stops every n characters (horizontal) or lines (vertical)
            int step = args_[1];
            if ((args_[0] & 1) == 0) {
                nTabs_ = 0;
                if (step > 0) {
                    float p = pitch();
                    for (int i = 0; i < 32; i++) {
                        float t = (i + 1) * step * p;
                        if (leftMargin_ + t >= rightMargin_) break;
                        tabs_[nTabs_++] = t;
                    }
                }
            } else {
                int ch = vChannel_;
                nVtabs_[ch] = 0;
                if (step > 0) {
                    for (int i = 0; i < 16; i++) {
                        int t = (i + 1) * step * lineSpacing_;
                        if (t >= pageLen_) break;
                        vtabs_[ch][nVtabs_[ch]++] = t;
                    }
                }
            }
            break;
        }
        case 'f': {  // skip n characters (horizontal) or n lines (vertical)
            int count = args_[1];
            if ((args_[0] & 1) == 0) {
                for (int i = 0; i < count; i++) printChar(' ', 0);
            } else {
                flushLine();
                for (int i = 0; i < count; i++) lineFeed();
            }
            break;
        }
        case 'K': case 'L': case 'Y': case 'Z': {
            int idx = cmd_ == 'K' ? 0 : cmd_ == 'L' ? 1 : cmd_ == 'Y' ? 2 : 3;
            startGraphics(graphMap_[idx], args_[0] | (args_[1] << 8), false);
            break;
        }
        case '*': startGraphics(args_[0], args_[1] | (args_[2] << 8), false); break;  // any density
        case '^': startGraphics((args_[0] & 1) ? 1 : 0, args_[1] | (args_[2] << 8), true); break;  // 9-pin
        case ':':
            for (int i = 0; i < 128; i++) ram_[i].defined = false;  // RAM = copy of ROM
            break;
        case '&':  // define user characters args_[1]..args_[2]; their data follows
            ucCode_ = args_[1];
            ucEnd_ = args_[2];
            ucIdx_ = 0;
            ucNlq_ = nlq_;
            ucNeed_ = ucNlq_ ? 3 : 12;
            if (ucCode_ <= ucEnd_) state_ = S_USERCHAR;
            break;
        default: break;
    }
}

// One byte of a tab-stop list (ESC D, ESC B, ESC b). Stops are column or
// line numbers in increasing order; the list ends with NUL, with a number not
// larger than the previous one, or when the maximum count is reached.
void EscpPrinter::tabByte(uint8_t b) {
    int maxTabs = tabCmd_ == 'D' ? 32 : 16;
    if (b == 0 || (tabCount_ > 0 && b <= tabLast_) || tabCount_ >= maxTabs) {
        state_ = S_NORMAL;
        if (tabCount_ == 0) {  // empty sequence clears the tabs
            if (tabCmd_ == 'D') nTabs_ = 0;
            else nVtabs_[tabChannel_] = 0;
        }
        if (b != 0 && tabCount_ >= maxTabs) feed(b);  // not part of the sequence
        return;
    }
    if (tabCount_ == 0) {
        if (tabCmd_ == 'D') nTabs_ = 0;
        else nVtabs_[tabChannel_] = 0;
    }
    tabLast_ = b;
    tabCount_++;
    if (tabCmd_ == 'D') {
        tabs_[nTabs_++] = b * pitch();
    } else {
        int ch = tabChannel_;
        vtabs_[ch][nVtabs_[ch]++] = b * lineSpacing_;
    }
}

// One byte of user-defined character data (ESC &). A draft character is an
// attribute byte (bit 7: use the top 8 pins rather than the bottom 8) and 11
// column bytes.
void EscpPrinter::userCharByte(uint8_t b) {
    if (ucIdx_ < (int)sizeof(ucBuf_)) ucBuf_[ucIdx_] = b;
    ucIdx_++;
    // NLQ definitions: a0, a1 (printing width), a2, then 3 x a1 data bytes.
    // They are consumed but rendered with the draft definition (if any).
    if (ucNlq_ && ucIdx_ == 2) ucNeed_ = 3 + 3 * b;
    if (ucIdx_ < ucNeed_) return;
    if (!ucNlq_ && ucCode_ < 128) {
        UserChar& u = ram_[ucCode_];
        u.defined = true;
        u.topPins = ucBuf_[0] >= 128;
        memcpy(u.data, ucBuf_ + 1, 11);
    }
    ucCode_++;
    ucIdx_ = 0;
    ucNeed_ = ucNlq_ ? 3 : 12;
    if (ucCode_ > ucEnd_) state_ = S_NORMAL;
}

// ---------------------------------------------------------------------------
// Characters

// The style the next character will be printed in, after applying the
// combinations the printer does not allow.
uint16_t EscpPrinter::currentFlags() const {
    bool elite = elite_, cond = cond_, emph = emph_, ds = ds_;
    if (nlq_) {
        elite = cond = false;  // NLQ prints in pica only
        ds = false;
    }
    // Manual p.48: emphasized + elite -> elite; emphasized + compressed ->
    // emphasized; all three -> compressed elite.
    if (elite) emph = false;
    else if (cond && emph) cond = false;

    uint16_t f = 0;
    if (elite) f |= F_ELITE;
    if (cond) f |= F_COND;
    if (emph) f |= F_EMPH;
    if (ds) f |= F_DS;
    if (expW_ || expSO_) f |= F_EXP;
    if (italic_) f |= F_ITALIC;
    if (ul_) f |= F_UL;
    if (script_ == 1) f |= F_SUPER;
    if (script_ == 2) f |= F_SUB;
    if (nlq_) f |= F_NLQ;
    if (ramSet_) f |= F_RAM;
    return f;
}

// Character width in 1/240 inch: 24 = 10 cpi (pica), 20 = 12 cpi (elite).
float EscpPrinter::cellWidth(uint16_t f) {
    float w;
    if (f & F_ELITE) w = (f & F_COND) ? 12.0f : 20.0f;  // 20 cpi / 12 cpi
    else w = (f & F_COND) ? CONDENSED_PITCH : 24.0f;     // 17.16 cpi / 10 cpi
    if (f & F_EXP) w *= 2;
    return w;
}

// Adds a character to the line. If it does not fit before the right margin,
// the line is printed first and the character starts a new line, as on the
// real printer.
void EscpPrinter::printChar(uint8_t code, uint16_t extraFlags) {
    uint16_t f = currentFlags() | extraFlags;
    float w = cellWidth(f);
    if (hpos_ + w > rightMargin_ + 0.01f) {
        flushLine(true);
        carriageReturn();
        lineFeed();
        f = currentFlags() | extraFlags;
        w = cellWidth(f);
    }
    if (lineN_ == MAX_LINE_CHARS) flushLine();
    PendingChar& pc = line_[lineN_++];
    pc.x = hpos_;
    pc.flags = f;
    pc.code = code;
    pc.country = country_;
    hpos_ += w;
}

// The 12 pin columns of a character: a special graphics character, a
// user-defined character, or the ROM font.
void EscpPrinter::glyphFor(const PendingChar& pc, uint16_t cols[12]) const {
    if (pc.flags & F_GRAPHIC) {
        font::graphicGlyph(pc.code, cols);
        return;
    }
    if ((pc.flags & F_RAM) && pc.code < 128 && ram_[pc.code].defined) {
        // Convert the 8-bit columns (bit 7 = top) to 9-pin masks (bit 0 = top).
        const UserChar& u = ram_[pc.code];
        for (int p = 0; p < 11; p++) {
            uint16_t m = 0;
            for (int bit = 0; bit < 8; bit++) {
                if (u.data[p] & (0x80 >> bit)) m |= 1 << (u.topPins ? bit : bit + 1);
            }
            cols[p] = m;
        }
        cols[11] = 0;
        return;
    }
    font::romGlyph(pc.code, pc.country, dip_.slashedZero, cols);
}

// The character to put in the text capture. User-defined characters can look
// like anything, so their code is used as it is.
uint32_t EscpPrinter::unicodeFor(const PendingChar& pc) const {
    if (pc.flags & F_GRAPHIC) return font::graphicUnicode(pc.code);
    if ((pc.flags & F_RAM) && pc.code < 128 && ram_[pc.code].defined) return pc.code;
    return font::romUnicode(pc.code, pc.country);
}

// Draws one character onto the raster with all its style effects, and counts
// the columns that fired and the dots printed (for the sound).
void EscpPrinter::renderChar(const PendingChar& pc, int& ncols, int& ndots) {
    uint16_t cols[12];
    glyphFor(pc, cols);
    const uint16_t f = pc.flags;
    const float s = cellWidth(f & ~F_EXP) / 12.0f;  // one cell position
    const bool exp = f & F_EXP;
    const float xs = exp ? 2 * s : s;
    const int script = (f & F_SUPER) ? 1 : (f & F_SUB) ? 2 : 0;
    const bool ds = (f & F_DS) != 0;

    // NLQ: fill the half-dot gaps between horizontally adjacent dots and
    // smooth diagonals with dots offset by half a pin.
    uint16_t fill[12] = {0}, diag[12] = {0};
    if (f & F_NLQ) {
        for (int p = 0; p + 2 < 12; p++) {
            fill[p + 1] |= cols[p] & cols[p + 2] & ~cols[p + 1];
            diag[p + 1] |= (cols[p] & (cols[p + 2] >> 1)) | ((cols[p] >> 1) & cols[p + 2]);
        }
    }

    // Prints one dot, repeated as the style requires: expanded doubles it
    // one position to the right, emphasized adds one 1/240 inch to the
    // right, double-strike one 1/216 inch lower.
    auto plot = [&](float x, int y) {
        raster_.dot(x, y);
        if (exp) raster_.dot(x + s, y);
        if (f & F_EMPH) {
            raster_.dot(x + 1, y);
            if (exp) raster_.dot(x + s + 1, y);
        }
        if (ds) {
            raster_.dot(x, y + 1);
            if (exp) raster_.dot(x + s, y + 1);
        }
    };
    // Paper row of a pin. `half` is half a pin lower (NLQ smoothing).
    auto rowOf = [&](int pin, bool half) -> int {
        if (script) {
            int base = vpos_ + (script == 2 ? 4 * PIN_ROWS : 0);
            // Script characters use half-height pin steps (manual: 0.063 inch tall).
            return base + pin * 2 + (half ? 1 : 0);
        }
        return vpos_ + pin * PIN_ROWS + (half ? 2 : 0);
    };
    // Italic: each pin row is shifted right in proportion to its height.
    auto slant = [&](int pin) -> float { return (f & F_ITALIC) ? (6 - pin) * s * 0.45f : 0.0f; };

    for (int p = 0; p < 12; p++) {
        uint16_t m = cols[p] | fill[p];
        uint16_t d = diag[p];
        if (!m && !d) continue;
        ncols++;
        float x = pc.x + p * xs;
        for (int pin = 0; pin < 9; pin++) {
            if (m & (1 << pin)) {
                plot(x + slant(pin), rowOf(pin, false));
                ndots++;
            }
            if (d & (1 << pin)) plot(x + slant(pin), rowOf(pin, true));
        }
    }

    // Underline: a row of dots across the whole cell, on the 9th pin.
    if (f & F_UL) {
        int steps = exp ? 24 : 12;
        for (int k = 0; k < steps; k++) {
            raster_.dot(pc.x + k * s, vpos_ + 8 * PIN_ROWS);
            if (ds) raster_.dot(pc.x + k * s, vpos_ + 8 * PIN_ROWS + 1);
        }
        ndots += steps / 2;
    }
}

// Prints the collected line: applies justification, draws every character,
// passes the text on and reports the head's movements. `wrapped` is true when
// the line ended because it was full (only those lines are fully justified).
void EscpPrinter::flushLine(bool wrapped) {
    if (lineN_ == 0) return;

    // NLQ justification (ESC a)
    if (justify_ != 0) {
        int last = lineN_ - 1;
        while (last >= 0 && line_[last].code == ' ' && !(line_[last].flags & F_GRAPHIC)) last--;
        if (last >= 0) {
            float end = line_[last].x + cellWidth(line_[last].flags);
            float avail = rightMargin_ - end;
            if (avail > 0) {
                if (justify_ == 1 || justify_ == 2) {
                    float shift = justify_ == 1 ? avail / 2 : avail;
                    for (int i = 0; i < lineN_; i++) line_[i].x += shift;
                } else if (wrapped) {
                    // Full justification: spread the spare space over the
                    // gaps between words.
                    int first = 0;
                    while (first < last && line_[first].code == ' ') first++;
                    int spaces = 0;
                    for (int i = first; i <= last; i++) spaces += line_[i].code == ' ';
                    if (spaces > 0) {
                        float per = avail / spaces, acc = 0;
                        for (int i = first; i <= last; i++) {
                            line_[i].x += acc;
                            if (line_[i].code == ' ') acc += per;
                        }
                    }
                }
            }
        }
    }

    // Render, capture text and collect the mechanical events for the line.
    struct Ev {
        float x0, x1;
        int ncols, dots;
        uint8_t speed;
    };
    static Ev ev[MAX_LINE_CHARS];
    int nev = 0;
    bool twoPass = false;
    for (int i = 0; i < lineN_; i++) {
        const PendingChar& pc = line_[i];
        float w = cellWidth(pc.flags);
        int ncols = 0, dots = 0;
        renderChar(pc, ncols, dots);
        if (text_) text_->placeChar(pc.x, w, unicodeFor(pc));
        if (ncols > 0) {
            uint8_t speed = (pc.flags & F_NLQ) ? SPEED_NLQ
                            : (halfSpeed_ || (pc.flags & F_EMPH)) ? SPEED_HALF
                                                                  : SPEED_DRAFT;
            ev[nev++] = {pc.x, pc.x + w, ncols, dots, speed};
        }
        if (pc.flags & (F_DS | F_NLQ | F_SUPER | F_SUB)) twoPass = true;
    }
    lineN_ = 0;

    if (!mech_ || nev == 0) {
        unidirOnce_ = false;
        return;
    }
    // Head movement. Like the real printer, print in whichever direction is
    // nearer the head's current position, unless unidirectional printing is
    // on. Double-strike, NLQ and scripts take a second pass, in the other
    // direction, after a 1/216 inch paper step.
    float minX = ev[0].x0, maxX = ev[nev - 1].x1;
    bool ltr = unidir_ || unidirOnce_ || fabsf(mechX_ - minX) <= fabsf(mechX_ - maxX);
    unidirOnce_ = false;
    for (int pass = 0; pass < (twoPass ? 2 : 1); pass++) {
        if (pass == 1) {
            mech(MECH_FEED, 0, 0, 1, 0, 0);
            if (!unidir_) ltr = !ltr;
        }
        float start = ltr ? minX : maxX;
        if (fabsf(mechX_ - start) > 1) mech(MECH_MOVE, SPEED_DRAFT, mechX_, start, 0, 0);
        for (int k = 0; k < nev; k++) {
            const Ev& e = ev[ltr ? k : nev - 1 - k];
            if (ltr) mech(MECH_FIRE, e.speed, e.x0, e.x1, e.ncols, e.dots);
            else mech(MECH_FIRE, e.speed, e.x1, e.x0, e.ncols, e.dots);
        }
        mechX_ = ltr ? maxX : minX;
    }
}

// ---------------------------------------------------------------------------
// Paper movement

// Paper and head positions only change here; the line has already been
// printed by the caller.
void EscpPrinter::carriageReturn() {
    hpos_ = leftMargin_;
}

// Feeds the paper `rows`/216 inch, starting a new page whenever the form
// length is passed.
void EscpPrinter::advance(int rows) {
    if (rows <= 0) return;
    mech(MECH_FEED, 0, 0, (float)rows, 0, 0);
    vpos_ += rows;
    raster_.releaseAbove(vpos_);  // nothing can be printed above the head any more
    while (vpos_ >= pageLen_) {
        raster_.finishPage(pageLen_);
        vpos_ -= pageLen_;
    }
}

// One line at the current spacing; then, if skip-over-perforation is on and
// the bottom margin has been reached, on to the next page.
void EscpPrinter::lineFeed() {
    expSO_ = false;  // one-line expanded (SO) ends with the line
    advance(lineSpacing_);
    if (text_) text_->lineFeed();
    if (skipPerf_ > 0 && vpos_ > 0 && vpos_ >= pageLen_ - skipPerf_) formFeed();
}

// To the top of the next form.
void EscpPrinter::formFeed() {
    expSO_ = false;
    int rows = pageLen_ - vpos_;
    mech(MECH_FEED, 0, 0, (float)rows, 0, 0);
    raster_.finishPage(pageLen_);
    vpos_ = 0;
    if (text_) text_->formFeed();
}

// To the next vertical tab stop of the current channel; a line feed if the
// channel has none, a form feed if there is none further down this page.
void EscpPrinter::verticalTab() {
    expSO_ = false;
    int ch = vChannel_;
    if (nVtabs_[ch] == 0) {
        lineFeed();
        return;
    }
    for (int i = 0; i < nVtabs_[ch]; i++) {
        int t = vtabs_[ch][i];
        if (t > vpos_ && t < pageLen_) {
            int lines = lineSpacing_ > 0 ? (t - vpos_ + lineSpacing_ / 2) / lineSpacing_ : 1;
            advance(t - vpos_);
            if (text_) {
                for (int k = 0; k < (lines < 1 ? 1 : lines); k++) text_->lineFeed();
            }
            return;
        }
    }
    formFeed();
}

// Makes the current paper position the top of form (power-on, ESC @, ESC C).
// Whatever has been printed so far is ended as a page of its own.
void EscpPrinter::setTopOfForm() {
    if (vpos_ > 0) raster_.finishPage(vpos_);
    vpos_ = 0;
}

// ---------------------------------------------------------------------------
// Bit-image graphics
//
// Each data byte is one column of 8 pins, bit 7 = top pin. With ESC ^ each
// column takes two bytes: the first for the top 8 pins, bit 7 of the second
// for the 9th. Columns are drawn as they arrive, starting at the current
// position; afterwards the print position is just after the last column.

void EscpPrinter::startGraphics(int mode, int columns, bool ninePin) {
    flushLine();
    graphStep_ = densityStep(mode);
    graphSpeed_ = densitySpeed(mode);
    graphNine_ = ninePin;
    graphHaveFirst_ = false;
    graphRemaining_ = columns * (ninePin ? 2 : 1);
    graphX_ = hpos_;
    chunkX0_ = hpos_;
    chunkCols_ = chunkDots_ = 0;
    if (graphRemaining_ > 0) state_ = S_GRAPHICS;
}

void EscpPrinter::graphicsByte(uint8_t b) {
    graphRemaining_--;
    if (graphNine_) {
        if (!graphHaveFirst_) {
            graphFirst_ = b;
            graphHaveFirst_ = true;
        } else {
            graphHaveFirst_ = false;
            uint16_t pins = 0;
            for (int bit = 0; bit < 8; bit++) {
                if (graphFirst_ & (0x80 >> bit)) pins |= 1 << bit;
            }
            if (b & 0x80) pins |= 1 << 8;
            graphicsColumn(pins);
        }
    } else {
        uint16_t pins = 0;
        for (int bit = 0; bit < 8; bit++) {
            if (b & (0x80 >> bit)) pins |= 1 << bit;
        }
        graphicsColumn(pins);
    }
    if (graphRemaining_ <= 0) {
        flushGraphicsChunk(true);
        state_ = S_NORMAL;
    }
}

// Draws one column at graphX_ and moves on. For the sound, columns are
// reported in groups of GRAPHICS_CHUNK, not one event per column.
void EscpPrinter::graphicsColumn(uint16_t pins) {
    // Columns beyond the right margin are discarded.
    if (graphX_ < rightMargin_) {
        int dots = 0;
        for (int pin = 0; pin < 9; pin++) {
            if (pins & (1 << pin)) {
                raster_.dot(graphX_, vpos_ + pin * PIN_ROWS);
                dots++;
            }
        }
        if (dots) {
            chunkCols_++;
            chunkDots_ += dots;
        }
    }
    graphX_ += graphStep_;
    if (graphX_ - chunkX0_ >= GRAPHICS_CHUNK * graphStep_) flushGraphicsChunk(false);
}

// Reports the columns drawn since the last report as one head movement.
void EscpPrinter::flushGraphicsChunk(bool final) {
    float end = graphX_ < rightMargin_ ? graphX_ : rightMargin_;
    if (chunkCols_ > 0) {
        // Graphics always print left to right.
        if (fabsf(mechX_ - chunkX0_) > 1) mech(MECH_MOVE, SPEED_DRAFT, mechX_, chunkX0_, 0, 0);
        mech(MECH_FIRE, graphSpeed_, chunkX0_, end, chunkCols_, chunkDots_);
        mechX_ = end;
    }
    chunkX0_ = graphX_;
    chunkCols_ = chunkDots_ = 0;
    if (final) hpos_ = end;
}

// ---------------------------------------------------------------------------
// Mechanical events

// Packs and sends one event; positions are rounded and clamped to 16 bits.
void EscpPrinter::mech(uint8_t type, uint8_t speed, float x0, float x1, int ncols, int dots) {
    if (!mech_) return;
    auto clamp16 = [](float v) -> uint16_t {
        if (v < 0) return 0;
        if (v > 65535) return 65535;
        return (uint16_t)lroundf(v);
    };
    MechEvent e;
    e.type = type;
    e.speed = speed;
    e.ncols = (uint16_t)(ncols > 65535 ? 65535 : ncols);
    e.x0 = clamp16(x0);
    e.x1 = clamp16(x1);
    e.dots = (uint16_t)(dots > 65535 ? 65535 : dots);
    mech_->push(e);
}
