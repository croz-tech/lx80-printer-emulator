// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Epson LX-80 dot-matrix printer emulator for the ESP32.
//
// Core 1: parallel-port interrupt + emulator task, web server (loop()).
// Core 0: Wi-Fi stack and the sound synthesiser.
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

void setup() {
    Serial.begin(115200);
    Serial.println("\nEpson LX-80 emulator " FIRMWARE_VERSION);

    settingsLoad();
    led::begin();
    button::begin([]() { net::forget(); });

    if (!LittleFS.begin(true)) Serial.println("LittleFS mount failed");
    if (!LittleFS.exists(PRINTS_DIR)) LittleFS.mkdir(PRINTS_DIR);
    Serial.printf("Storage: %u of %u bytes used\n", (unsigned)LittleFS.usedBytes(),
                  (unsigned)LittleFS.totalBytes());

    setenv("TZ", g_settings.tz.c_str(), 1);
    tzset();

    audio::begin();
    audio::configure(g_settings.sound, g_settings.volume, g_settings.realtime);
    parport::begin(g_settings.portLatch);
    printer::begin();
    net::begin();
    web::begin();
}

void loop() {
    net::loop();
    web::loop();
    led::update();
    button::update();
    delay(2);
}
