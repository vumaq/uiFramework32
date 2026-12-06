// The setup network and joining the home Wi-Fi (uiFramework32): the board's own Wi-Fi network (192.168.4.1), where
// every other address leads to the settings page so phones open it on joining, and the settings page's Wi-Fi
// section. Joining a network set on the page restarts the board on it a few seconds later.
//
//   ui32::Setup net;
//   net.ssid = "valve32";               // the setup network's name
//   net.landing = "/admin";             // where other addresses lead on it
//   net.fixedPass = "mySetupPass";       // a fixed password, or leave it out for ui32_appass.h's own (and its route)
//   net.home(cfg.ssid, sizeof cfg.ssid, cfg.pass, sizeof cfg.pass, [] { saveSoon(200); });
//   net.routes(server);                 // /api/scan, /api/wifi, /api/status (and /api/appass), other addresses
//   net.startAp(); net.stopAp();        // the setup network on and off (restartAp: with a new password)
//   net.join(false);                    // join the saved home network (true: set on the page, so restart once joined)
//   net.poll();                         // often, from the task that serves the page
//
//   GET  /api/scan     nearby Wi-Fi networks (scanning takes a few seconds: ask again)
//   POST /api/wifi     {ssid, pass}: keep them and join
//   GET  /api/status   joining: none / connecting / connected / failed, the address, whether the setup network is on,
//                      and whether it's about to restart (joined a network set on the page)
//   POST /api/appass   {pass}: the setup network's own password ("" for open, once a home Wi-Fi is saved), without a
//                      fixed one. With no home Wi-Fi saved it always has one (the board's own, if none: needPass)
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>
#include "ui32_appass.h"

#ifndef UI32_LOG
#define UI32_LOG Serial
#endif

namespace ui32 {

static const IPAddress AP_IP(192, 168, 4, 1);

// answers for the page
void sendJson(WebServer &server, int code, JsonDocument &doc) {
  String out;
  serializeJson(doc, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", out);
}
bool readJson(WebServer &server, JsonDocument &in) {
  if (deserializeJson(in, server.arg("plain"))) {
    server.send(400, "text/plain", "not JSON");
    return false;
  }
  return true;
}

struct Setup {
  const char *ssid = "setup";
  const char *landing = "/";
  const char *fixedPass = nullptr;
  uint32_t joinTimeoutMs = 20000, restartAfterMs = 4000;

  volatile bool apOn = false;
  volatile bool pageOpened = false;  // the page has been opened on the setup network (pageServed)
  volatile int joinState = 0;        // 0 none, 1 connecting, 2 connected, 3 failed

  void home(char *s, size_t sLen, char *p, size_t pLen, void (*save)()) {
    homeSsid = s, homeSsidLen = sLen, homePass = p, homePassLen = pLen, saveHome = save;
  }
  const char *pass() const { return fixedPass ? fixedPass : apPass; }
  bool haveHome() const { return homeSsid && homeSsid[0]; }

  // with no home Wi-Fi saved (a new board), the setup network always has a password: one of the board's own (which
  // the screen shows) if none is kept. Only once it's on a home network can the page make it open
  void needPass() {
    if (fixedPass || apPass[0] || haveHome()) return;
    newApPass();
    UI32_LOG.println("setup network: no home Wi-Fi yet, so a password of its own");
  }

  void startAp() {
    needPass();
    WiFi.setAutoReconnect(false);  // retrying a network that isn't there makes this one drop phones
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
    WiFi.softAP(ssid, pass()[0] ? pass() : nullptr);  // WPA2 with a password; open without
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", AP_IP);
    pageOpened = false;
    apOn = true;
    UI32_LOG.printf("setup network \"%s\" %s, http://%s/\n", ssid, pass()[0] ? "with a password" : "open",
                    AP_IP.toString().c_str());
  }

  void stopAp() {
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    apOn = false;
    UI32_LOG.println("setup network off");
  }

  void join(bool fromPage) {
    WiFi.disconnect(false);
    if (!homeSsid || !homeSsid[0]) {
      joinState = 0;
      return;
    }
    WiFi.begin(homeSsid, homePass);
    joinState = 1;
    joinSince = millis();
    joinFromPage = fromPage;
  }

  // the setup network's password changed: restart it (phones on it drop off and join again with the new one)
  void restartAp() {
    if (apOn) restartApAt = millis() | 1;
  }

  // the page was served: on the setup network, that's someone setting it up (the screen can stop saying how)
  void pageServed() {
    if (apOn) pageOpened = true;
  }

  void routes(WebServer &server) {
    static Setup *me;
    static WebServer *srv;
    me = this, srv = &server;
    server.on("/api/scan", HTTP_GET, [] {
      int n = WiFi.scanComplete();
      JsonDocument d;
      if (n == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true);  // in the background
        d["scanning"] = true;
      } else if (n == WIFI_SCAN_RUNNING) {
        d["scanning"] = true;
      } else {
        d["scanning"] = false;
        JsonArray a = d["networks"].to<JsonArray>();
        for (int k = 0; k < n && a.size() < 20; k++) {  // strongest first, each name once
          int best = -1;
          for (int i = 0; i < n; i++) {
            String s = WiFi.SSID(i);
            if (!s.length()) continue;
            bool seen = false;
            for (JsonObject o : a) seen |= s == (const char *)o["ssid"];
            if (!seen && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
          }
          if (best < 0) break;
          JsonObject o = a.add<JsonObject>();
          o["ssid"] = WiFi.SSID(best);
          o["rssi"] = WiFi.RSSI(best);
          o["open"] = WiFi.encryptionType(best) == WIFI_AUTH_OPEN;
        }
        WiFi.scanDelete();  // the next ask starts a new scan
      }
      sendJson(*srv, 200, d);
    });
    server.on("/api/wifi", HTTP_POST, [] {
      JsonDocument in;
      if (!readJson(*srv, in)) return;
      if (!in["ssid"].is<const char *>() || !strlen(in["ssid"])) return srv->send(400, "text/plain", "need a network name");
      strlcpy(me->homeSsid, in["ssid"], me->homeSsidLen);
      strlcpy(me->homePass, in["pass"] | "", me->homePassLen);
      if (me->saveHome) me->saveHome();
      srv->send(200, "text/plain", "ok");
      me->join(true);
    });
    server.on("/api/status", HTTP_GET, [] {
      static const char *names[] = {"none", "connecting", "connected", "failed"};
      JsonDocument d;
      d["state"] = names[me->joinState];
      d["ssid"] = me->homeSsid;
      if (WiFi.status() == WL_CONNECTED) d["ip"] = WiFi.localIP().toString();
      d["ap"] = (bool)me->apOn;
      d["restarting"] = me->restartAt != 0;  // joined a network set on the page: it restarts on it
      sendJson(*srv, 200, d);
    });
    if (!fixedPass)
      server.on("/api/appass", HTTP_POST, [] {  // {"pass": "..."} sets it, {"pass": ""} makes it open again
        JsonDocument in;
        if (!readJson(*srv, in)) return;
        if (!in["pass"].is<const char *>()) return srv->send(400, "text/plain", "need pass");
        const char *p = in["pass"];
        if (*p && !validApPass(p)) return srv->send(400, "text/plain", "8 to 63 letters, digits or symbols, no spaces");
        if (!*p && !me->haveHome())
          return srv->send(400, "text/plain", "it keeps a password until it's on your Wi-Fi");
        saveApPass(p);
        srv->send(200, "text/plain", "ok");
        if (me->apOn) me->restartApAt = millis() + 1500 | 1;  // once the answer has reached the page
      });
    server.onNotFound([] {  // any other address: on the setup network (phones checking for a captive portal), the page
      if (me->apOn && srv->client().localIP() == AP_IP) {
        srv->sendHeader("Location", String("http://") + AP_IP.toString() + me->landing, true);
        srv->send(302, "text/plain", "");
      } else srv->send(404, "text/plain", "not found");
    });
  }

  void poll() {
    if (apOn) dns.processNextRequest();
    if (restartAt && (long)(millis() - restartAt) >= 0) {
      UI32_LOG.println("restarting (Wi-Fi set)");
      delay(100);
      ESP.restart();
    }
    if (restartApAt && (long)(millis() - restartApAt) >= 0) {
      restartApAt = 0;
      needPass();
      WiFi.softAP(ssid, pass()[0] ? pass() : nullptr);  // phones on it drop off and join again with the new password
    }
    if (joinState == 1) {  // joining: give up after 20 s (and stop retrying, which makes the setup network drop phones)
      wl_status_t st = WiFi.status();
      if (st == WL_CONNECTED) {
        joinState = 2;
        if (joinFromPage) {  // set on the page: restart on it once the page has said so (the settings are saved by then)
          restartAt = millis() + restartAfterMs | 1;
          UI32_LOG.printf("joined %s, restarting in %u s\n", homeSsid, (unsigned)(restartAfterMs / 1000));
        }
      } else if (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL || millis() - joinSince > joinTimeoutMs) {
        joinState = 3;
        if (apOn) WiFi.disconnect(false);
      }
    } else if (joinState == 2 && WiFi.status() != WL_CONNECTED) {
      joinState = 3;
    }
  }

 private:
  DNSServer dns;
  char *homeSsid = nullptr, *homePass = nullptr;
  size_t homeSsidLen = 0, homePassLen = 0;
  void (*saveHome)() = nullptr;
  uint32_t joinSince = 0, restartAt = 0, restartApAt = 0;
  bool joinFromPage = false;
};

}  // namespace ui32
