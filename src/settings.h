// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Persistent configuration.
//
// Settings live in g_settings while the firmware runs and are kept in the
// ESP32's NVS (non-volatile storage) flash partition between restarts, under
// the namespace "lx80" (see settings.cpp for the key of each field). They are
// changed from the web page (web.cpp, /api/settings). A setting that has never
// been saved takes the default shown here.
#pragma once
#include <Arduino.h>

#include "config.h"
#include "core/escp_printer.h"

// File format of saved page images.
enum ImageFormat : uint8_t {
    IMG_PNG = 0,  // compressed, typically 10-100 KB per page
    IMG_BMP = 1,  // uncompressed, about 550 KB per page
};

struct Settings {
    // network
    String ssid;                         // Wi-Fi network to join; empty = setup access point only
    String pass;                         // its password
    String hostname = DEFAULT_HOSTNAME;  // http://<hostname>.local; applies after a restart
    String tz = DEFAULT_TZ;              // POSIX time-zone string, for file dates

    // output: what is saved for each print job
    bool saveImage = true;          // page images, jobNNNNN-pNN.png/.bmp
    uint8_t imageFormat = IMG_PNG;  // an ImageFormat
    bool saveText = true;           // the printed characters, jobNNNNN.txt
    bool saveRaw = false;           // the exact bytes received, jobNNNNN.prn
    bool crop = false;              // end page images just below the last printed line
    uint8_t topOffset = 54;  // paper above top of form, 1/216 inch (54 = 0.25 inch)
    uint16_t jobTimeout = 10;  // seconds without data that end a print job

    // sound
    bool sound = false;    // printer noise through the MAX98357 amplifier
    uint8_t volume = 75;   // 0..100, logarithmic: 0.5 dB per step, 75 = -12.5 dB
    bool realtime = true;  // pace printing at the real LX-80 speed while sound is on

    // the LX-80's DIP switches, which set its power-on defaults
    DipSwitches dip;
};

extern Settings g_settings;

void settingsLoad();      // reads everything from NVS into g_settings
void settingsSave();      // writes everything except the Wi-Fi credentials
void settingsSaveWifi();  // writes the Wi-Fi credentials only

// Returns the number for a new print job (1-99999, then back to 1) and saves
// it, so job numbers and file names carry on after a restart.
uint32_t settingsNextJobNumber();
// Gives job number `n` back, so that the next job reuses it. Used when a job
// is discarded because it printed nothing. Does nothing unless `n` is the
// number most recently handed out.
void settingsReleaseJobNumber(uint32_t n);
