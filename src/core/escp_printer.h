// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Epson LX-80 command interpreter (ESC/P as implemented by the LX-80, per the
// 1984 user's manual, appendix B) driving a banded raster, a text capture
// and a mechanical event stream.
//
// Units: horizontal positions are in 1/240 inch from column 0 (the left edge
// of the 8 inch print area); vertical positions are in 1/216 inch from the
// top of the current form.
#pragma once
#include <stdint.h>

#include "raster.h"
#include "sinks.h"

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
    void feed(uint8_t b);
    // End of a print job: prints the line buffer, ends the page and moves the
    // paper to a fresh top of form for the next job.
    void endJob();

    // Level of the host's /AUTO FEED XT line (true = asserted): CR implies LF.
    void setAutoFeedLine(bool asserted) { autoFeedPin_ = asserted; }
    bool deselected() const { return deselected_; }

private:
    enum State : uint8_t { S_NORMAL, S_ESC, S_ARGS, S_TABS, S_GRAPHICS, S_USERCHAR };

    enum Flags : uint16_t {
        F_ELITE = 1 << 0,
        F_COND = 1 << 1,
        F_EMPH = 1 << 2,
        F_DS = 1 << 3,
        F_EXP = 1 << 4,
        F_ITALIC = 1 << 5,
        F_UL = 1 << 6,
        F_SUPER = 1 << 7,
        F_SUB = 1 << 8,
        F_NLQ = 1 << 9,
        F_RAM = 1 << 10,
        F_GRAPHIC = 1 << 11,
    };

    struct PendingChar {
        float x;
        uint16_t flags;
        uint8_t code;
        uint8_t country;
    };

    struct UserChar {
        bool defined;
        bool topPins;
        uint8_t data[11];
    };

    void resetModes();
    void normal(uint8_t b);
    void control(uint8_t c);
    void escape(uint8_t c);
    void needArgs(uint8_t cmd, int n);
    void execArgs();
    void tabByte(uint8_t b);
    void graphicsByte(uint8_t b);
    void userCharByte(uint8_t b);

    uint16_t currentFlags() const;
    static float cellWidth(uint16_t flags);
    float pitch() const { return cellWidth(currentFlags() & ~F_EXP); }

    void printChar(uint8_t code, uint16_t extraFlags);
    void flushLine(bool wrapped = false);
    void renderChar(const PendingChar& pc, int& ncols, int& ndots);
    void glyphFor(const PendingChar& pc, uint16_t cols[12]) const;
    uint32_t unicodeFor(const PendingChar& pc) const;

    void carriageReturn();
    void lineFeed();
    void advance(int rows);
    void formFeed();
    void verticalTab();
    void setTopOfForm();

    void startGraphics(int mode, int columns, bool ninePin);
    void graphicsColumn(uint16_t pins);
    void flushGraphicsChunk(bool final);

    void mech(uint8_t type, uint8_t speed, float x0, float x1, int ncols, int dots);

    Raster& raster_;
    TextSink* text_ = nullptr;
    MechSink* mech_ = nullptr;
    DipSwitches dip_;
    bool autoFeedPin_ = false;

    // parser
    State state_ = S_NORMAL;
    uint8_t cmd_ = 0;
    int need_ = 0, have_ = 0;
    uint8_t args_[4];

    // tab collection
    uint8_t tabCmd_ = 0, tabChannel_ = 0, tabLast_ = 0;
    int tabCount_ = 0;

    // graphics
    int graphRemaining_ = 0;
    float graphStep_ = 4, graphX_ = 0, chunkX0_ = 0;
    bool graphNine_ = false, graphHaveFirst_ = false;
    uint8_t graphFirst_ = 0, graphSpeed_ = 0;
    int chunkCols_ = 0, chunkDots_ = 0;

    // user-defined characters
    int ucCode_ = 0, ucEnd_ = 0, ucIdx_ = 0, ucNeed_ = 0;
    bool ucNlq_ = false;
    uint8_t ucBuf_[12];
    UserChar ram_[128];

    // print modes
    bool elite_, cond_, emph_, ds_, expW_, expSO_, italic_, ul_, nlq_;
    uint8_t script_;  // 0 off, 1 superscript, 2 subscript
    bool halfSpeed_, unidir_, unidirOnce_, graphChars_, ramSet_;
    bool deselected_ = false;
    uint8_t country_, justify_;
    uint8_t graphMap_[4];  // ESC K, L, Y, Z

    // format
    int lineSpacing_;  // rows
    int pageLen_;      // rows
    int skipPerf_;     // rows
    float leftMargin_, rightMargin_;
    float tabs_[32];
    int nTabs_;
    int vtabs_[8][16];
    int nVtabs_[8];
    uint8_t vChannel_;

    // position
    float hpos_ = 0;
    int vpos_ = 0;
    float mechX_ = 0;

    static constexpr int MAX_LINE_CHARS = 320;
    PendingChar line_[MAX_LINE_CHARS];
    int lineN_ = 0;
};
