#include "settings.h"
#include "config.h"

namespace {
constexpr char kNamespace[] = "tab5llm";
}  // namespace

void SettingsStore::begin() { _prefs.begin(kNamespace, true); }

bool SettingsStore::load(Settings& s) {
  s.wifi_ssid      = _prefs.getString("ssid", "");
  s.wifi_pass      = _prefs.getString("pass", "");
  s.api_base_url   = _prefs.getString("base", API_BASE_URL_DEFAULT);
  s.api_key        = _prefs.getString("key", "");
  s.model          = _prefs.getString("model", MODEL_NAME_DEFAULT);
  s.system_prompt  = _prefs.getString("prompt", SYSTEM_PROMPT_DEFAULT);
  return true;
}

void SettingsStore::save(const Settings& s) {
  _prefs.putString("ssid", s.wifi_ssid);
  _prefs.putString("pass", s.wifi_pass);
  _prefs.putString("base", s.api_base_url);
  _prefs.putString("key", s.api_key);
  _prefs.putString("model", s.model);
  _prefs.putString("prompt", s.system_prompt);
}

bool SettingsStore::hasWifiCreds() {
  return _prefs.getString("ssid", "").length() > 0;
}

bool SettingsStore::hasApiCreds() {
  return _prefs.getString("key", "").length() > 0;
}
