// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Persistent configuration (NVS / Preferences).
#pragma once
#include <Arduino.h>

#include "config.h"
#include "core/escp_printer.h"

enum ImageFormat : uint8_t { IMG_PNG = 0, IMG_BMP = 1 };

struct Settings {
    // network
    String ssid;
    String pass;
    String hostname = DEFAULT_HOSTNAME;
    String tz = DEFAULT_TZ;

    // output
    bool saveImage = true;
    uint8_t imageFormat = IMG_PNG;
    bool saveText = true;
    bool saveRaw = false;
    bool crop = false;
    uint8_t topOffset = 54;  // paper above top of form, 1/216 inch (54 = 0.25 inch)
    uint16_t jobTimeout = 10;  // seconds without data that end a print job

    // hardware
    bool portLatch = false;  // 74LVC573 + 74HCT74 front end (applies after restart)

    // sound
    bool sound = false;
    uint8_t volume = 60;   // 0..100
    bool realtime = true;  // pace printing at the real LX-80 speed while sound is on

    // emulated DIP switches
    DipSwitches dip;
};

extern Settings g_settings;

void settingsLoad();
void settingsSave();      // everything except Wi-Fi credentials
void settingsSaveWifi();  // Wi-Fi credentials only
uint32_t settingsNextJobNumber();
