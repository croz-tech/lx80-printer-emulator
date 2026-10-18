// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Wi-Fi management.
//
// With no saved network the ESP32 runs an open access point (AP_SSID) with a
// captive portal. Once a network is configured it joins it as a station; if
// that fails the access point is brought back up (while it keeps retrying) so
// the device can always be reached and reconfigured.
#pragma once
#include <Arduino.h>

namespace net {

struct Info {
    const char* state;  // "access point", "connecting", "connected", "fallback"
    bool apActive;
    bool staConnected;
    String ssid;
    String staIp;
    String apIp;
    int rssi;
};

void begin();
void loop();
void connect(const String& ssid, const String& pass);  // saves and joins
void forget();                                         // back to access-point mode
Info info();
bool timeValid();
bool apActive();

}  // namespace net
