// Firmware updates from GitHub releases, and the web routes the settings pages use for them (uiFramework32).
//
// A project configures it, then includes it (its own updater.h does this):
//
//   #include "version.h"                       // FW_VERSION
//   #define UI32_NAME "valve32"                 // the release file is <name>.bin, and the user agent <name>/<version>
//   #define UI32_REPO "vumaq/valve32-releases"  // public, where the builds are released
//   #define UI32_NVS "v32fw"                    // its own Preferences namespace (the roll-back's count)
//   #define UI32_LOG Serial                     // or USBSerial
//   #define UI32_CORE 0                         // the core the update task runs on
//   #include <ui32_updater.h>
//
// Checking asks GitHub for the latest release; installing downloads the .bin into the other app slot over verified
// HTTPS (the core's built-in CA list) and restarts into it. The version before stays in the first slot: if the new
// one restarts FW_MAX_TRIES times without running for FW_VALID_AFTER_MS, the board goes back to it (the bootloader
// this core ships doesn't do that itself). Settings are kept: they're in their own flash area.
// updater::routes(server) adds GET/POST /api/update and GET /api/notes (what's new in the last 3 releases).
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <Update.h>
#include "esp_ota_ops.h"
#include "esp_app_desc.h"

#if !defined(UI32_NAME) || !defined(UI32_REPO) || !defined(UI32_NVS) || !defined(FW_VERSION)
#error "define FW_VERSION, UI32_NAME, UI32_REPO and UI32_NVS before including ui32_updater.h"
#endif
#ifndef UI32_LOG
#define UI32_LOG Serial
#endif
#ifndef UI32_CORE
#define UI32_CORE 0
#endif

static const char *UPDATE_REPO = UI32_REPO;
static const char *UPDATE_ASSET = UI32_NAME ".bin";
const uint32_t FW_VALID_AFTER_MS = 30000;
const int FW_MAX_TRIES = 3;

namespace updater {

enum State { IDLE, CHECKING, UP_TO_DATE, AVAILABLE, NO_RELEASE, OFFLINE, CHECK_FAILED, INSTALLING, INSTALL_FAILED, DONE };
volatile int state = IDLE;
volatile int progress = 0;  // 0-100 while installing
char latest[24] = "";       // the latest release's version, without the v
char url[256] = "";         // its .bin
char error[64] = "";
volatile bool wantCheck = false, wantInstall = false;
String testUrl;             // serial U<url>: install from here (http allowed), for testing

// "1.10.2" > "1.9" ; anything that isn't numbers counts as 0
int compareVersions(const char *a, const char *b) {
  for (int i = 0; i < 4; i++) {
    long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
    if (x != y) return x < y ? -1 : 1;
    if (*a == '.') a++;
    if (*b == '.') b++;
  }
  return 0;
}

void fail(int st, const char *msg) {
  strlcpy(error, msg, sizeof error);
  state = st;
  UI32_LOG.printf("update: %s\n", msg);
}

void check() {
  if (WiFi.status() != WL_CONNECTED) {
    state = OFFLINE;
    return;
  }
  state = CHECKING;
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  http.setUserAgent(UI32_NAME "/" FW_VERSION);
  http.useHTTP10(true);  // a plain answer that ends when the connection closes: never sent in chunks
  if (!http.begin(client, String("https://api.github.com/repos/") + UPDATE_REPO + "/releases/latest")) {
    fail(CHECK_FAILED, "couldn't reach GitHub");
    return;
  }
  http.addHeader("Accept", "application/vnd.github+json");
  int code = http.GET();
  if (code == 404) {  // no releases yet
    http.end();
    state = NO_RELEASE;
    return;
  }
  if (code != 200) {
    http.end();
    char m[48];
    snprintf(m, sizeof m, "GitHub answered %d", code);
    fail(CHECK_FAILED, m);
    return;
  }
  // only the parts needed (the release notes can be long)
  JsonDocument filter;
  filter["tag_name"] = true;
  filter["assets"][0]["name"] = true;
  filter["assets"][0]["browser_download_url"] = true;
  // the whole answer first (a few KB), so a slow network can't cut the reading short part way
  String body = http.getString();
  http.end();
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  if (err) {
    UI32_LOG.printf("update: %u bytes from GitHub, starting: %.80s\n", body.length(), body.c_str());
    char m[64];
    snprintf(m, sizeof m, "couldn't read GitHub's answer (%s, %u bytes)", err.c_str(), body.length());
    fail(CHECK_FAILED, m);
    return;
  }
  const char *tag = doc["tag_name"] | "";
  if (*tag == 'v' || *tag == 'V') tag++;
  strlcpy(latest, tag, sizeof latest);
  url[0] = 0;
  for (JsonObject a : doc["assets"].as<JsonArray>())
    if (!strcmp(a["name"] | "", UPDATE_ASSET)) strlcpy(url, a["browser_download_url"] | "", sizeof url);
  if (compareVersions(latest, FW_VERSION) <= 0) state = UP_TO_DATE;
  else if (!url[0]) fail(CHECK_FAILED, "the release has no " UI32_NAME ".bin");
  else state = AVAILABLE;
  UI32_LOG.printf("update: this %s, latest %s%s\n", FW_VERSION, latest, state == AVAILABLE ? " (available)" : "");
}

// what's new in the last 3 releases, for the settings page: asked for by the page, fetched here (the phone may be on
// the setup network, with no internet of its own) and kept until the next restart
String notesJson;          // [{"tag_name","published_at","body"}, ...] as GitHub gives them (only those parts)
volatile int notesState = 0;  // 0 not fetched, 1 fetching, 2 ready, 3 couldn't
volatile bool wantNotes = false;

void fetchNotes() {
  if (WiFi.status() != WL_CONNECTED) {
    notesState = 3;
    return;
  }
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  http.setUserAgent(UI32_NAME "/" FW_VERSION);
  http.useHTTP10(true);
  if (!http.begin(client, String("https://api.github.com/repos/") + UPDATE_REPO + "/releases?per_page=3")) {
    notesState = 3;
    return;
  }
  http.addHeader("Accept", "application/vnd.github+json");
  int code = http.GET();
  String body = code == 200 ? http.getString() : String();
  http.end();
  JsonDocument filter, doc;
  filter[0]["tag_name"] = true;
  filter[0]["published_at"] = true;
  filter[0]["body"] = true;
  if (code != 200 || deserializeJson(doc, body, DeserializationOption::Filter(filter))) {
    UI32_LOG.printf("update: couldn't get the release notes (%d)\n", code);
    notesState = 3;
    return;
  }
  notesJson = "";
  serializeJson(doc, notesJson);
  notesState = 2;
}

void install(const String &from) {
  state = INSTALLING;
  progress = 0;
  bool plain = from.startsWith("http://");  // only from the serial test command
  NetworkClient plainClient;
  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();  // the download is checked to really be GitHub's
  tls.setHandshakeTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(20000);
  http.setUserAgent(UI32_NAME "/" FW_VERSION);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);  // GitHub sends release files from another host
  bool begun = plain ? http.begin(plainClient, from) : http.begin(tls, from);
  if (!begun) return fail(INSTALL_FAILED, "couldn't start the download");
  int code = http.GET();
  if (code != 200) {
    http.end();
    char m[48];
    snprintf(m, sizeof m, "download answered %d", code);
    return fail(INSTALL_FAILED, m);
  }
  int size = http.getSize();
  if (size <= 0) {
    http.end();
    return fail(INSTALL_FAILED, "download has no size");
  }
  if (!Update.begin(size, U_FLASH)) {
    http.end();
    return fail(INSTALL_FAILED, "too big for the board");
  }
  UI32_LOG.printf("update: installing %d bytes\n", size);
  NetworkClient *s = http.getStreamPtr();
  static uint8_t buf[4096];
  int got = 0;
  uint32_t lastData = millis();
  while (got < size && http.connected()) {
    int n = s->available();
    if (n <= 0) {
      if (millis() - lastData > 20000) break;
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    n = s->readBytes(buf, min(n, (int)sizeof buf));
    if (Update.write(buf, n) != (size_t)n) break;
    got += n;
    lastData = millis();
    progress = (int)((int64_t)got * 100 / size);
  }
  http.end();
  if (got < size) {
    Update.abort();
    return fail(INSTALL_FAILED, "the download stopped part way");
  }
  if (!Update.end(true)) {  // checks the image before switching to it
    return fail(INSTALL_FAILED, "the download wasn't a valid firmware");
  }
  {  // on trial until it has run for a while (bootCheck, confirmWhenRunning)
    Preferences p;
    p.begin(UI32_NVS);
    p.putUChar("tries", 0);
    p.putBool("trial", true);
    p.end();
  }
  progress = 100;
  state = DONE;
  UI32_LOG.println("update: installed, restarting");
  delay(1500);  // the page shows it's done
  ESP.restart();
}

void task(void *) {
  for (;;) {
    if (wantCheck) {
      wantCheck = false;
      check();
      if (state == CHECK_FAILED) {  // once more: a slow or busy network can spoil one answer
        vTaskDelay(pdMS_TO_TICKS(2000));
        check();
      }
    }
    if (wantNotes) {
      wantNotes = false;
      fetchNotes();
    }
    if (wantInstall) {
      wantInstall = false;
      if (testUrl.length()) install(testUrl);
      else if (url[0]) install(url);  // (the page has already shown it as installing)
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

void begin() { xTaskCreatePinnedToCore(task, "update", 12288, nullptr, 1, nullptr, UI32_CORE); }

// first thing at start-up: a new version that keeps restarting goes back to the one before
void bootCheck() {
  Preferences p;
  p.begin(UI32_NVS);
  if (p.getBool("trial", false)) {
    int tries = p.getUChar("tries", 0) + 1;
    if (tries > FW_MAX_TRIES) {
      p.putBool("trial", false);
      p.end();
      const esp_partition_t *back = esp_ota_get_next_update_partition(nullptr);  // the other slot
      UI32_LOG.printf("update: version %s keeps restarting: going back\n", FW_VERSION);
      if (back && esp_ota_set_boot_partition(back) == ESP_OK) {
        UI32_LOG.flush();
        delay(100);
        ESP.restart();
      }
      UI32_LOG.println("update: couldn't go back");
      return;
    }
    p.putUChar("tries", tries);
    UI32_LOG.printf("update: trying version %s (start %d of %d)\n", FW_VERSION, tries, FW_MAX_TRIES);
  }
  p.end();
}

// at start-up: whether this firmware is new since the last start and came over USB, not as an update over Wi-Fi
// (which starts "on trial", above). Told by the build's hash, kept in the project's store as "fwhash". True once.
bool flashedOverUsb(Preferences &store) {
  char h[17] = "";
  esp_app_get_elf_sha256(h, sizeof h);
  if (store.getString("fwhash", "") == h) return false;
  Preferences p;
  p.begin(UI32_NVS, true);
  bool overWifi = p.getBool("trial", false);
  p.end();
  store.putString("fwhash", h);
  return !overWifi;
}

// from the loop: once this version has run long enough, it's kept
void confirmWhenRunning() {
  static bool done = false;
  if (done || millis() < FW_VALID_AFTER_MS) return;
  done = true;
  Preferences p;
  p.begin(UI32_NVS);
  if (p.getBool("trial", false)) {
    p.putBool("trial", false);
    UI32_LOG.printf("update: version %s kept\n", FW_VERSION);
  }
  p.end();
}

// the settings page's routes. busy: why it mustn't install now (e.g. "it's watering"), or nullptr
void routes(WebServer &server, const char *(*busy)() = nullptr) {
  static WebServer *srv;
  static const char *(*why)();
  srv = &server, why = busy;
  // this version, and the latest release (checks GitHub when asked: ?check=1)
  server.on("/api/update", HTTP_GET, [] {
    static const char *names[] = {"idle", "checking", "up_to_date", "available", "no_release", "offline",
                                  "check_failed", "installing", "install_failed", "done"};
    if (srv->hasArg("check") && state != CHECKING && state != INSTALLING && state != DONE) {
      state = CHECKING;
      wantCheck = true;
    }
    JsonDocument d;
    d["version"] = FW_VERSION;
    d["state"] = names[state];
    d["latest"] = latest;
    d["progress"] = progress;
    d["error"] = error;
    String out;
    serializeJson(d, out);
    srv->sendHeader("Cache-Control", "no-store");
    srv->send(200, "application/json", out);
  });
  // install the latest release (then it restarts)
  server.on("/api/update", HTTP_POST, [] {
    if (state != AVAILABLE) return srv->send(409, "text/plain", "no update to install");
    const char *no = why ? why() : nullptr;
    if (no) return srv->send(409, "text/plain", no);
    state = INSTALLING;
    progress = 0;
    wantInstall = true;
    srv->send(200, "text/plain", "ok");
  });
  // the last 3 releases' notes: {"state":"ready","releases":[...]}, or fetching (ask again) or failed
  server.on("/api/notes", HTTP_GET, [] {
    if (notesState == 0 || (notesState == 3 && srv->hasArg("again"))) {
      notesState = 1;
      wantNotes = true;
    }
    String out = notesState == 2 ? "{\"state\":\"ready\",\"releases\":" + notesJson + "}"
                                 : String("{\"state\":\"") + (notesState == 3 ? "failed" : "fetching") + "\"}";
    srv->sendHeader("Cache-Control", "no-store");
    srv->send(200, "application/json", out);
  });
}

}  // namespace updater

