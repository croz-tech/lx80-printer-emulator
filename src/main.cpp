// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Epson LX-80 dot-matrix printer emulator for the ESP32.
//
// The ESP32 takes the place of an LX-80 on a computer's Centronics parallel
// port. Everything the computer prints is interpreted as the LX-80 would
// (src/core/escp_printer.cpp), drawn onto a page image and saved to flash,
// from where it can be viewed and downloaded through a web page.
//
// Data flow:
//
//   parallel port --> ring buffer --> printer task --> ESC/P emulator
//   (interrupts,      (parallel_      (printer_         |        |
//    parallel_port)    port)           task)            |        v
//                                                       |   raster bands --> PNG/BMP files
//                                                       v
//                                       mechanical events --> sound (audio)
//
// Work is split over the ESP32's two cores:
//   Core 1: the parallel-port interrupts, the printer task (emulation and
//           file writing) and the Arduino loop() below, which runs the web
//           server, Wi-Fi housekeeping, the status LED and the button.
//   Core 0: the Wi-Fi/TCP stack and the sound synthesiser.
#include <Arduino.h>
#include <LittleFS.h>

#include "audio.h"
#include "config.h"
#include "led_button.h"
#include "net.h"
#include "parallel_port.h"
#include "printer_task.h"
#include "settings.h"
#include "web.h"

// Runs once at power-up, on core 1.
void setup() {
    // The serial console (USB, 115200 baud) carries a log of jobs and events.
    Serial.begin(115200);
    Serial.println("\nEpson LX-80 emulator " FIRMWARE_VERSION);

    // Settings first: almost everything below depends on them.
    settingsLoad();
    led::begin();
    // Holding the Wi-Fi reset button forgets the network (back to setup mode).
    button::begin([]() { net::forget(); });

    // Mount the flash file system where prints are stored. `true` formats it
    // if it cannot be mounted, which happens on the very first start.
    if (!LittleFS.begin(true)) Serial.println("LittleFS mount failed");
    if (!LittleFS.exists(PRINTS_DIR)) LittleFS.mkdir(PRINTS_DIR);
    Serial.printf("Storage: %u of %u bytes used\n", (unsigned)LittleFS.usedBytes(),
                  (unsigned)LittleFS.totalBytes());

    // Local time zone for file dates. The clock itself is set from the
    // internet (NTP) once the network is up.
    setenv("TZ", g_settings.tz.c_str(), 1);
    tzset();

    // Sound before the printer, since the printer sends its mechanical events
    // to the sound module; the port before the printer task that reads it.
    audio::begin();
    audio::configure(g_settings.sound, g_settings.volume, g_settings.realtime);
    parport::begin();
    printer::begin();
    net::begin();
    web::begin();
}

// Called over and over by the Arduino core, on core 1, at low priority. The
// printer task (higher priority, same core) pre-empts it whenever it has work.
void loop() {
    net::loop();          // Wi-Fi state machine, captive-portal DNS
    web::loop();          // answer web requests
    parport::service();   // release BUSY promptly even while the printer task is busy
    led::update();        // blink patterns
    button::update();     // long-press detection
    delay(2);             // let lower-priority work (and the idle task) run
}
