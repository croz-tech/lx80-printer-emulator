// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Host-side test harness: runs the emulation core on a PC.
//
//   lx80host [-b] [-c] [-t rows] [input.prn] [outprefix]
//
// Without an input file the built-in self-test page is printed.
// Writes <outprefix>_pNN.png (or .bmp with -b) and <outprefix>.txt.
// -c crops pages after the last printed line.
// -t rows sets the paper above top of form in 1/216 inch (default 54 = 1/4 inch).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "../../src/core/escp_printer.h"
#include "../../src/core/image_writer.h"
#include "../../src/core/raster.h"
#include "../../src/core/testpage.h"
#include "../../src/core/text_writer.h"

class StdioSink : public ByteSink {
public:
    explicit StdioSink(const std::string& path) { f_ = fopen(path.c_str(), "w+b"); }
    ~StdioSink() override { close(); }
    bool ok() const { return f_ != nullptr; }
    size_t write(const uint8_t* d, size_t n) override { return f_ ? fwrite(d, 1, n, f_) : 0; }
    bool seek(uint32_t pos) override { return f_ && fseek(f_, pos, SEEK_SET) == 0; }
    void close() override {
        if (f_) fclose(f_);
        f_ = nullptr;
    }

private:
    FILE* f_ = nullptr;
};

class FilePages : public PageListener {
public:
    FilePages(std::string prefix, bool bmp) : prefix_(std::move(prefix)), bmp_(bmp) {}
    bool pageBegin() override {
        char name[512];
        snprintf(name, sizeof(name), "%s_p%02d.%s", prefix_.c_str(), ++page_, bmp_ ? "bmp" : "png");
        sink_ = new StdioSink(name);
        writer_ = bmp_ ? (ImageWriter*)new BmpWriter() : (ImageWriter*)new PngWriter();
        writer_->begin(sink_, Raster::PAPER_WIDTH_PX, Raster::DPI);
        printf("page %d -> %s\n", page_, name);
        return true;
    }
    void pageRow(const uint8_t* bits) override { writer_->writeRow(bits); }
    void pageEnd() override {
        writer_->end();
        printf("  %u rows\n", writer_->rows());
        delete writer_;
        delete sink_;
        writer_ = nullptr;
        sink_ = nullptr;
    }

private:
    std::string prefix_;
    bool bmp_;
    int page_ = 0;
    StdioSink* sink_ = nullptr;
    ImageWriter* writer_ = nullptr;
};

class CountingMech : public MechSink {
public:
    void push(const MechEvent& e) override { counts[e.type & 7]++; }
    int counts[8] = {0};
};

int main(int argc, char** argv) {
    bool bmp = false, crop = false;
    int topOffset = 54;
    std::vector<std::string> pos;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-b")) bmp = true;
        else if (!strcmp(argv[i], "-c")) crop = true;
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) topOffset = atoi(argv[++i]);
        else pos.push_back(argv[i]);
    }
    std::string data;
    if (!pos.empty() && pos[0] != "-") {
        FILE* f = fopen(pos[0].c_str(), "rb");
        if (!f) {
            perror(pos[0].c_str());
            return 1;
        }
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
        fclose(f);
    } else {
        data = buildTestPage();
    }
    std::string prefix = pos.size() > 1 ? pos[1] : "out";

    static Raster raster;
    FilePages pages(prefix, bmp);
    raster.setListener(&pages);
    raster.setCrop(crop);
    raster.setTopOffset(topOffset);

    StdioSink textFile(prefix + ".txt");
    TextWriter text;
    text.begin(&textFile);
    CountingMech mech;

    static EscpPrinter printer(raster);
    printer.setTextSink(&text);
    printer.setMechSink(&mech);
    printer.powerOn();
    for (unsigned char c : data) printer.feed(c);
    printer.endJob();
    text.end();
    printf("%zu bytes in, text %u bytes, mech events: move %d fire %d feed %d beep %d\n", data.size(),
           text.bytesWritten(), mech.counts[MECH_MOVE], mech.counts[MECH_FIRE], mech.counts[MECH_FEED],
           mech.counts[MECH_BEEP]);
    return 0;
}
