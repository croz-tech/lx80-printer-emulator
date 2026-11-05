// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// The printer task: takes bytes from the parallel-port buffer, feeds them to
// the LX-80 emulator and saves the results of each print job to flash.
//
// A "job" starts with the first byte received after a quiet spell and ends
// when no data has arrived for Settings::jobTimeout seconds (the parallel port
// has no end-of-job signal). Each job gets a number NNNNN and produces, as
// enabled in the settings:
//   /prints/jobNNNNN-p01.png ...  one image per page (or .bmp)
//   /prints/jobNNNNN.txt          the printed text
//   /prints/jobNNNNN.prn          the raw bytes received
#include "printer_task.h"

#include <LittleFS.h>

#include <vector>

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

// Adapts a LittleFS file to the ByteSink interface used by the platform-
// independent image and text writers in src/core.
class FsSink : public ByteSink {
public:
    // "w+" creates or truncates the file and allows seeking back, which the
    // PNG writer needs to fill in the page height at the end.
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

// ---- Job state ------------------------------------------------------------------

// The emulator draws onto `raster`, which hands finished rows of the page to
// jobPagesListener (below) for writing as an image.
static Raster raster;
static EscpPrinter* emu;
static TextWriter textWriter;
static FsSink textFile, rawFile, pageFile;
static PngWriter pngWriter;
static BmpWriter bmpWriter;
static ImageWriter* image = nullptr;  // pngWriter or bmpWriter while a page is open

// Shared with the web server (other task), hence volatile.
static volatile bool active = false;           // a job is in progress
static volatile bool endRequested = false;     // "end job now" from the web page
static volatile bool settingsChanged = false;  // DIP switches changed on the web page
static volatile bool storageFull = false;      // waiting for flash space (paper out)
static volatile uint32_t jobNumber = 0, jobBytes = 0, jobsCompleted = 0;
static volatile uint16_t jobPages = 0;
static bool jobInked = false;  // ink reached the paper during this job
static char prefix[16] = "";  // "jobNNNNN", the start of every file name of the job

// Settings are copied at the start of a job, so that changing them on the web
// page mid-job does not leave a job half in one format and half in another.
static bool jSaveImage, jSaveText, jSaveRaw;
static uint8_t jFormat;

// Raw bytes are collected and written 512 at a time: one flash write per byte
// would be far too slow.
static uint8_t rawBuf[512];
static int rawLen = 0;

// Waits until at least `need` bytes of flash are free. Meanwhile the computer
// is told the printer is out of paper, so it waits too; space is freed by
// deleting prints on the web page. Returns false if the job was ended from
// the web page instead.
static bool waitForSpace(size_t need) {
    if (freeBytes() >= need) return true;
    storageFull = true;
    parport::setPaperOut(true);
    while (freeBytes() < need) {
        if (endRequested) return false;
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    storageFull = false;
    parport::setPaperOut(false);
    return true;
}

// Receives the page from the raster, row by row, and writes it to an image
// file. The raster calls pageBegin() when the first ink lands on a new page,
// pageRow() for each finished row (top to bottom) and pageEnd() at the end of
// the page. Blank pages are never started, so they produce no file.
class JobPages : public PageListener {
public:
    // Returns false to discard the page (images off, or no room).
    bool pageBegin() override {
        jobInked = true;  // called only when a page gets its first ink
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
    // `bits` is one row of the page, 1 bit per pixel, most significant bit
    // first, 1 = ink.
    void pageRow(const uint8_t* bits) override {
        image->writeRow(bits);
        // Every 256 rows, make sure the flash is not about to fill up.
        if ((++rows_ & 255) == 0) waitForSpace(MIN_FREE_BYTES);
    }
    void pageEnd() override {
        image->end();  // the PNG writer finishes the data and patches the height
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

// Called when the first byte of a new job arrives.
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
    jobInked = false;
    rawLen = 0;

    // The text file is opened now; image files are opened page by page by
    // JobPages as the pages are printed.
    if (jSaveText && textFile.open(String(PRINTS_DIR "/") + prefix + ".txt")) {
        textWriter.begin(&textFile);
        emu->setTextSink(&textWriter);
    } else {
        emu->setTextSink(nullptr);
    }
    if (jSaveRaw) rawFile.open(String(PRINTS_DIR "/") + prefix + ".prn");
    parport::resetStats();
    active = true;
    Serial.printf("Job %s started\n", prefix);
}

// Called when the job has timed out or the web page asked to end it.
static void endJob() {
    // Print whatever is still pending in the emulator (a partial line, the
    // rest of the page) and close the page image.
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

    // A job that put nothing on paper is discarded: its raw file (and any
    // empty text file) is deleted and its job number is given back for the
    // next job. Such "jobs" are typically a few stray bytes caused by the
    // cable being plugged in or out, or by the computer being switched on or
    // off, which glitches /STROBE.
    if (!jobInked && textWriter.bytesWritten() == 0) {
        for (const char* ext : {".txt", ".prn"}) {
            String path = String(PRINTS_DIR "/") + prefix + ext;
            if (LittleFS.exists(path)) LittleFS.remove(path);  // remove() logs an error if it is missing
        }
        settingsReleaseJobNumber(jobNumber);
        Serial.printf("Job %s discarded: %u byte(s), nothing printed\n", prefix, (unsigned)jobBytes);
        return;
    }
    jobsCompleted = jobsCompleted + 1;

    // One summary line on the serial console, including how the parallel-port
    // handshake went (useful when a computer reports printer timeouts).
    parport::Stats ps = parport::stats();
    Serial.printf("Job %s finished: %u bytes, %u page image(s); BUSY held %u times, longest %u ms; "
                  "longest pause from host %u ms; long strobes %u\n",
                  prefix, (unsigned)jobBytes, (unsigned)jobPages, (unsigned)ps.holdCount,
                  (unsigned)ps.maxHoldMs, (unsigned)ps.maxStrobeGapMs, (unsigned)ps.longStrobes);
}

// The task itself: an endless loop on core 1.
static void task(void*) {
    static uint16_t buf[128];
    uint32_t lastData = 0, lastSpaceCheck = 0, lastLog = 0;
    for (;;) {
        // DIP switch changes from the web page. A real LX-80 reads its
        // switches at power-on and on reset, so mid-job they wait for the
        // next ESC @ or /INIT.
        if (settingsChanged) {
            settingsChanged = false;
            emu->setDip(g_settings.dip);
            if (!active) emu->powerOn();
        }

        // Take up to 128 entries from the port buffer and feed them to the
        // emulator. With real-speed sound on, emu->feed() blocks while the
        // sound catches up; the port buffer then fills and the computer is
        // held off with BUSY, exactly as by a real printer.
        int n = parport::read(buf, 128);
        if (n > 0) {
            if (!active) startJob();
            // /AUTO FEED XT applies only to bytes from the computer, not to
            // bytes injected from the web page (see parport::INJECTED).
            bool autoFeed = parport::autoFeedAsserted();
            for (int i = 0; i < n; i++) {
                uint16_t v = buf[i];
                if (v == parport::INIT_MARKER) {  // the computer pulsed /INIT
                    emu->initSignal();
                    continue;
                }
                emu->setAutoFeedLine(autoFeed && !(v & parport::INJECTED));
                uint8_t b = (uint8_t)v;  // the data byte, without the flag
                if (jSaveRaw) {
                    rawBuf[rawLen++] = b;
                    if (rawLen == sizeof(rawBuf)) rawFlush();
                }
                emu->feed(b);
                jobBytes = jobBytes + 1;
            }
            lastData = millis();
            led::activity();
            parport::service();  // room has been made: BUSY may be released
            continue;            // more data is likely waiting; go straight back for it
        }
        parport::service();

        // Nothing to read. Log progress every 5 s while a job is open.
        uint32_t now = millis();
        if (active && now - lastLog >= 5000) {
            lastLog = now;
            parport::Stats ps = parport::stats();
            Serial.printf("  %s: %u bytes, buffered %u, holding %d, %u ms since last strobe\n", prefix,
                          (unsigned)jobBytes, (unsigned)parport::buffered(), ps.holding,
                          (unsigned)ps.msSinceStrobe);
        }

        // End the job after the idle timeout, or when asked to.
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
        vTaskDelay(pdMS_TO_TICKS(2));  // sleep briefly so lower-priority tasks on core 1 run
    }
}

// Deletes empty files left in the prints folder. A job's text and raw files
// are created when the job starts, so a restart part-way through a job (a
// power cut, a reset, a firmware update) can leave them behind with nothing in
// them. Called once at start-up, before any job can be running.
static void removeEmptyFiles() {
    File dir = LittleFS.open(PRINTS_DIR);
    if (!dir) return;
    std::vector<String> empty;  // collected first: deleting while listing is unsafe
    for (File f = dir.openNextFile(); f; f = dir.openNextFile())
        if (!f.isDirectory() && f.size() == 0) empty.push_back(f.name());
    dir.close();
    for (const String& name : empty) {
        LittleFS.remove(String(PRINTS_DIR "/") + name);
        Serial.printf("Removed empty file %s\n", name.c_str());
    }
}

void begin() {
    removeEmptyFiles();
    static EscpPrinter printerInstance(raster);
    emu = &printerInstance;
    raster.setListener(&jobPagesListener);
    emu->setDip(g_settings.dip);
    emu->setMechSink(audio::sink());  // head, carriage and paper movements go to the sound module
    emu->powerOn();
    // Priority 3 is above the Arduino loop (1), so printing takes precedence
    // over the web server on core 1. The 8 KB stack covers the emulator and
    // the PNG compressor.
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

// The web page uses this to avoid serving or deleting a file that is still
// being written.
bool fileInUse(const String& name) { return active && prefix[0] && name.startsWith(prefix); }

}  // namespace printer
