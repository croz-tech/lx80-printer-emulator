// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "net.h"

#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "led_button.h"
#include "settings.h"

namespace net {

enum State { ST_AP_ONLY, ST_CONNECTING, ST_CONNECTED, ST_FALLBACK };

static State state = ST_AP_ONLY;
static bool apOn = false;
static bool mdnsOn = false;
static DNSServer dns;
static uint32_t stateSince = 0, connectedSince = 0, lastRetry = 0;

static void startAP() {
    if (apOn) return;
    WiFi.mode(WIFI_AP_STA);  // STA side is needed for scanning as well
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

static void startSTA() {
    WiFi.mode(apOn ? WIFI_AP_STA : WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(g_settings.ssid.c_str(), g_settings.pass.c_str());
    state = ST_CONNECTING;
    stateSince = lastRetry = millis();
    Serial.printf("Connecting to \"%s\"\n", g_settings.ssid.c_str());
}

static void onConnected() {
    state = ST_CONNECTED;
    connectedSince = millis();
    Serial.printf("Connected, IP %s\n", WiFi.localIP().toString().c_str());
    if (mdnsOn) MDNS.end();
    mdnsOn = MDNS.begin(g_settings.hostname.c_str());
    if (mdnsOn) MDNS.addService("http", "tcp", 80);
    configTzTime(g_settings.tz.c_str(), "pool.ntp.org", "time.google.com");
}

void begin() {
    WiFi.persistent(false);  // credentials live in our own settings
    WiFi.setHostname(g_settings.hostname.c_str());
    if (g_settings.ssid.isEmpty()) {
        startAP();
        state = ST_AP_ONLY;
    } else {
        startSTA();
    }
}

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
            }
            break;
        case ST_FALLBACK:
            led::setMode(led::LED_AP);
            if (conn) {
                onConnected();
            } else if (now - lastRetry > 60000 && WiFi.softAPgetStationNum() == 0) {
                // Retry only when nobody is using the access point: scanning
                // for the network hops channels and disturbs AP clients.
                lastRetry = now;
                WiFi.begin(g_settings.ssid.c_str(), g_settings.pass.c_str());
            }
            break;
        case ST_CONNECTED:
            led::setMode(led::LED_CONNECTED);
            if (!conn) {
                state = ST_CONNECTING;
                stateSince = now;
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
    WiFi.disconnect(false);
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
    WiFi.disconnect(false, true);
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
    i.rssi = i.staConnected ? WiFi.RSSI() : 0;
    return i;
}

bool timeValid() { return time(nullptr) > 1600000000; }

bool apActive() { return apOn; }

}  // namespace net
