#pragma once

// ---------------------------------------------------------------------------
// Settings — WiFi + API credentials persisted in NVS (ESP32 Preferences)
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <Preferences.h>

struct Settings {
  String wifi_ssid;
  String wifi_pass;
  String api_base_url;   // e.g. "https://api.openai.com/v1" (no trailing slash)
  String api_key;
  String model;
  String system_prompt;
};

class SettingsStore {
 public:
  void begin();
  bool load(Settings& s);   // fills defaults for missing keys; true if NVS opened
  void save(const Settings& s);
  // Non-const: Preferences::getString() is not a const method.
  bool hasWifiCreds();
  bool hasApiCreds();

 private:
  Preferences _prefs;
};
