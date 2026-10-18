// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Streaming 1-bit image writers. Rows arrive top to bottom; the height is
// patched into the header when the image is closed, so the page length does
// not need to be known in advance.
#pragma once
#include <stdint.h>

#include "sinks.h"

class ImageWriter {
public:
    virtual ~ImageWriter() {}
    virtual bool begin(ByteSink* out, uint32_t width, uint32_t dpi) = 0;
    // MSB-first bits, 1 = ink.
    virtual void writeRow(const uint8_t* bits) = 0;
    // Finalises the file (does not close the sink).
    virtual bool end() = 0;
    virtual uint32_t rows() const = 0;
};

// PNG, 1-bit greyscale, "Up" filter + run-length deflate with fixed Huffman
// codes. Blank paper compresses to almost nothing; a dense text page is
// typically 50-100 KB.
class PngWriter : public ImageWriter {
public:
    PngWriter();
    ~PngWriter() override;
    bool begin(ByteSink* out, uint32_t width, uint32_t dpi) override;
    void writeRow(const uint8_t* bits) override;
    bool end() override;
    uint32_t rows() const override { return height_; }

private:
    void deflateByte(uint8_t b);
    void flushRun();
    void putBits(uint32_t value, int count);
    void putHuffman(uint32_t code, int len);
    void literal(uint8_t v);
    void match(int len);
    void outByte(uint8_t b);
    void flushIdat();
    void chunk(const char* type, const uint8_t* data, uint32_t len);

    ByteSink* out_ = nullptr;
    uint32_t width_ = 0, height_ = 0, rowBytes_ = 0;
    uint8_t* prev_ = nullptr;
    uint8_t* cur_ = nullptr;
    bool ok_ = true;

    // deflate state
    int lastByte_ = -1;
    int run_ = 0;
    uint32_t bitBuf_ = 0;
    int bitCount_ = 0;
    uint32_t adlerA_ = 1, adlerB_ = 0;

    static constexpr int IDAT_SIZE = 4096;
    uint8_t idat_[IDAT_SIZE];
    int idatLen_ = 0;
};

// Windows BMP, 1 bit per pixel, uncompressed, top-down.
class BmpWriter : public ImageWriter {
public:
    bool begin(ByteSink* out, uint32_t width, uint32_t dpi) override;
    void writeRow(const uint8_t* bits) override;
    bool end() override;
    uint32_t rows() const override { return height_; }

private:
    ByteSink* out_ = nullptr;
    uint32_t width_ = 0, height_ = 0, stride_ = 0, dpi_ = 0;
    bool ok_ = true;
};
