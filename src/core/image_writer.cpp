// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "image_writer.h"

#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// CRC-32 (PNG chunks)

static uint32_t crcTable[256];
static bool crcReady = false;

static void crcInit() {
    if (crcReady) return;
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
    crcReady = true;
}

static uint32_t crcUpdate(uint32_t crc, const uint8_t* buf, uint32_t len) {
    crc = ~crc;
    for (uint32_t i = 0; i < len; i++) crc = crcTable[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

static void be32(uint8_t* p, uint32_t v) {
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

static void le32(uint8_t* p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static void le16(uint8_t* p, uint16_t v) {
    p[0] = v;
    p[1] = v >> 8;
}

// ---------------------------------------------------------------------------
// PNG

static const uint16_t LEN_BASE[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                      31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                      2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

PngWriter::PngWriter() {}

PngWriter::~PngWriter() {
    free(prev_);
    free(cur_);
}

bool PngWriter::begin(ByteSink* out, uint32_t width, uint32_t dpi) {
    crcInit();
    out_ = out;
    width_ = width;
    height_ = 0;
    rowBytes_ = (width + 7) / 8;
    free(prev_);
    free(cur_);
    prev_ = (uint8_t*)calloc(rowBytes_, 1);
    cur_ = (uint8_t*)calloc(rowBytes_, 1);
    ok_ = prev_ && cur_;
    lastByte_ = -1;
    run_ = 0;
    bitBuf_ = 0;
    bitCount_ = 0;
    adlerA_ = 1;
    adlerB_ = 0;
    idatLen_ = 0;
    if (!ok_) return false;

    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (out_->write(sig, 8) != 8) ok_ = false;

    uint8_t ihdr[13];
    be32(ihdr, width);
    be32(ihdr + 4, 0);  // height patched in end()
    ihdr[8] = 1;        // bit depth
    ihdr[9] = 0;        // greyscale
    ihdr[10] = 0;       // deflate
    ihdr[11] = 0;       // adaptive filtering
    ihdr[12] = 0;       // no interlace
    chunk("IHDR", ihdr, 13);

    uint8_t phys[9];
    uint32_t ppm = (uint32_t)(dpi / 0.0254 + 0.5);
    be32(phys, ppm);
    be32(phys + 4, ppm);
    phys[8] = 1;  // metres
    chunk("pHYs", phys, 9);

    // zlib header (deflate, 32K window, no dictionary, fastest)
    outByte(0x78);
    outByte(0x01);
    // one long fixed-Huffman block (BFINAL=0, BTYPE=01)
    putBits(0, 1);
    putBits(1, 2);
    return ok_;
}

void PngWriter::writeRow(const uint8_t* bits) {
    if (!ok_) return;
    // PNG greyscale: 0 = black, so invert the ink bits.
    for (uint32_t i = 0; i < rowBytes_; i++) cur_[i] = ~bits[i];
    uint32_t pad = rowBytes_ * 8 - width_;
    if (pad) cur_[rowBytes_ - 1] |= (uint8_t)((1u << pad) - 1);

    deflateByte(2);  // filter type "Up"
    adlerA_ += 2;
    adlerB_ += adlerA_;
    for (uint32_t i = 0; i < rowBytes_; i++) {
        uint8_t f = (uint8_t)(cur_[i] - prev_[i]);
        deflateByte(f);
        adlerA_ += f;
        adlerB_ += adlerA_;
    }
    adlerA_ %= 65521;
    adlerB_ %= 65521;

    uint8_t* t = prev_;
    prev_ = cur_;
    cur_ = t;
    height_++;
}

bool PngWriter::end() {
    if (!out_) return false;
    flushRun();
    putHuffman(0, 7);  // end of block
    putBits(1, 1);     // final, empty fixed block
    putBits(1, 2);
    putHuffman(0, 7);
    if (bitCount_ > 0) {
        outByte((uint8_t)bitBuf_);
        bitBuf_ = 0;
        bitCount_ = 0;
    }
    uint32_t adler = (adlerB_ << 16) | adlerA_;
    outByte(adler >> 24);
    outByte(adler >> 16);
    outByte(adler >> 8);
    outByte(adler);
    flushIdat();
    chunk("IEND", nullptr, 0);

    // Patch the height into IHDR and recompute its CRC.
    uint8_t ihdr[17];
    memcpy(ihdr, "IHDR", 4);
    be32(ihdr + 4, width_);
    be32(ihdr + 8, height_);
    ihdr[12] = 1;
    ihdr[13] = 0;
    ihdr[14] = 0;
    ihdr[15] = 0;
    ihdr[16] = 0;
    uint8_t h[4], c[4];
    be32(h, height_);
    be32(c, crcUpdate(0, ihdr, 17));
    if (!out_->seek(20) || out_->write(h, 4) != 4) ok_ = false;
    if (!out_->seek(29) || out_->write(c, 4) != 4) ok_ = false;
    out_ = nullptr;
    return ok_;
}

void PngWriter::chunk(const char* type, const uint8_t* data, uint32_t len) {
    uint8_t hdr[8];
    be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    uint32_t crc = crcUpdate(0, hdr + 4, 4);
    if (len) crc = crcUpdate(crc, data, len);  // crcUpdate chains: ~(~crc) continues
    uint8_t tail[4];
    be32(tail, crc);
    if (out_->write(hdr, 8) != 8) ok_ = false;
    if (len && out_->write(data, len) != len) ok_ = false;
    if (out_->write(tail, 4) != 4) ok_ = false;
}

void PngWriter::outByte(uint8_t b) {
    idat_[idatLen_++] = b;
    if (idatLen_ == IDAT_SIZE) flushIdat();
}

void PngWriter::flushIdat() {
    if (idatLen_ == 0) return;
    chunk("IDAT", idat_, idatLen_);
    idatLen_ = 0;
}

void PngWriter::putBits(uint32_t value, int count) {
    bitBuf_ |= value << bitCount_;
    bitCount_ += count;
    while (bitCount_ >= 8) {
        outByte((uint8_t)bitBuf_);
        bitBuf_ >>= 8;
        bitCount_ -= 8;
    }
}

void PngWriter::putHuffman(uint32_t code, int len) {
    // Huffman codes are sent most significant bit first.
    uint32_t rev = 0;
    for (int i = 0; i < len; i++) rev |= ((code >> i) & 1) << (len - 1 - i);
    putBits(rev, len);
}

void PngWriter::literal(uint8_t v) {
    if (v < 144) putHuffman(0x30 + v, 8);
    else putHuffman(0x190 + (v - 144), 9);
}

void PngWriter::match(int len) {
    int i = 28;
    while (LEN_BASE[i] > len) i--;
    int sym = 257 + i;
    if (sym < 280) putHuffman(sym - 256, 7);
    else putHuffman(0xC0 + (sym - 280), 8);
    if (LEN_EXTRA[i]) putBits(len - LEN_BASE[i], LEN_EXTRA[i]);
    putBits(0, 5);  // distance code 0 = distance 1
}

void PngWriter::flushRun() {
    if (run_ == 0) return;
    if (run_ < 3) {
        for (int i = 0; i < run_; i++) literal((uint8_t)lastByte_);
    } else {
        match(run_);
    }
    run_ = 0;
}

void PngWriter::deflateByte(uint8_t b) {
    if ((int)b == lastByte_ && run_ < 258) {
        run_++;
        return;
    }
    flushRun();
    if ((int)b == lastByte_) {
        run_ = 1;  // run hit the maximum match length; start a new one
        return;
    }
    literal(b);
    lastByte_ = b;
}

// ---------------------------------------------------------------------------
// BMP

static constexpr uint32_t BMP_HEADER = 14 + 40 + 8;

bool BmpWriter::begin(ByteSink* out, uint32_t width, uint32_t dpi) {
    out_ = out;
    width_ = width;
    height_ = 0;
    dpi_ = dpi;
    stride_ = ((width + 31) / 32) * 4;
    ok_ = true;

    uint8_t h[BMP_HEADER];
    memset(h, 0, sizeof(h));
    h[0] = 'B';
    h[1] = 'M';
    le32(h + 2, BMP_HEADER);  // file size, patched in end()
    le32(h + 10, BMP_HEADER);
    le32(h + 14, 40);
    le32(h + 18, width);
    le32(h + 22, 0);  // height, patched in end() (negative = top-down)
    le16(h + 26, 1);
    le16(h + 28, 1);  // 1 bpp
    le32(h + 30, 0);  // BI_RGB
    le32(h + 34, 0);
    uint32_t ppm = (uint32_t)(dpi / 0.0254 + 0.5);
    le32(h + 38, ppm);
    le32(h + 42, ppm);
    le32(h + 46, 2);
    le32(h + 50, 2);
    // palette: index 0 white, index 1 black
    h[54] = 0xFF;
    h[55] = 0xFF;
    h[56] = 0xFF;
    if (out_->write(h, sizeof(h)) != sizeof(h)) ok_ = false;
    return ok_;
}

void BmpWriter::writeRow(const uint8_t* bits) {
    if (!ok_) return;
    uint8_t row[(2400 + 31) / 32 * 4];
    uint32_t n = (width_ + 7) / 8;
    if (stride_ > sizeof(row)) {
        ok_ = false;
        return;
    }
    memcpy(row, bits, n);
    memset(row + n, 0, stride_ - n);
    uint32_t pad = n * 8 - width_;
    if (pad) row[n - 1] &= (uint8_t)(0xFF << pad);
    if (out_->write(row, stride_) != stride_) ok_ = false;
    height_++;
}

bool BmpWriter::end() {
    if (!out_) return false;
    uint8_t v[4];
    le32(v, BMP_HEADER + stride_ * height_);
    if (!out_->seek(2) || out_->write(v, 4) != 4) ok_ = false;
    le32(v, (uint32_t)(-(int32_t)height_));
    if (!out_->seek(22) || out_->write(v, 4) != 4) ok_ = false;
    le32(v, stride_ * height_);
    if (!out_->seek(34) || out_->write(v, 4) != 4) ok_ = false;
    out_ = nullptr;
    return ok_;
}
