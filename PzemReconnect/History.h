#pragma once
#include <LittleFS.h>
#include <Preferences.h>
#include <time.h>
#include "Config.h"

// Only the network task touches this file, the cursor and the W5500.
class History {
  struct Event {
    int64_t utcMs;
    uint32_t boot;
    uint32_t state;
  };
  static_assert(sizeof(Event) == 16, "Unexpected history format");
  static constexpr size_t limit = 512 * 1024;
  static constexpr size_t batch = 16;
  const char *names[3] = {"running", "stopped", "changeover"};
  char path[32] = {};
  Preferences prefs;
  uint32_t boot = 0, cursor = 0, length = 0;
  uint32_t start = 0, wait = 0;
  int64_t epoch = 0;
  bool ready = false;
  char payload[2304];

  bool blank(const esp_partition_t *p) {
    uint8_t buf[256];
    for (size_t i = 0; i < p->size; i += sizeof(buf)) {
      if (esp_partition_read(p, i, buf, sizeof(buf)) != ESP_OK) return false;
      for (uint8_t b : buf) if (b != 0xff) return false;
    }
    return true;
  }

  bool clearFile() {
    // A power cut between these operations can replay events, never skip new ones.
    if (!prefs.putUInt("offset", 0)) return false;
    cursor = 0;
    if (!LittleFS.remove(path)) return false;
    length = 0;
    return true;
  }

 public:
  void begin(const char *id, const esp_partition_t *p) {
    if (!p || strcmp(p->label, "spiffs") != 0) return;
    if (!LittleFS.begin(false)) {
      // Never format a non-empty partition on mount failure.
      if (!blank(p) || !LittleFS.begin(true)) return;
    }
    snprintf(path, sizeof(path), "/%s.bin", id);
    if (!prefs.begin(id, false)) return;
    boot = prefs.getUInt("boot", 0) + 1;
    if (!boot || !prefs.putUInt("boot", boot)) return;
    cursor = prefs.getUInt("offset", 0);
    if (LittleFS.exists(path)) {
      File f = LittleFS.open(path, "r");
      if (!f) return;
      length = f.size();
    }
    if (length > limit || cursor > length || (length | cursor) % sizeof(Event)) return;
    ready = true;
    Serial.printf("[HISTORY] pending=%u\n", unsigned((length - cursor) / sizeof(Event)));
  }

  bool enabled() const { return ready; }
  bool hasClock() const { return epoch != 0; }
  void defer(uint32_t ms) { start = millis(); wait = ms; }

  // HTTP Date from the realtime server is UTC. Keep one anchor per boot.
  void sync(EthernetClient &client) {
    if (epoch) return;
    char line[96];
    size_t n = 0;
    uint32_t since = millis();
    while (millis() - since < 1000) {
      int c = client.read();
      if (c < 0) { delay(2); continue; }
      if (c == '\r') continue;
      if (c != '\n') {
        if (n < sizeof(line) - 1) line[n++] = char(c);
        continue;
      }
      if (!n) break;
      line[n] = 0;
      n = 0;
      if (strncasecmp(line, "Date:", 5)) continue;
      struct tm date = {};
      if (!strptime(line + 5, " %a, %d %b %Y %H:%M:%S GMT", &date) ||
          date.tm_year < 120 || date.tm_year > 200) break;
      setenv("TZ", "UTC0", 1);
      tzset();
      epoch = int64_t(mktime(&date)) * 1000 - esp_timer_get_time() / 1000;
      Serial.println("[HISTORY] UTC synced");
      return;
    }
    Serial.println("[HISTORY] waiting for HTTP Date");
  }

  bool append(int64_t uptime, const char *state) {
    if (!ready || !epoch || length >= limit) return false;
    uint32_t code = 0;
    while (code < 3 && strcmp(names[code], state)) ++code;
    if (code == 3) return false;
    Event e = {epoch + uptime, boot, code};
    File f = LittleFS.open(path, "a");
    if (!f || f.size() != length ||
        f.write((const uint8_t *)&e, sizeof(e)) != sizeof(e)) {
      Serial.println("[HISTORY] flash write failed");
      return false;
    }
    f.close();
    length += sizeof(e);
    if (length == limit) Serial.println("[HISTORY] flash queue full");
    return true;
  }

  void upload(HttpClient &http, const char *id) {
    if (!ready || cursor >= length || millis() - start < wait) return;
    defer(60000);
    File f = LittleFS.open(path, "r");
    if (!f || !f.seek(cursor)) return;
    size_t used = snprintf(payload, sizeof(payload), "{\"sensor_id\":\"%s\",\"events\":[", id);
    uint32_t next = cursor;
    for (size_t i = 0; i < batch && next < length; ++i) {
      Event e;
      if (f.read((uint8_t *)&e, sizeof(e)) != sizeof(e) || e.state >= 3) return;
      int n = snprintf(payload + used, sizeof(payload) - used,
          "%s{\"event_id\":\"%08lx-%lld\",\"status\":\"%s\",\"event_time_ms\":%lld}",
          i ? "," : "", (unsigned long)e.boot, (long long)e.utcMs,
          names[e.state], (long long)e.utcMs);
      if (n < 0 || size_t(n) + 3 > sizeof(payload) - used) return;
      used += n;
      next += sizeof(e);
    }
    f.close();
    strcpy(payload + used, "]}");
    http.setHttpResponseTimeout(HTTP_RESPONSE_MS);
    int rc = http.post(HISTORY_PATH, "application/json", payload);
    if (rc == HTTP_SUCCESS) rc = http.responseStatusCode();
    http.stop();
    Serial.printf("[HISTORY] result=%d\n", rc);
    // Only 204 means the entire batch has committed, including duplicates.
    if (rc != 204) {
      defer(rc == 404 || rc == 405 ? random(900000, 1200001) : random(60000, 120001));
      return;
    }
    if (next == length) {
      if (!clearFile()) return;
    } else {
      if (!prefs.putUInt("offset", next)) return;
      cursor = next;
    }
    defer(random(3000, 8001));
  }
};
