// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "printer_task.h"

#include <LittleFS.h>

#include "audio.h"
#include "config.h"
#include "core/escp_printer.h"
#include "core/image_writer.h"
#include "core/raster.h"
#include "core/text_writer.h"
#include "led_button.h"
#include "parallel_port.h"
#include "settings.h"

namespace printer {

class FsSink : public ByteSink {
public:
    bool open(const String& path) {
        file_ = LittleFS.open(path, "w+");
        return (bool)file_;
    }
    bool isOpen() { return (bool)file_; }
    size_t write(const uint8_t* d, size_t n) override { return file_ ? file_.write(d, n) : 0; }
    bool seek(uint32_t pos) override { return file_ && file_.seek(pos); }
    void close() override {
        if (file_) file_.close();
    }

private:
    File file_;
};

static size_t freeBytes() { return LittleFS.totalBytes() - LittleFS.usedBytes(); }

// ---- job state --------------------------------------------------------------

static Raster raster;
static EscpPrinter* emu;
static TextWriter textWriter;
static FsSink textFile, rawFile, pageFile;
static PngWriter pngWriter;
static BmpWriter bmpWriter;
static ImageWriter* image = nullptr;

static volatile bool active = false;
static volatile bool endRequested = false;
static volatile bool settingsChanged = false;
static volatile bool storageFull = false;
static volatile uint32_t jobNumber = 0, jobBytes = 0, jobsCompleted = 0;
static volatile uint16_t jobPages = 0;
static char prefix[16] = "";

// settings captured at the start of a job
static bool jSaveImage, jSaveText, jSaveRaw;
static uint8_t jFormat;
static uint8_t rawBuf[512];
static int rawLen = 0;

static bool waitForSpace(size_t need) {
    if (freeBytes() >= need) return true;
    storageFull = true;
    parport::setPaperOut(true);  // the host sees "out of paper" and waits
    while (freeBytes() < need) {
        if (endRequested) return false;
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    storageFull = false;
    parport::setPaperOut(false);
    return true;
}

class JobPages : public PageListener {
public:
    bool pageBegin() override {
        if (!jSaveImage) return false;
        if (!waitForSpace(jFormat == IMG_BMP ? BMP_PAGE_RESERVE : PNG_PAGE_RESERVE)) return false;
        char path[48];
        snprintf(path, sizeof(path), PRINTS_DIR "/%s-p%02u.%s", prefix, (unsigned)(jobPages + 1),
                 jFormat == IMG_BMP ? "bmp" : "png");
        if (!pageFile.open(path)) return false;
        jobPages = jobPages + 1;
        image = jFormat == IMG_BMP ? (ImageWriter*)&bmpWriter : (ImageWriter*)&pngWriter;
        image->begin(&pageFile, Raster::PAPER_WIDTH_PX, Raster::DPI);
        rows_ = 0;
        return true;
    }
    void pageRow(const uint8_t* bits) override {
        image->writeRow(bits);
        if ((++rows_ & 255) == 0) waitForSpace(MIN_FREE_BYTES);
    }
    void pageEnd() override {
        image->end();
        pageFile.close();
        image = nullptr;
    }

private:
    uint32_t rows_ = 0;
};
static JobPages jobPagesListener;

static void rawFlush() {
    if (rawLen && rawFile.isOpen()) rawFile.write(rawBuf, rawLen);
    rawLen = 0;
}

static void startJob() {
    const Settings& s = g_settings;
    jSaveImage = s.saveImage;
    jFormat = s.imageFormat;
    jSaveText = s.saveText;
    jSaveRaw = s.saveRaw;
    raster.setCrop(s.crop);
    raster.setTopOffset(s.topOffset);

    waitForSpace(MIN_FREE_BYTES);
    jobNumber = settingsNextJobNumber();
    snprintf(prefix, sizeof(prefix), "job%05u", (unsigned)jobNumber);
    jobBytes = 0;
    jobPages = 0;
    rawLen = 0;

    if (jSaveText && textFile.open(String(PRINTS_DIR "/") + prefix + ".txt")) {
        textWriter.begin(&textFile);
        emu->setTextSink(&textWriter);
    } else {
        emu->setTextSink(nullptr);
    }
    if (jSaveRaw) rawFile.open(String(PRINTS_DIR "/") + prefix + ".prn");
    active = true;
    Serial.printf("Job %s started\n", prefix);
}

static void endJob() {
    emu->endJob();
    if (textFile.isOpen()) {
        textWriter.end();
        textFile.close();
        // Graphics-only jobs produce no text worth keeping.
        if (textWriter.bytesWritten() == 0) LittleFS.remove(String(PRINTS_DIR "/") + prefix + ".txt");
    }
    emu->setTextSink(nullptr);
    rawFlush();
    rawFile.close();
    active = false;
    endRequested = false;
    jobsCompleted = jobsCompleted + 1;
    Serial.printf("Job %s finished: %u bytes, %u page image(s)\n", prefix, (unsigned)jobBytes,
                  (unsigned)jobPages);
}

static void task(void*) {
    static uint16_t buf[128];
    uint32_t lastData = 0, lastSpaceCheck = 0;
    for (;;) {
        if (settingsChanged) {
            settingsChanged = false;
            emu->setDip(g_settings.dip);
            if (!active) emu->powerOn();  // otherwise applied by the next reset
        }

        int n = parport::read(buf, 128);
        if (n > 0) {
            if (!active) startJob();
            emu->setAutoFeedLine(parport::autoFeedAsserted());
            for (int i = 0; i < n; i++) {
                uint16_t v = buf[i];
                if (v == parport::INIT_MARKER) {
                    emu->initSignal();
                    continue;
                }
                if (jSaveRaw) {
                    rawBuf[rawLen++] = (uint8_t)v;
                    if (rawLen == sizeof(rawBuf)) rawFlush();
                }
                emu->feed((uint8_t)v);
                jobBytes = jobBytes + 1;
            }
            lastData = millis();
            led::activity();
            parport::service();
            continue;
        }
        parport::service();

        uint32_t now = millis();
        if (active && (endRequested || now - lastData > g_settings.jobTimeout * 1000UL)) endJob();
        if (!active) endRequested = false;

        // Clear a paper-out condition once files have been deleted.
        if (storageFull && !active && now - lastSpaceCheck > 1000) {
            lastSpaceCheck = now;
            if (freeBytes() >= MIN_FREE_BYTES) {
                storageFull = false;
                parport::setPaperOut(false);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void begin() {
    static EscpPrinter printerInstance(raster);
    emu = &printerInstance;
    raster.setListener(&jobPagesListener);
    emu->setDip(g_settings.dip);
    emu->setMechSink(audio::sink());
    emu->powerOn();
    xTaskCreatePinnedToCore(task, "printer", 8192, nullptr, 3, nullptr, 1);
}

Status status() {
    Status s;
    s.jobActive = active;
    s.jobNumber = jobNumber;
    s.jobBytes = jobBytes;
    s.jobPages = jobPages;
    s.jobsCompleted = jobsCompleted;
    s.storageFull = storageFull;
    return s;
}

void requestEndJob() {
    if (active || storageFull) endRequested = true;
}

void applySettings() { settingsChanged = true; }

bool fileInUse(const String& name) { return active && prefix[0] && name.startsWith(prefix); }

}  // namespace printer
