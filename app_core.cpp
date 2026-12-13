// ---------------------------------------------------------------------------
// App — boot, on-device setup screens, WiFi connect state machine
// ---------------------------------------------------------------------------

#include "app.h"
#include "strutil.h"
#include "theme.h"

void App::begin() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;  // M5Unified starts Serial for us (0.3.x API)
  M5.begin(cfg);

  // arduino-cli builds default to CORE_DEBUG_LEVEL=0, which silently swallows
  // every M5_LOG* call. Raise the serial target at runtime instead.
  M5.Log.setLogLevel(m5::log_target_serial, ESP_LOG_INFO);

  auto& lcd = M5.Display;
  if (lcd.height() > lcd.width()) lcd.setRotation(3);  // ensure landscape

  _ui.begin(lcd);
  const Rect v = _ui.view();
  _transcript.begin(lcd, v.x, v.y, v.w, v.h);
  _md.begin(lcd, viewRightEdge());

  _store.begin();
  _store.load(_settings);
  applyBuildDefaults();

  _ui.drawSplash("Tab5 LLM", "ESP32-P4 · Tab5 Keyboard");
  delay(400);

  if (!_kb.begin()) {
    _ui.drawEntryScreen("Error",
                        "The Tab5 Keyboard (A164) was not detected on Ext.Port1.",
                        "CHECK CONNECTION", "", 0, false, false,
                        "Seat the keyboard firmly in Ext.Port1, then power-cycle the Tab5.",
                        "", true);
    while (true) delay(1000);
  }

  if (_settings.wifi_ssid.length()) {
    _connectFromSaved = true;
    startConnect();
    _phase = Phase::TrySavedWifi;
  } else {
    enterSetupField(Phase::SetupSsid);
  }
}

void App::loop() {
  M5.update();
  _kb.update();

  switch (_phase) {
    case Phase::TrySavedWifi:
    case Phase::ConnectWifi:
      tickConnect();
      break;
    case Phase::SetupSsid:
      tickEntry(Phase::SetupSsid);
      break;
    case Phase::SetupPass:
      tickEntry(Phase::SetupPass);
      break;
    case Phase::SetupBase:
      tickEntry(Phase::SetupBase);
      break;
    case Phase::SetupKey:
      tickEntry(Phase::SetupKey);
      break;
    case Phase::SetupModel:
      tickEntry(Phase::SetupModel);
      break;
    case Phase::SetupPrompt:
      tickEntry(Phase::SetupPrompt);
      break;
    case Phase::Chat:
      tickChat();
      break;
    default:
      break;
  }

  updateLed();
  if (_dirty) {
    drawFrame();
    _dirty = false;
  }
  delay(15);  // ~60 fps cap; drawing is the real cost
}

App::EntryMeta App::entryMeta(Phase p) const {
  switch (p) {
    case Phase::SetupSsid:
      return {"WiFi setup", "First, connect to a network.", "Network (SSID)", false,
              "[Enter] next · [Bksp] delete"};
    case Phase::SetupPass:
      return {"WiFi setup",
              "Password for \"" + _settings.wifi_ssid + "\". Leave empty if the network is open.",
              "Password", true, "[Enter] connect · [Bksp] delete"};
    case Phase::SetupBase:
      return {"API setup",
              "OpenAI-compatible endpoint root (without /chat/completions). Works with OpenAI, "
              "Ollama, LM Studio, vLLM and friends.",
              "Base URL", false, "[Enter] next · prefilled = keep current"};
    case Phase::SetupKey:
      return {"API setup", "Sent as Authorization: Bearer <key>. Leave empty to keep the saved key.",
              "API key", true, "[Enter] next · [Bksp] delete"};
    case Phase::SetupModel:
      return {"API setup", "Model name passed in the request body.", "Model", false,
              "[Enter] next · e.g. gpt-4o-mini, llama3.1"};
    case Phase::SetupPrompt:
      return {"API setup", "System prompt prepended to every conversation.", "System prompt", false,
              "[Enter] finish · prefilled = keep current"};
    default:
      return {"", "", "", false, ""};
  }
}

void App::enterSetupField(Phase p) {
  _phase = p;
  _entryStatus = "";
  _entryStatusError = false;
  switch (p) {
    case Phase::SetupSsid:
      _input.setValue(_settings.wifi_ssid);
      break;
    case Phase::SetupPass:
      _input.setValue(_settings.wifi_pass);
      break;
    case Phase::SetupBase:
      _input.setValue(_settings.api_base_url.length() ? _settings.api_base_url
                                                      : String(API_BASE_URL_DEFAULT));
      break;
    case Phase::SetupKey:
      _input.setValue(_settings.api_key);
      break;
    case Phase::SetupModel:
      _input.setValue(_settings.model.length() ? _settings.model : String(MODEL_NAME_DEFAULT));
      break;
    case Phase::SetupPrompt:
      _input.setValue(_settings.system_prompt.length() ? _settings.system_prompt
                                                       : String(SYSTEM_PROMPT_DEFAULT));
      break;
    default:
      break;
  }
  _dirty = true;
}

void App::tickEntry(Phase p) {
  while (_kb.available()) {
    auto ev = _kb.oldest();
    if (ev.ctrl || ev.alt) continue;  // plain typing only in entry fields
    bool enter = _input.applyChars(ev.chars.c_str(), ev.chars.length());
    _entryStatus = "";
    _entryStatusError = false;
    if (enter) {
      confirmEntry(p);
      return;
    }
    _dirty = true;
  }
}

void App::confirmEntry(Phase p) {
  String v = strTrim(_input.value());
  switch (p) {
    case Phase::SetupSsid:
      if (v.length() == 0) {
        _entryStatus = "SSID is required";
        _entryStatusError = true;
        _dirty = true;
        return;
      }
      _settings.wifi_ssid = v;
      enterSetupField(Phase::SetupPass);
      break;
    case Phase::SetupPass:
      _settings.wifi_pass = _input.value();  // as typed (no trim)
      _connectFromSaved = false;
      startConnect();
      _phase = Phase::ConnectWifi;
      break;
    case Phase::SetupBase: {
      String base = normalizeBaseUrl(v);
      if (base.length()) _settings.api_base_url = base;
      enterSetupField(Phase::SetupKey);
      break;
    }
    case Phase::SetupKey:
      if (v.length()) _settings.api_key = v;  // empty → keep previous key
      enterSetupField(Phase::SetupModel);
      break;
    case Phase::SetupModel:
      if (v.length() == 0) {
        _entryStatus = "Model name is required";
        _entryStatusError = true;
        _dirty = true;
        return;
      }
      _settings.model = v;
      enterSetupField(Phase::SetupPrompt);
      break;
    case Phase::SetupPrompt:
      if (v.length()) _settings.system_prompt = v;
      finishSetupAndEnterChat(true);
      break;
    default:
      break;
  }
}

// Fill the three credential fields that load() leaves empty when no NVS value
// exists yet, from build-time defaults (secrets.h). The base URL, model and
// system prompt are already defaulted by SettingsStore::load(). Nothing is
// persisted here: a successful WiFi connect saves the working credentials,
// and /config writes its own values — both of which then take precedence.
void App::applyBuildDefaults() {
  if (_settings.wifi_ssid.isEmpty()) _settings.wifi_ssid = WIFI_SSID_DEFAULT;
  if (_settings.wifi_pass.isEmpty()) _settings.wifi_pass = WIFI_PASS_DEFAULT;
  if (_settings.api_key.isEmpty())   _settings.api_key = API_TOKEN_DEFAULT;
}

void App::startConnect() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  WiFi.begin(_settings.wifi_ssid.c_str(), _settings.wifi_pass.c_str());
  _connecting = true;
  _connectStart = millis();
  _entryStatus = "";
  _entryStatusError = false;
  _dirty = true;
}

void App::tickConnect() {
  // The unit's internal event buffer only holds ~16 events, so drain it on
  // every pass — even while connecting — and act only on Ctrl+C / Enter.
  bool wantCtrlC = false;
  bool wantEnter = false;
  while (_kb.available()) {
    auto ev = _kb.oldest();
    if (ev.ctrl) {
      if (ev.chars.length() && tolower((unsigned char)ev.chars[0]) == 'c') wantCtrlC = true;
    } else if (ev.chars.indexOf('\r') >= 0 || ev.chars.indexOf('\n') >= 0) {
      wantEnter = true;
    }
  }

  if (_connecting) {
    uint32_t el = millis() - _connectStart;
    if (el / 400 != (el - 15) / 400) _dirty = true;  // refresh spinner dots

    if (wantCtrlC) {
      WiFi.disconnect(true);
      _connecting = false;
      enterSetupField(Phase::SetupSsid);
      return;
    }
    if (WiFi.status() == WL_CONNECTED) {
      _connecting = false;
      _store.save(_settings);  // persist working WiFi creds immediately
      if (_settings.api_key.length()) {
        enterChat();
      } else {
        enterSetupField(Phase::SetupBase);
      }
    } else if (el > WIFI_CONNECT_TIMEOUT_MS) {
      _connecting = false;
      _entryStatus = "Could not connect — check SSID and password";
      _entryStatusError = true;
      _dirty = true;
    }
  } else if (wantCtrlC) {
    // Connection failed / waiting for user: Ctrl+C goes back to network entry.
    enterSetupField(Phase::SetupSsid);
  } else if (wantEnter) {
    if (_connectFromSaved && _phase == Phase::TrySavedWifi) {
      enterSetupField(Phase::SetupSsid);  // saved creds no longer work
    } else {
      startConnect();
    }
  }
}

void App::finishSetupAndEnterChat(bool keepHistory) {
  _store.save(_settings);
  if (!keepHistory) _history.clear();
  enterChat();
}
