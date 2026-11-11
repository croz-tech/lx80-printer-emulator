// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Wi-Fi management. See net.h for the behaviour seen by the user.
#include "net.h"

#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "led_button.h"
#include "settings.h"

namespace net {

// States of the Wi-Fi state machine run by loop():
//
//   ST_AP_ONLY     No network configured: only the setup access point runs.
//   ST_CONNECTING  Joining the configured network. If that takes longer than
//                  STA_CONNECT_TIMEOUT_MS, move to ST_FALLBACK.
//   ST_FALLBACK    The network could not be joined: the access point is up so
//                  the device can be reconfigured, and joining is retried
//                  every minute while nobody is using the access point.
//   ST_CONNECTED   Joined. The access point (if it was up) is switched off
//                  after AP_LINGER_MS once nobody is connected to it, so a
//                  phone used for setup is not cut off mid-way.
enum State { ST_AP_ONLY, ST_CONNECTING, ST_CONNECTED, ST_FALLBACK };

static State state = ST_AP_ONLY;
static bool apOn = false;    // the setup access point is running
static bool mdnsOn = false;  // the <hostname>.local name is being announced
static DNSServer dns;        // captive-portal DNS, only while the access point runs
static uint32_t stateSince = 0, connectedSince = 0, lastRetry = 0;  // millis() timestamps

// While joining, the attempt is restarted this often. The Wi-Fi driver retries
// by itself only after some kinds of failure: after others (often seen just
// after a hard reset, when the router still holds the board's previous
// connection) it gives up and would wait for the fallback retry a minute later.
static constexpr uint32_t JOIN_RETRY_MS = 8000;

// Logs why the network connection failed or dropped, e.g. "AUTH_EXPIRE" or
// "NO_AP_FOUND", to help diagnose Wi-Fi problems on the serial console.
static void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) return;
    uint8_t reason = info.wifi_sta_disconnected.reason;
    Serial.printf("Wi-Fi: not connected, reason %u (%s)\n", reason,
                  WiFi.disconnectReasonName((wifi_err_reason_t)reason));
}

// Starts the open setup access point. A DNS server answers every name with
// the ESP32's own address, so phones and laptops that check for internet
// access on joining are sent to the setup page (a "captive portal").
static void startAP() {
    if (apOn) return;
    WiFi.mode(WIFI_AP_STA);  // keep the station side too: it is needed for network scans
    WiFi.softAP(AP_SSID);
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", WiFi.softAPIP());
    apOn = true;
    Serial.printf("Access point \"%s\" at %s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
}

static void stopAP() {
    if (!apOn) return;
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apOn = false;
    Serial.println("Access point stopped");
}

// Starts joining the configured network (as a "station"). The Wi-Fi driver
// keeps trying in the background; loop() watches the result.
static void startSTA() {
    WiFi.mode(apOn ? WIFI_AP_STA : WIFI_STA);
    // Power saving makes the radio doze between beacons, which delays every
    // packet by up to a few hundred milliseconds and makes the web page slow.
    // The board is mains powered, so keep the radio awake.
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    WiFi.begin(g_settings.ssid.c_str(), g_settings.pass.c_str());
    state = ST_CONNECTING;
    stateSince = lastRetry = millis();
    Serial.printf("Connecting to \"%s\"\n", g_settings.ssid.c_str());
}

// Called once each time the network is joined.
static void onConnected() {
    state = ST_CONNECTED;
    connectedSince = millis();
    Serial.printf("Connected, IP %s\n", WiFi.localIP().toString().c_str());

    // Announce http://<hostname>.local (multicast DNS). Restart it, as the IP
    // address may have changed since last time.
    if (mdnsOn) MDNS.end();
    mdnsOn = MDNS.begin(g_settings.hostname.c_str());
    if (mdnsOn) MDNS.addService("http", "tcp", 80);

    // Set the clock from the internet, for the dates of saved prints.
    configTzTime(g_settings.tz.c_str(), "pool.ntp.org", "time.google.com");
}

void begin() {
    // The Wi-Fi driver can store credentials in flash itself; it is told not
    // to, because they are kept with the other settings (settings.cpp).
    WiFi.persistent(false);
    WiFi.setHostname(g_settings.hostname.c_str());
    // Where several access points share the network name (a mesh system or a
    // range extender), search every channel and join the strongest. The
    // default fast search joins the first one found, which may be the weakest.
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.onEvent(onWiFiEvent);
    if (g_settings.ssid.isEmpty()) {
        startAP();
        state = ST_AP_ONLY;
    } else {
        startSTA();
    }
}

// Runs the state machine described at the top of this file. Called from the
// Arduino loop() every few milliseconds.
void loop() {
    if (apOn) dns.processNextRequest();
    bool conn = WiFi.status() == WL_CONNECTED;
    uint32_t now = millis();

    switch (state) {
        case ST_AP_ONLY:
            led::setMode(led::LED_AP);
            break;

        case ST_CONNECTING:
            led::setMode(led::LED_CONNECTING);
            if (conn) {
                onConnected();
            } else if (now - stateSince > STA_CONNECT_TIMEOUT_MS) {
                Serial.println("Could not connect; access point enabled for reconfiguration");
                startAP();
                state = ST_FALLBACK;
                lastRetry = now;
            } else if (now - lastRetry > JOIN_RETRY_MS) {
                // Start the attempt again in case the driver has given up.
                lastRetry = now;
                WiFi.disconnect(false);
                WiFi.begin(g_settings.ssid.c_str(), g_settings.pass.c_str());
            }
            break;

        case ST_FALLBACK:
            led::setMode(led::LED_AP);
            if (conn) {
                onConnected();
            } else if (now - lastRetry > 60000 && WiFi.softAPgetStationNum() == 0) {
                // Retry only when nobody is using the access point: searching
                // for the network hops between radio channels, which would
                // disturb a phone connected to the access point.
                lastRetry = now;
                WiFi.begin(g_settings.ssid.c_str(), g_settings.pass.c_str());
            }
            break;

        case ST_CONNECTED:
            led::setMode(led::LED_CONNECTED);
            if (!conn) {
                state = ST_CONNECTING;
                stateSince = lastRetry = now;  // let the driver's own reconnect go first
                Serial.println("Connection lost, reconnecting");
            } else if (apOn && now - connectedSince > AP_LINGER_MS && WiFi.softAPgetStationNum() == 0) {
                stopAP();
            }
            break;
    }
}

void connect(const String& ssid, const String& pass) {
    g_settings.ssid = ssid;
    g_settings.pass = pass;
    settingsSaveWifi();
    WiFi.disconnect(false);  // leave any current network, keep the radio on
    startSTA();
}

void forget() {
    Serial.println("Forgetting Wi-Fi network");
    g_settings.ssid = "";
    g_settings.pass = "";
    settingsSaveWifi();
    if (mdnsOn) {
        MDNS.end();
        mdnsOn = false;
    }
    WiFi.disconnect(false, true);  // second argument: also erase the driver's own copy
    startAP();
    state = ST_AP_ONLY;
}

Info info() {
    Info i;
    switch (state) {
        case ST_AP_ONLY: i.state = "access point"; break;
        case ST_CONNECTING: i.state = "connecting"; break;
        case ST_CONNECTED: i.state = "connected"; break;
        default: i.state = "fallback"; break;
    }
    i.apActive = apOn;
    i.staConnected = WiFi.status() == WL_CONNECTED;
    i.ssid = g_settings.ssid;
    i.staIp = i.staConnected ? WiFi.localIP().toString() : String("");
    i.apIp = apOn ? WiFi.softAPIP().toString() : String("");
    i.rssi = i.staConnected ? WiFi.RSSI() : 0;  // signal strength, dBm
    return i;
}

// Before NTP has set it, the clock starts at 1970. Any time after September
// 2020 means it has been set.
bool timeValid() { return time(nullptr) > 1600000000; }

bool apActive() { return apOn; }

}  // namespace net
