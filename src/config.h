// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Hardware configuration for the LX-80 emulator (ESP32-WROOM-32 DevKit,
// 30- or 38-pin).
//
// None of the parallel-port signals connect to the ESP32 directly: the port
// is 5 V TTL and the ESP32 is 3.3 V only. They pass through U1 (74LVC573 data
// latch), U2 (74LVC245, control inputs), U3 (74HCT245, status outputs) and
// U4 (74HCT74, BUSY flip-flop). README.md, "Wiring", shows the circuit and
// parallel_port.h explains how the handshake works.
#pragma once

#define FIRMWARE_VERSION "1.0.0"

// ---- Parallel port inputs (computer -> printer) ------------------------------
// Data bits D0-D7, from the outputs of the U1 latch. The pins are chosen to
// suit 30-pin DevKits, which do not bring out GPIO36/39. GPIO34/35 are
// input-only pins, which is fine here. GPIO12 is not used for data: its level
// at reset selects the flash voltage, so a data line holding it high would
// stop the ESP32 booting (it is used for an I2S output instead, see below). GPIO5 and GPIO14 output a brief signal while the ESP32 boots,
// so they connect to U1 through 1 kOhm resistors.
#define PIN_D0 26
#define PIN_D1 5
#define PIN_D2 34
#define PIN_D3 35
#define PIN_D4 32
#define PIN_D5 33
#define PIN_D6 27
#define PIN_D7 14

// Control lines, through U2. All are active low.
#define PIN_STROBE 13    // /STROBE: falling edge = a byte is ready (interrupt)
#define PIN_INIT 4       // /INIT: the computer resets the printer (interrupt)
#define PIN_AUTOFEED 22  // /AUTO FEED XT: held low = line feed after every CR

// ---- Parallel port outputs (printer -> computer) -----------------------------
// BUSY itself comes from the U4 flip-flop, which /STROBE sets in hardware. The
// ESP32 only clears it, by pulsing the flip-flop's /CLR input low; GPIO16
// connects straight to that input (an HCT input reads 3.3 V as high).
#define PIN_BUSY_CLR 16  // /CLR of the BUSY flip-flop: idle high, pulse low to release BUSY

// Status lines, through U3 (shifted up to 5 V).
#define PIN_ACK 17       // /ACKNLG: short low pulse = byte accepted
#define PIN_PE 18        // PE (paper end): high = out of paper
#define PIN_SELECT 19    // SLCT: high = printer on line
#define PIN_ERROR 21     // /ERROR: low = error (also signalled when out of paper)

// ---- User interface ------------------------------------------------------------
#define PIN_LED 2            // status LED; the on-board LED of most DevKits
#define LED_ACTIVE_HIGH 1    // 1 if the LED lights when the pin is high
// Printer sound: I2S digital audio to a MAX98357 amplifier module. Any
// output-capable GPIO will do; these are the last three free ones on a 30-pin
// DevKit. GPIO12 and GPIO15 are boot-strapping pins, which is safe here: they
// are only read at reset, when these pins are not yet driven and the
// MAX98357's inputs do not pull them either way (a 10 kOhm pull-down on
// GPIO12 is still advisable, see README.md).
#define PIN_I2S_BCLK 15   // bit clock          -> MAX98357 BCLK
#define PIN_I2S_LRCLK 12  // left/right (word) clock -> MAX98357 LRC
#define PIN_I2S_DIN 25    // sample data        -> MAX98357 DIN
#define PIN_BUTTON 23        // external "Wi-Fi reset" push button to GND
#define PIN_BOOT_BUTTON 0    // the DevKit's BOOT button does the same
#define BUTTON_HOLD_MS 3000  // hold time that forgets Wi-Fi and returns to access-point mode

// ---- Handshake --------------------------------------------------------------------
// Length of the /ACKNLG pulse. The LX-80 manual quotes about 12 us; computers
// only need to see it, and a shorter pulse spends less time in the interrupt.
#define ACK_PULSE_US 6
// Bytes buffered between the port and the emulator (must be a power of two).
// The computer can send this much ahead of the emulator before it is made to
// wait; see the flow-control notes in parallel_port.cpp.
#define RX_BUFFER_SIZE 8192

// ---- Network ------------------------------------------------------------------------
#define AP_SSID "LX80-Printer"                 // open access point used for setup
#define DEFAULT_HOSTNAME "lx80"                // reachable as http://lx80.local
#define DEFAULT_TZ "GMT0BST,M3.5.0/1,M10.5.0"  // UK time; POSIX TZ string, changeable in Settings
#define STA_CONNECT_TIMEOUT_MS 40000           // if the saved network is not joined by then, the access point starts as well
                                               // (some routers take over 20 s to accept the ESP32 after a restart)
#define AP_LINGER_MS 60000                     // keep the access point up this long after joining the network

// ---- Storage ----------------------------------------------------------------------
#define PRINTS_DIR "/prints"           // folder on the LittleFS flash file system
#define MIN_FREE_BYTES (48 * 1024)     // below this the printer reports paper out
#define PNG_PAGE_RESERVE (160 * 1024)  // free space wanted before starting a PNG page
#define BMP_PAGE_RESERVE (600 * 1024)  // free space wanted before starting a BMP page (~550 KB each)
