// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Hardware configuration for the LX-80 emulator (ESP32-WROOM-32 DevKit).
//
// All parallel-port signals must go through level shifters: the host side is
// 5 V TTL, the ESP32 is 3.3 V only. See README.md for the wiring.
#pragma once

#define FIRMWARE_VERSION "1.0.0"

// ---- Parallel port inputs (host -> printer) -------------------------------
// Chosen to suit 30-pin DevKits, which do not expose GPIO36/39. GPIO12 is
// avoided: it selects the flash voltage at reset, so a data line held high by
// the host would stop the ESP32 booting.
#define PIN_D0 26
#define PIN_D1 5
#define PIN_D2 34
#define PIN_D3 35
#define PIN_D4 32
#define PIN_D5 33
#define PIN_D6 27
#define PIN_D7 14
#define PIN_STROBE 13    // /STROBE, active low, falling edge latches data
#define PIN_INIT 4       // /INIT, active low
#define PIN_AUTOFEED 22  // /AUTO FEED XT, active low

// ---- Parallel port outputs (printer -> host) ------------------------------
#define PIN_BUSY 16      // BUSY, active high; with the latched port: /CLR of the BUSY flip-flop
#define PIN_ACK 17       // /ACKNLG, active low pulse
#define PIN_PE 18        // PE (paper end), active high
#define PIN_SELECT 19    // SLCT, high = on line
#define PIN_ERROR 21     // /ERROR, active low

// ---- User interface --------------------------------------------------------
#define PIN_LED 2            // on-board LED of most DevKits
#define LED_ACTIVE_HIGH 1
#define PIN_AUDIO 25         // DAC1 - printer sound output
#define PIN_BUTTON 23        // external "Wi-Fi reset" button to GND
#define PIN_BOOT_BUTTON 0    // the DevKit BOOT button works as well
#define BUTTON_HOLD_MS 3000  // hold time to return to access-point mode

// ---- Handshake timing -----------------------------------------------------
#define ACK_PULSE_US 6       // manual quotes ~12 us; 5-10 us suits most hosts
#define RX_BUFFER_SIZE 8192  // entries buffered between the port and the emulator (power of 2)

// ---- Network ----------------------------------------------------------------
#define AP_SSID "LX80-Printer"  // open access point used for setup
#define DEFAULT_HOSTNAME "lx80"
#define DEFAULT_TZ "GMT0BST,M3.5.0/1,M10.5.0"  // UK; POSIX TZ string
#define STA_CONNECT_TIMEOUT_MS 20000           // then fall back to AP as well
#define AP_LINGER_MS 60000                     // keep AP up after STA connects

// ---- Storage ---------------------------------------------------------------
#define PRINTS_DIR "/prints"
#define MIN_FREE_BYTES (48 * 1024)     // below this the printer reports paper-out
#define PNG_PAGE_RESERVE (160 * 1024)  // free space wanted before a PNG page
#define BMP_PAGE_RESERVE (600 * 1024)  // free space wanted before a BMP page
