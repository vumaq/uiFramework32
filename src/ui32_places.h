// Places and time zones (uiFramework32): the settings page's town search, and the time zone that comes with a place.
//
//   ui32::placesRoute(server);          // GET /api/places?q=  towns matching q (Open-Meteo's geocoding; needs the internet)
//   ui32::tzRule("Pacific/Auckland")    // its POSIX rule for the clock, or nullptr for a zone the board doesn't know
//   ui32::validCoord("-43.53", 90)      // a latitude (90) or longitude (180) as typed
//
// The zones come from tools/make_zones.py (src/ui32_zones.h).
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include "ui32_zones.h"
#include "ui32_setup.h"  // sendJson

namespace ui32 {

const char *tzRule(const char *name) {
  int lo = 0, hi = N_TZ_ZONES - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, c = strcmp(name, TZ_ZONES[mid].name);
    if (!c) return TZ_ZONES[mid].rule;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return nullptr;
}

bool validCoord(const char *s, float lim) {
  char *end;
  float v = strtof(s, &end);
  return *s && !*end && !isnan(v) && fabsf(v) <= lim;
}

void placesRoute(WebServer &server) {
  static WebServer *srv;
  srv = &server;
  server.on("/api/places", HTTP_GET, [] {
    if (WiFi.status() != WL_CONNECTED) return srv->send(503, "text/plain", "no internet");
    String q = srv->arg("q");
    q.trim();
    if (!q.length() || q.length() > 60) return srv->send(400, "text/plain", "q");
    String enc;
    for (char c : q) {
      if (isalnum((uint8_t)c) || c == '-' || c == '.') enc += c;
      else {
        char b[4];
        snprintf(b, sizeof b, "%%%02X", (uint8_t)c);
        enc += b;
      }
    }
    NetworkClientSecure client;
    client.setInsecure();  // a public place-name lookup; nothing private is sent
    client.setHandshakeTimeout(10);
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(10000);
    if (!http.begin(client, "https://geocoding-api.open-meteo.com/v1/search?count=8&language=en&format=json&name=" + enc))
      return srv->send(502, "text/plain", "lookup failed");
    int code = http.GET();
    if (code != 200) {
      http.end();
      return srv->send(502, "text/plain", "lookup failed");
    }
    JsonDocument src;
    DeserializationError err = deserializeJson(src, http.getString());
    http.end();
    JsonDocument out;
    JsonArray a = out.to<JsonArray>();
    if (!err)
      for (JsonObject r : src["results"].as<JsonArray>()) {
        const char *tz = r["timezone"] | "";
        if (!tzRule(tz)) continue;  // a zone the board doesn't know
        JsonObject o = a.add<JsonObject>();
        String name = r["name"] | "";
        for (const char *k : {"admin1", "country"})
          if (r[k].is<const char *>() && strlen(r[k]) && name.indexOf((const char *)r[k]) < 0) name += String(", ") + (const char *)r[k];
        o["name"] = name;
        char la[16], lo[16];
        snprintf(la, sizeof la, "%.4f", (float)(r["latitude"] | 0.0));
        snprintf(lo, sizeof lo, "%.4f", (float)(r["longitude"] | 0.0));
        o["lat"] = la;
        o["lon"] = lo;
        o["timezone"] = tz;
      }
    sendJson(*srv, 200, out);
  });
}

}  // namespace ui32
