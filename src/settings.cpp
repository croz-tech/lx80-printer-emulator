// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "settings.h"

#include <Preferences.h>

Settings g_settings;

// NVS namespace. Keys are limited to 15 characters, hence the short names.
static const char* NS = "lx80";

void settingsLoad() {
    // Open read-only. Each get...() returns its second argument when the key
    // does not exist yet (first start, or a setting added in a later version).
    Preferences p;
    p.begin(NS, true);
    Settings& s = g_settings;
    s.ssid = p.getString("ssid", "");
    s.pass = p.getString("pass", "");
    s.hostname = p.getString("host", DEFAULT_HOSTNAME);
    s.tz = p.getString("tz", DEFAULT_TZ);

    s.saveImage = p.getBool("img", true);
    s.imageFormat = p.getUChar("imgfmt", IMG_PNG);
    s.saveText = p.getBool("txt", true);
    s.saveRaw = p.getBool("raw", false);
    s.crop = p.getBool("crop", false);
    s.topOffset = p.getUChar("tofs", 54);
    s.jobTimeout = p.getUShort("jobto", 10);

    s.sound = p.getBool("snd", false);
    s.volume = p.getUChar("vol", 75);
    s.realtime = p.getBool("rt", true);

    DipSwitches& d = s.dip;
    d.country = p.getUChar("cty", 0);
    d.formLength12 = p.getBool("ff12", false);
    d.nlq = p.getBool("nlq", false);
    d.condensed = p.getBool("cond", false);
    d.beeper = p.getBool("beep", true);
    d.autoLineFeed = p.getBool("autolf", false);
    d.softwareSelect = p.getBool("swsel", true);
    d.slashedZero = p.getBool("zero", false);
    p.end();

    // Repair values that would leave the device unreachable or misbehaving.
    if (s.hostname.isEmpty()) s.hostname = DEFAULT_HOSTNAME;
    if (s.jobTimeout < 1) s.jobTimeout = 1;
}

void settingsSave() {
    Preferences p;
    p.begin(NS, false);
    const Settings& s = g_settings;
    p.putString("host", s.hostname);
    p.putString("tz", s.tz);
    p.putBool("img", s.saveImage);
    p.putUChar("imgfmt", s.imageFormat);
    p.putBool("txt", s.saveText);
    p.putBool("raw", s.saveRaw);
    p.putBool("crop", s.crop);
    p.putUChar("tofs", s.topOffset);
    p.putUShort("jobto", s.jobTimeout);
    p.putBool("snd", s.sound);
    p.putUChar("vol", s.volume);
    p.putBool("rt", s.realtime);
    const DipSwitches& d = s.dip;
    p.putUChar("cty", d.country);
    p.putBool("ff12", d.formLength12);
    p.putBool("nlq", d.nlq);
    p.putBool("cond", d.condensed);
    p.putBool("beep", d.beeper);
    p.putBool("autolf", d.autoLineFeed);
    p.putBool("swsel", d.softwareSelect);
    p.putBool("zero", d.slashedZero);
    p.end();
}

void settingsSaveWifi() {
    Preferences p;
    p.begin(NS, false);
    p.putString("ssid", g_settings.ssid);
    p.putString("pass", g_settings.pass);
    p.end();
}

// The counter is stored under its own key so that it survives restarts.
uint32_t settingsNextJobNumber() {
    Preferences p;
    p.begin(NS, false);
    uint32_t n = p.getUInt("jobno", 0) + 1;
    if (n > 99999) n = 1;
    p.putUInt("jobno", n);
    p.end();
    return n;
}

void settingsReleaseJobNumber(uint32_t n) {
    Preferences p;
    p.begin(NS, false);
    if (p.getUInt("jobno", 0) == n) p.putUInt("jobno", n - 1);  // 1 goes back to 0, which also gives 1 next
    p.end();
}
