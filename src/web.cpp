// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Web interface.
//
// The page itself (web_ui.h) is a single HTML file with its own JavaScript.
// It talks to the small JSON API below. The server is the Arduino WebServer,
// which handles one request at a time from loop() on core 1.
//
//   GET  /                  the web page
//   GET  /api/status        firmware, network, storage, current job, port statistics
//   GET  /api/files         stored prints: name, size, time, still being written
//   POST /api/delete        name=<file>: delete one print file
//   POST /api/deleteall     delete every print file not in use
//   GET  /api/settings      all settings, plus the list of character-set names
//   POST /api/settings      change any of the settings (form fields, same names)
//   GET  /api/scan          start / poll a Wi-Fi network scan
//   POST /api/wifi          ssid=, pass=: save and join a network
//   POST /api/forget        forget the network, back to access-point mode
//   POST /api/print         file upload: printed as if sent to the port
//   POST /api/testpage      print the built-in self-test page
//   POST /api/endjob        end the current job now instead of waiting
//   POST /api/reboot        restart the ESP32
//   GET  /prints/<file>     download a print (?dl for "save as")
#include "web.h"

#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>

#include <memory>
#include <new>
#include <vector>

#include "audio.h"
#include "config.h"
#include "core/font.h"
#include "core/testpage.h"
#include "net.h"
#include "parallel_port.h"
#include "printer_task.h"
#include "settings.h"
#include "web_ui.h"

namespace web {

static WebServer server(80);

// ---- Helpers ------------------------------------------------------------------
// JSON is built by hand with Strings: the responses are small and this avoids
// a JSON library.

// Returns `s` as a quoted JSON string, escaping quotes, backslashes and
// control characters.
static String jsonStr(const String& s) {
    String o = "\"";
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '"' || c == '\\') {
            o += '\\';
            o += c;
        } else if ((uint8_t)c < 0x20) {
            char b[8];
            snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else {
            o += c;
        }
    }
    return o + "\"";
}

// A bool as a JSON literal.
static const char* b(bool v) { return v ? "true" : "false"; }

// Writes all `n` bytes to the browser. WiFiClient::write() can accept only
// part of the data when the network is slow, and WebServer drops the rest, so
// this keeps sending the remainder. It gives up if the browser disconnects or
// nothing can be sent for 10 s. Returns false if it gave up.
static bool writeAll(WiFiClient& client, const uint8_t* data, size_t n) {
    uint32_t lastProgress = millis();
    size_t off = 0;
    while (off < n) {
        if (!client.connected() || millis() - lastProgress > 10000) return false;
        size_t w = client.write(data + off, n - off);
        if (w > 0) {
            off += w;
            lastProgress = millis();
        } else {
            delay(5);
        }
    }
    return true;
}

// Sends a JSON reply. The headers go through WebServer; the body is written
// with writeAll() so a slow link cannot cut it short (a truncated settings
// reply once left the settings form blank).
static void sendJson(const String& body, int code = 200) {
    server.sendHeader("Cache-Control", "no-store");
    server.setContentLength(body.length());
    server.send(code, "application/json", "");
    WiFiClient client = server.client();
    writeAll(client, (const uint8_t*)body.c_str(), body.length());
}

static void sendOk() { sendJson("{\"ok\":true}"); }

static void sendError(int code, const char* msg) {
    sendJson(String("{\"ok\":false,\"error\":") + jsonStr(msg) + "}", code);
}

// Accepts only a plain file name, so a request cannot reach outside the
// prints folder (no "/" and no "..").
static bool validName(const String& n) {
    return n.length() > 0 && n.length() < 40 && n.indexOf('/') < 0 && n.indexOf("..") < 0;
}

// Reads a form field as a bool / a number clamped to [lo, hi]. A field that
// was not sent leaves the setting as it is, so the page may send just the
// fields it wants to change.
static bool argBool(const char* name, bool current) {
    if (!server.hasArg(name)) return current;
    String v = server.arg(name);
    return v == "1" || v == "true" || v == "on";
}

static long argInt(const char* name, long current, long lo, long hi) {
    if (!server.hasArg(name)) return current;
    long v = server.arg(name).toInt();
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return v;
}

// ---- Request handlers ---------------------------------------------------------

// The page is stored in flash (PROGMEM) and sent as it is.
// The page is a constant in flash, which the ESP32 can read directly, so it is
// sent with writeAll() like the JSON replies.
static void handleIndex() {
    server.sendHeader("Cache-Control", "no-cache");
    size_t n = strlen_P(INDEX_HTML);
    server.setContentLength(n);
    server.send(200, "text/html", "");
    WiFiClient client = server.client();
    writeAll(client, (const uint8_t*)INDEX_HTML, n);
}

// Everything the Status tab shows, refreshed by the page every few seconds.
static void handleStatus() {
    net::Info ni = net::info();
    printer::Status ps = printer::status();
    String t = "";  // stays empty until the clock has been set from the internet
    if (net::timeValid()) {
        time_t now = time(nullptr);
        struct tm tm;
        localtime_r(&now, &tm);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
        t = buf;
    }
    String j = "{";
    j += "\"version\":\"" FIRMWARE_VERSION "\"";
    j += ",\"uptime\":" + String(millis() / 1000);
    j += ",\"time\":" + jsonStr(t);
    j += ",\"net\":{\"state\":" + jsonStr(ni.state) + ",\"ap\":" + b(ni.apActive) +
         ",\"apSsid\":" + jsonStr(AP_SSID) + ",\"apIp\":" + jsonStr(ni.apIp) +
         ",\"sta\":" + b(ni.staConnected) + ",\"ssid\":" + jsonStr(ni.ssid) +
         ",\"ip\":" + jsonStr(ni.staIp) + ",\"rssi\":" + String(ni.rssi) +
         ",\"hostname\":" + jsonStr(g_settings.hostname) + "}";
    j += ",\"fs\":{\"total\":" + String((uint32_t)LittleFS.totalBytes()) +
         ",\"used\":" + String((uint32_t)LittleFS.usedBytes()) + "}";
    j += ",\"job\":{\"active\":" + String(b(ps.jobActive)) + ",\"number\":" + String(ps.jobNumber) +
         ",\"bytes\":" + String(ps.jobBytes) + ",\"pages\":" + String(ps.jobPages) +
         ",\"completed\":" + String(ps.jobsCompleted) + "}";
    j += ",\"paperOut\":" + String(b(parport::paperOut()));
    j += ",\"storageFull\":" + String(b(ps.storageFull));
    j += ",\"rxBytes\":" + String(parport::bytesReceived());
    j += ",\"buffered\":" + String((uint32_t)parport::buffered());
    parport::Stats port = parport::stats();
    j += ",\"port\":{\"holding\":" + String(b(port.holding)) + ",\"holds\":" + String(port.holdCount) +
         ",\"maxHoldMs\":" + String(port.maxHoldMs) + ",\"maxGapMs\":" + String(port.maxStrobeGapMs) +
         ",\"sinceStrobeMs\":" + String(port.msSinceStrobe) + ",\"longStrobes\":" + String(port.longStrobes) + "}";
    j += ",\"heap\":" + String(ESP.getFreeHeap());
    j += "}";
    sendJson(j);
}

// Lists the files in the prints folder. The page groups them into jobs by the
// "jobNNNNN" at the start of each name. "busy" marks files of the job still
// being printed.
static void handleFiles() {
    String j = "[";
    File dir = LittleFS.open(PRINTS_DIR);
    bool first = true;
    if (dir && dir.isDirectory()) {
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            if (f.isDirectory()) continue;
            String name = f.name();
            int slash = name.lastIndexOf('/');  // some LittleFS versions return the full path
            if (slash >= 0) name = name.substring(slash + 1);
            if (!first) j += ",";
            first = false;
            j += "{\"n\":" + jsonStr(name) + ",\"s\":" + String((uint32_t)f.size()) +
                 ",\"t\":" + String((uint32_t)f.getLastWrite()) +
                 ",\"busy\":" + b(printer::fileInUse(name)) + "}";
        }
    }
    j += "]";
    sendJson(j);
}

static void handleDelete() {
    String name = server.arg("name");
    if (!validName(name)) return sendError(400, "bad file name");
    if (printer::fileInUse(name)) return sendError(409, "file is being printed");
    if (!LittleFS.remove(String(PRINTS_DIR "/") + name)) return sendError(404, "not found");
    sendOk();
}

// Deleting while iterating over a directory is unreliable, so the names are
// collected first and deleted afterwards.
static void handleDeleteAll() {
    std::vector<String> names;
    File dir = LittleFS.open(PRINTS_DIR);
    if (dir && dir.isDirectory()) {
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            String name = f.name();
            int slash = name.lastIndexOf('/');
            if (slash >= 0) name = name.substring(slash + 1);
            if (!f.isDirectory() && !printer::fileInUse(name)) names.push_back(name);
        }
    }
    dir.close();
    int n = 0;
    for (const String& name : names) n += LittleFS.remove(String(PRINTS_DIR "/") + name) ? 1 : 0;
    sendJson("{\"ok\":true,\"deleted\":" + String(n) + "}");
}

static void handleGetSettings() {
    const Settings& s = g_settings;
    const DipSwitches& d = s.dip;
    String j = "{";
    j += "\"saveImage\":" + String(b(s.saveImage));
    j += ",\"imageFormat\":" + String(s.imageFormat);
    j += ",\"saveText\":" + String(b(s.saveText));
    j += ",\"saveRaw\":" + String(b(s.saveRaw));
    j += ",\"crop\":" + String(b(s.crop));
    j += ",\"topOffset\":" + String(s.topOffset);
    j += ",\"jobTimeout\":" + String(s.jobTimeout);
    j += ",\"sound\":" + String(b(s.sound));
    j += ",\"volume\":" + String(s.volume);
    j += ",\"realtime\":" + String(b(s.realtime));
    j += ",\"country\":" + String(d.country);
    j += ",\"formLength12\":" + String(b(d.formLength12));
    j += ",\"nlq\":" + String(b(d.nlq));
    j += ",\"condensed\":" + String(b(d.condensed));
    j += ",\"beeper\":" + String(b(d.beeper));
    j += ",\"autoLineFeed\":" + String(b(d.autoLineFeed));
    j += ",\"softwareSelect\":" + String(b(d.softwareSelect));
    j += ",\"slashedZero\":" + String(b(d.slashedZero));
    j += ",\"hostname\":" + jsonStr(s.hostname);
    j += ",\"tz\":" + jsonStr(s.tz);
    j += ",\"countries\":[";
    for (int i = 0; i < font::NUM_COUNTRIES; i++) {
        if (i) j += ",";
        j += jsonStr(font::countryName(i));
    }
    j += "]}";
    sendJson(j);
}

// Applies the submitted settings, saves them and passes them on to the parts
// of the firmware that use them. Out-of-range numbers are clamped.
static void handlePostSettings() {
    Settings& s = g_settings;
    DipSwitches& d = s.dip;
    s.saveImage = argBool("saveImage", s.saveImage);
    s.imageFormat = argInt("imageFormat", s.imageFormat, 0, 1);
    s.saveText = argBool("saveText", s.saveText);
    s.saveRaw = argBool("saveRaw", s.saveRaw);
    s.crop = argBool("crop", s.crop);
    s.topOffset = argInt("topOffset", s.topOffset, 0, 108);
    s.jobTimeout = argInt("jobTimeout", s.jobTimeout, 1, 3600);
    s.sound = argBool("sound", s.sound);
    s.volume = argInt("volume", s.volume, 0, 100);
    s.realtime = argBool("realtime", s.realtime);
    d.country = argInt("country", d.country, 0, font::NUM_COUNTRIES - 1);
    d.formLength12 = argBool("formLength12", d.formLength12);
    d.nlq = argBool("nlq", d.nlq);
    d.condensed = argBool("condensed", d.condensed);
    d.beeper = argBool("beeper", d.beeper);
    d.autoLineFeed = argBool("autoLineFeed", d.autoLineFeed);
    d.softwareSelect = argBool("softwareSelect", d.softwareSelect);
    d.slashedZero = argBool("slashedZero", d.slashedZero);
    // A host name may contain only letters, digits and hyphens.
    if (server.hasArg("hostname")) {
        String h = server.arg("hostname");
        h.trim();
        bool ok = h.length() > 0 && h.length() <= 32;
        for (size_t i = 0; ok && i < h.length(); i++) ok = isalnum((unsigned char)h[i]) || h[i] == '-';
        if (ok) s.hostname = h;
    }
    if (server.hasArg("tz")) {
        s.tz = server.arg("tz");
        s.tz.trim();
        if (s.tz.isEmpty()) s.tz = DEFAULT_TZ;
        setenv("TZ", s.tz.c_str(), 1);  // takes effect at once
        tzset();
    }
    settingsSave();
    audio::configure(s.sound, s.volume, s.realtime);
    printer::applySettings();
    sendOk();
}

// A scan takes a few seconds, so it runs in the background: the first request
// starts it and the page polls until the result is ready.
static void handleScan() {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true);
        return sendJson("{\"scanning\":true}");
    }
    if (n == WIFI_SCAN_RUNNING) return sendJson("{\"scanning\":true}");
    String j = "{\"scanning\":false,\"networks\":[";
    for (int i = 0; i < n; i++) {
        if (i) j += ",";
        j += "{\"ssid\":" + jsonStr(WiFi.SSID(i)) + ",\"rssi\":" + String(WiFi.RSSI(i)) +
             ",\"secure\":" + b(WiFi.encryptionType(i) != WIFI_AUTH_OPEN) + "}";
    }
    j += "]}";
    WiFi.scanDelete();
    sendJson(j);
}

// The reply is sent before switching networks, because the switch may cut
// off the browser that asked for it (if it is connected to the access point).
static void handleWifi() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    if (ssid.isEmpty() || ssid.length() > 32 || pass.length() > 63) return sendError(400, "invalid SSID or password");
    sendOk();
    delay(200);
    net::connect(ssid, pass);
}

static void handleForget() {
    sendOk();
    delay(200);
    net::forget();
}

// Called repeatedly by the WebServer as the uploaded file arrives in chunks;
// each chunk is queued as if it had come in through the parallel port.
static void handleUpload() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_WRITE && up.currentSize) parport::inject(up.buf, up.currentSize);
}

static void handleTestPage() {
    std::string page = buildTestPage();
    parport::inject((const uint8_t*)page.data(), page.size());
    sendOk();
}

static void handleEndJob() {
    printer::requestEndJob();
    sendOk();
}

static void handleReboot() {
    sendOk();
    delay(300);
    ESP.restart();
}

static const char* contentType(const String& name) {
    if (name.endsWith(".png")) return "image/png";
    if (name.endsWith(".bmp")) return "image/bmp";
    if (name.endsWith(".txt")) return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

// Sends a file's contents to the browser, a chunk at a time through
// writeAll() (WebServer::streamFile() truncated downloads on a slow link).
// The buffer is allocated per download because static RAM is nearly full.
static void sendBody(File& f) {
    constexpr size_t CHUNK = 1460;
    std::unique_ptr<uint8_t[]> mem(new (std::nothrow) uint8_t[CHUNK]);
    uint8_t* buf = mem.get();
    if (!buf) return;
    WiFiClient client = server.client();
    for (;;) {
        int n = f.read(buf, CHUNK);
        if (n <= 0 || !writeAll(client, buf, n)) return;
    }
}

// Serves /prints/<file>. Returns false if the URI is not a stored print.
static bool serveFile(const String& uri) {
    String prefix = PRINTS_DIR "/";
    if (!uri.startsWith(prefix)) return false;
    String name = uri.substring(prefix.length());
    if (!validName(name)) return false;
    File f = LittleFS.open(uri, "r");
    if (!f || f.isDirectory()) return false;
    if (server.hasArg("dl")) server.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
    // A file still being written changes, so the browser must not cache it.
    server.sendHeader("Cache-Control", printer::fileInUse(name) ? "no-store" : "max-age=60");
    server.setContentLength(f.size());
    server.send(200, contentType(name), "");
    sendBody(f);
    f.close();
    return true;
}

// Everything not registered in begin(): stored prints, captive-portal
// redirects, or a 404.
static void handleNotFound() {
    if (server.method() == HTTP_GET && serveFile(server.uri())) return;
    // Captive portal: while the access point is running, a request for any
    // other host name (a phone checking for internet access, say) is
    // redirected to the setup page.
    if (net::apActive()) {
        String host = server.hostHeader();
        String apIp = WiFi.softAPIP().toString();
        if (host != apIp && host != g_settings.hostname + ".local") {
            server.sendHeader("Location", "http://" + apIp + "/", true);
            server.send(302, "text/plain", "");
            return;
        }
    }
    server.send(404, "text/plain", "Not found");
}

void begin() {
    server.on("/", HTTP_GET, handleIndex);
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/files", HTTP_GET, handleFiles);
    server.on("/api/delete", HTTP_POST, handleDelete);
    server.on("/api/deleteall", HTTP_POST, handleDeleteAll);
    server.on("/api/settings", HTTP_GET, handleGetSettings);
    server.on("/api/settings", HTTP_POST, handlePostSettings);
    server.on("/api/scan", HTTP_GET, handleScan);
    server.on("/api/wifi", HTTP_POST, handleWifi);
    server.on("/api/forget", HTTP_POST, handleForget);
    // The upload handler receives the file; the first lambda answers once it is complete.
    server.on("/api/print", HTTP_POST, []() { sendOk(); }, handleUpload);
    server.on("/api/testpage", HTTP_POST, handleTestPage);
    server.on("/api/endjob", HTTP_POST, handleEndJob);
    server.on("/api/reboot", HTTP_POST, handleReboot);
    server.onNotFound(handleNotFound);
    server.begin();
}

// Handles at most one pending request; called from the Arduino loop().
void loop() { server.handleClient(); }

}  // namespace web
