// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Epson LX-80 command interpreter (ESC/P as implemented by the LX-80, per the
// 1984 user's manual, appendix B) driving a banded raster, a text capture
// and a mechanical event stream.
//
// How it works: bytes arrive one at a time through feed(). A small state
// machine (State) separates printable characters from control codes and ESC
// sequences, and collects the parameters and data that follow some commands.
// Printable characters are not drawn straight away but collected for the
// current line (line_), because some settings (justification, the print
// speed) only make sense for the whole line. When the line ends (CR, LF, a
// full line, a page break ...) flushLine() draws every character's dots onto
// the Raster, passes the text to the TextSink and reports the head's journey
// to the MechSink. Bit-image graphics are drawn as they arrive.
//
// Only the commands listed in the LX-80 manual are implemented. Other ESC
// sequences are ignored (the byte after ESC is dropped), so a document
// prepared for a later Epson printer still prints, without those features.
//
// Units: horizontal positions are in 1/240 inch from column 0 (the left edge
// of the 8 inch print area); vertical positions are in 1/216 inch from the
// top of the current form.
#pragma once
#include <stdint.h>

#include "raster.h"
#include "sinks.h"

// The printer's DIP switches. A real LX-80 reads them at power-on and when
// reset (ESC @ or /INIT); here they come from the web page settings.
struct DipSwitches {
    uint8_t country = 0;        // SW 1-6..1-8
    bool formLength12 = false;  // SW 1-4: 12 inch forms instead of 11
    bool nlq = false;           // SW 1-2: power up in NLQ
    bool condensed = false;     // SW 1-1: power up in condensed
    bool beeper = true;         // SW 2-4 (OFF = beeper sounds)
    bool autoLineFeed = false;  // SW 2-3: CR implies LF
    bool softwareSelect = true; // SW 2-2 OFF: DC1/DC3 select/deselect the printer
    bool slashedZero = false;   // SW 2-1
};

class EscpPrinter {
public:
    explicit EscpPrinter(Raster& raster);

    void setTextSink(TextSink* t) { text_ = t; }
    void setMechSink(MechSink* m) { mech_ = m; }
    void setDip(const DipSwitches& d) { dip_ = d; }
    const DipSwitches& dip() const { return dip_; }

    void powerOn();      // full reset including user-defined characters
    void initSignal();   // /INIT line pulsed low by the host
    void feed(uint8_t b);  // one byte from the computer
    // End of a print job: prints the line buffer, ends the page and moves the
    // paper to a fresh top of form for the next job.
    void endJob();

    // Level of the host's /AUTO FEED XT line (true = asserted): CR implies LF.
    void setAutoFeedLine(bool asserted) { autoFeedPin_ = asserted; }
    bool deselected() const { return deselected_; }

private:
    // What the next byte means.
    enum State : uint8_t {
        S_NORMAL,    // a character or control code
        S_ESC,       // the command letter after ESC
        S_ARGS,      // fixed-length parameters of the command in cmd_
        S_TABS,      // a list of tab stops ending in NUL (ESC D, ESC B, ESC b)
        S_GRAPHICS,  // bit-image data (ESC K/L/Y/Z/* /^)
        S_USERCHAR,  // user-defined character data (ESC &)
    };

    // The print style a character was printed in, kept with each character
    // of the line.
    enum Flags : uint16_t {
        F_ELITE = 1 << 0,     // 12 characters per inch (else pica, 10)
        F_COND = 1 << 1,      // condensed (17.16 or 20 cpi)
        F_EMPH = 1 << 2,      // emphasized: each column printed twice, half a dot apart
        F_DS = 1 << 3,        // double-strike: a second pass 1/216 inch lower
        F_EXP = 1 << 4,       // expanded: double width
        F_ITALIC = 1 << 5,
        F_UL = 1 << 6,        // underline
        F_SUPER = 1 << 7,     // superscript
        F_SUB = 1 << 8,       // subscript
        F_NLQ = 1 << 9,       // near letter quality
        F_RAM = 1 << 10,      // user-defined character set selected
        F_GRAPHIC = 1 << 11,  // codes 128-159 are the special graphics characters
    };

    // A character waiting on the current line.
    struct PendingChar {
        float x;          // left edge of its cell, 1/240 inch
        uint16_t flags;   // Flags in force when it was received
        uint8_t code;
        uint8_t country;  // international character set in force
    };

    // A user-defined character (ESC &): 11 columns of 8 pins, using either the
    // top 8 or the bottom 8 of the 9 pins.
    struct UserChar {
        bool defined;
        bool topPins;
        uint8_t data[11];
    };

    // Byte handling, one function per State.
    void resetModes();
    void normal(uint8_t b);
    void control(uint8_t c);
    void escape(uint8_t c);
    void needArgs(uint8_t cmd, int n);
    void execArgs();
    void tabByte(uint8_t b);
    void graphicsByte(uint8_t b);
    void userCharByte(uint8_t b);

    // Character layout and drawing.
    uint16_t currentFlags() const;
    static float cellWidth(uint16_t flags);  // width of one character, 1/240 inch
    float pitch() const { return cellWidth(currentFlags() & ~F_EXP); }

    void printChar(uint8_t code, uint16_t extraFlags);
    void flushLine(bool wrapped = false);
    void renderChar(const PendingChar& pc, int& ncols, int& ndots);
    void glyphFor(const PendingChar& pc, uint16_t cols[12]) const;
    uint32_t unicodeFor(const PendingChar& pc) const;

    // Paper and carriage movement.
    void carriageReturn();
    void lineFeed();
    void advance(int rows);
    void formFeed();
    void verticalTab();
    void setTopOfForm();

    // Bit-image graphics.
    void startGraphics(int mode, int columns, bool ninePin);
    void graphicsColumn(uint16_t pins);
    void flushGraphicsChunk(bool final);

    // Reports a mechanical event to the MechSink (sound and pacing).
    void mech(uint8_t type, uint8_t speed, float x0, float x1, int ncols, int dots);

    Raster& raster_;
    TextSink* text_ = nullptr;
    MechSink* mech_ = nullptr;
    DipSwitches dip_;
    bool autoFeedPin_ = false;

    // parser
    State state_ = S_NORMAL;
    uint8_t cmd_ = 0;          // the ESC command whose parameters are being collected
    int need_ = 0, have_ = 0;  // parameters needed / received so far
    uint8_t args_[4];

    // tab collection (ESC D, ESC B, ESC b)
    uint8_t tabCmd_ = 0, tabChannel_ = 0, tabLast_ = 0;
    int tabCount_ = 0;

    // graphics: columns still to come, the step between columns (1/240 inch)
    // and the current position. Columns are reported to the MechSink in
    // chunks (chunkX0_, chunkCols_, chunkDots_) rather than one by one.
    int graphRemaining_ = 0;
    float graphStep_ = 4, graphX_ = 0, chunkX0_ = 0;
    bool graphNine_ = false, graphHaveFirst_ = false;  // ESC ^: 2 bytes per column
    uint8_t graphFirst_ = 0, graphSpeed_ = 0;
    int chunkCols_ = 0, chunkDots_ = 0;

    // user-defined characters (ESC &): range being defined and progress
    int ucCode_ = 0, ucEnd_ = 0, ucIdx_ = 0, ucNeed_ = 0;
    bool ucNlq_ = false;
    uint8_t ucBuf_[12];
    UserChar ram_[128];  // the download character RAM, one per code 0-127

    // print modes, as set by the commands
    bool elite_, cond_, emph_, ds_, expW_, expSO_, italic_, ul_, nlq_;  // expSO_: one-line expanded (SO)
    uint8_t script_;  // 0 off, 1 superscript, 2 subscript
    bool halfSpeed_, unidir_, unidirOnce_, graphChars_, ramSet_;
    bool deselected_ = false;  // DC3 received: ignore everything until DC1
    uint8_t country_, justify_;
    uint8_t graphMap_[4];  // density used by ESC K, L, Y, Z (changeable with ESC ?)

    // format
    int lineSpacing_;  // rows (1/216 inch)
    int pageLen_;      // rows
    int skipPerf_;     // rows left blank at the bottom of each form (ESC N); 0 = off
    float leftMargin_, rightMargin_;  // 1/240 inch
    float tabs_[32];   // horizontal tab stops, 1/240 inch
    int nTabs_;
    int vtabs_[8][16];  // vertical tab stops for each of the 8 channels, rows
    int nVtabs_[8];
    uint8_t vChannel_;  // channel used by VT

    // position
    float hpos_ = 0;   // where the next character goes, 1/240 inch
    int vpos_ = 0;     // current line, rows from the top of form
    float mechX_ = 0;  // where the physical head is (for the sound timing)

    // the line being collected
    static constexpr int MAX_LINE_CHARS = 320;
    PendingChar line_[MAX_LINE_CHARS];
    int lineN_ = 0;
};
