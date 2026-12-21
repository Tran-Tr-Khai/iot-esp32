#pragma once
#include <Preferences.h>

// Store both fields as one record. Only accept "PZEM0004 02:00:00:04:00:01".
inline bool parseIdentity(const char *record, char *sensor, uint8_t *address) {
  if (strlen(record) != 26 || strncmp(record, "PZEM", 4) || record[8] != ' ') return false;
  int number = 0;
  for (int i = 4; i < 8; ++i) {
    if (record[i] < '0' || record[i] > '9') return false;
    number = number * 10 + record[i] - '0';
  }
  if (number < 1 || number > 252) return false;

  uint8_t parsed[6] = {};
  bool allZero = true;
  for (int i = 0; i < 6; ++i) {
    const char *pair = record + 9 + 3 * i;
    if (!isxdigit((unsigned char)pair[0]) || !isxdigit((unsigned char)pair[1])) return false;
    if (i < 5 && pair[2] != ':') return false;
    char hex[] = {pair[0], pair[1], 0};
    parsed[i] = strtoul(hex, nullptr, 16);
    if (parsed[i]) allZero = false;
  }
  if (allZero || (parsed[0] & 1)) return false;
  memcpy(address, parsed, 6);
  memcpy(sensor, record, 8);
  sensor[8] = 0;
  return true;
}

inline void configureIdentity(char *sensor, uint8_t *address) {
  Preferences prefs;
  while (!prefs.begin("pzem-net", false)) {
    Serial.println("[CONFIG] NVS unavailable");
    delay(5000);
  }
  char saved[27] = {};
  bool valid = prefs.getString("identity", saved, sizeof(saved)) &&
               parseIdentity(saved, sensor, address);
  if (valid) Serial.printf("[CONFIG] %s. Send EDIT within 5 s to change.\n", saved);
  const uint32_t start = millis();
  while (valid && millis() - start < 5000) {
    if (Serial.available()) {
      String command = Serial.readStringUntil('\n');
      command.trim();
      if (command == "EDIT") valid = false;
    }
    delay(10);
  }
  if (!valid) Serial.println("[CONFIG] Enter PZEMxxxx XX:XX:XX:XX:XX:XX then LF");
  while (!valid) {
    if (!Serial.available()) {
      delay(20);
      continue;
    }
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (!parseIdentity(line.c_str(), sensor, address)) {
      Serial.println("[CONFIG] Invalid ID or MAC. Retry.");
      continue;
    }
    valid = prefs.putString("identity", line.c_str()) == line.length() &&
            prefs.getString("identity", saved, sizeof(saved)) && line == saved;
    Serial.println(valid ? "[CONFIG] saved" : "[CONFIG] write failed. Retry.");
  }
  prefs.end();
}
