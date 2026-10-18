// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "led_button.h"

#include <Arduino.h>

#include "config.h"

namespace led {

static volatile Mode mode = LED_OFF;
static volatile uint32_t lastActivity = 0;
static bool pulseOn = false;
static uint32_t pulseStart = 0;
static int lastLevel = -1;

static void write(bool on) {
    int level = (on == (bool)LED_ACTIVE_HIGH) ? HIGH : LOW;
    if (level != lastLevel) {
        digitalWrite(PIN_LED, level);
        lastLevel = level;
    }
}

void begin() {
    pinMode(PIN_LED, OUTPUT);
    write(false);
}

void setMode(Mode m) { mode = m; }

void activity() { lastActivity = millis(); }

void update() {
    uint32_t now = millis();
    bool on;
    switch (mode) {
        case LED_AP: on = (now / 500) % 2; break;
        case LED_CONNECTING: on = (now / 100) % 2; break;
        case LED_CONNECTED: on = true; break;
        default: on = false; break;
    }
    // Print activity: invert the LED for 60 ms every 150 ms while data flows.
    if (now - lastActivity < 200) {
        if (!pulseOn && now - pulseStart >= 150) {
            pulseOn = true;
            pulseStart = now;
        }
    }
    if (pulseOn) {
        if (now - pulseStart < 60) on = !on;
        else pulseOn = false;
    }
    write(on);
}

}  // namespace led

namespace button {

static void (*callback)() = nullptr;
static uint32_t pressedSince = 0;
static bool fired = false;

void begin(void (*onLongPress)()) {
    callback = onLongPress;
    pinMode(PIN_BUTTON, INPUT_PULLUP);
    pinMode(PIN_BOOT_BUTTON, INPUT_PULLUP);
}

void update() {
    bool pressed = digitalRead(PIN_BUTTON) == LOW || digitalRead(PIN_BOOT_BUTTON) == LOW;
    uint32_t now = millis();
    if (!pressed) {
        pressedSince = 0;
        fired = false;
        return;
    }
    if (pressedSince == 0) pressedSince = now ? now : 1;
    if (!fired && now - pressedSince >= BUTTON_HOLD_MS) {
        fired = true;
        if (callback) callback();
    }
}

}  // namespace button
