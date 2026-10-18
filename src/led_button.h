// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Status LED and the Wi-Fi reset button.
//
// LED: slow blink = access-point (setup) mode, fast blink = connecting,
// steady on = connected to the configured network; it flickers off briefly
// while print data is being received.
// Button: hold for BUTTON_HOLD_MS to forget the Wi-Fi network and return to
// access-point mode.
#pragma once
#include <stdint.h>

namespace led {

enum Mode : uint8_t { LED_OFF, LED_AP, LED_CONNECTING, LED_CONNECTED };

void begin();
void setMode(Mode m);
void activity();  // safe to call from any task
void update();    // call from loop()

}  // namespace led

namespace button {

void begin(void (*onLongPress)());
void update();  // call from loop()

}  // namespace button
