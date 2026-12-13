// ---------------------------------------------------------------------------
// App — chat loop: input, slash commands, streaming, transcript, touch scroll
// ---------------------------------------------------------------------------

#include "app.h"
#include "strutil.h"
#include "theme.h"

namespace {
const char* kHelpText =
    "Commands\n"
    "- `/clear` — start a fresh conversation (drops all context)\n"
    "- `/config` — re-enter API settings (base URL, key, model, prompt)\n"
    "- `/config wifi` — re-enter the WiFi network\n"
    "- `/model <name>` — switch model without full config\n"
    "\n"
    "Keys\n"
    "- **Enter** send · **Bksp/Del** delete · **Left/Right** move the caret\n"
    "- **Aa / Sym** letters and symbols · **Ctrl+C** stop a streaming reply\n"
    "\n"
    "Scroll the transcript with your finger. The conversation keeps its full "
    "context until you `/clear`. Reasoning models show their thinking dimmed "
    "above the answer.";

const char* kWelcomeText =
    "Hi — I'm your Tab5 assistant. Type a message and press **Enter**.\n\n"
    "Try `/help` for commands, or ask me anything.";

// Dim the runs of reasoning ("thinking") lines so the real answer stands out.
// Code/inline-code runs keep their own background color and stay legible.
void dimThinkRuns(std::vector<VisualLine>& vls) {
  for (auto& vl : vls)
    for (auto& r : vl.runs)
      if (r.bg < 0) r.fg = theme::muted;
}
}  // namespace

void App::enterChat() {
  _phase = Phase::Chat;
  _input.clear();
  if (_history.empty()) {
    _transcript.clear();
    appendAssistantBlock(kWelcomeText);
  }
  _dirty = true;
}

void App::tickChat() {
  handleTouchScroll();

  // A prompt may be queued while WiFi (re)connects.
  if (_pendingPrompt.length() && !_streaming) {
    if (WiFi.status() == WL_CONNECTED) {
      String p = _pendingPrompt;
      _pendingPrompt = "";
      doSubmit(p);
    } else {
      if (!_connecting) {
        startConnect();
      } else if (millis() - _connectStart > WIFI_CONNECT_TIMEOUT_MS) {
        appendInfoLine("WiFi reconnect failed — check your network.", theme::error);
        _pendingPrompt = "";
      }
    }
  }

  while (_kb.available()) {
    auto ev = _kb.oldest();
    if (ev.ctrl) {
      char c0 = ev.chars.length() ? tolower((unsigned char)ev.chars[0]) : 0;
      if (c0 == 'c' && _streaming) _llm.abort();
      continue;  // drained: the unit's small event buffer must never fill up
    }
    if (_streaming || _connecting) continue;  // input locked while busy
    bool enter = _input.applyChars(ev.chars.c_str(), ev.chars.length());
    if (enter) {
      String t = _input.value();
      _input.clear();
      submitPrompt(t);
    } else {
      _dirty = true;
    }
  }

  if (_streaming) {
    // Throttle preview redraws to ~25 fps.
    if (_previewPending && millis() - _lastPreviewMs > 40) {
      _lastPreviewMs = millis();
      _previewPending = false;
      _dirty = true;
    }
    if (_llm.poll()) finishStream();
  }
}

void App::submitPrompt(const String& raw) {
  String t = strTrim(raw);
  if (t.length() == 0) return;
  if (t.startsWith("/")) {
    runCommand(t);
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    appendInfoLine("WiFi not connected — reconnecting…", theme::warn);
    startConnect();
    _pendingPrompt = t;
    return;
  }
  doSubmit(t);
}

void App::doSubmit(const String& text) {
  appendUserMessage(text);
  _history.push_back({"user", text});
  trimHistory();

  LlmConfig cfg;
  cfg.base_url = _settings.api_base_url;
  cfg.api_key = _settings.api_key;
  cfg.model = _settings.model;
  cfg.system_prompt = _settings.system_prompt;

  _assistantBuf = "";
  _pendingLine = "";
  _inCode = false;
  _reasoningNow = false;
  _sawReasoning = false;
  _streaming = true;
  _previewPending = false;
  _transcript.setFollow(true);

  // start() blocks until the response headers arrive (slow first token ⇒ long
  // freeze): paint the streaming state + LED once so the screen doesn't look hung.
  updateLed();
  drawFrame();

  _llm.start(cfg, _history, [this](const char* s, size_t n, bool r) { onToken(s, n, r); });
  if (_llm.state() == LlmClient::State::Failed) finishStream();
  _dirty = true;
}

void App::runCommand(const String& cmd) {
  String c = strToLower(cmd);
  if (c == "/clear") {
    _history.clear();
    _transcript.clear();
    appendInfoLine("(conversation cleared)", theme::muted);
  } else if (c == "/help") {
    appendAssistantBlock(kHelpText);
  } else if (c.startsWith("/config")) {
    String arg = strToLower(strTrim(cmd.substring(7)));
    // "/config wifi" re-enters the network setup, otherwise the API fields.
    enterSetupField(arg == "wifi" ? Phase::SetupSsid : Phase::SetupBase);
  } else if (c.startsWith("/model ")) {
    String m = strTrim(cmd.substring(7));
    if (m.length()) {
      _settings.model = m;
      _store.save(_settings);
      appendInfoLine("Model set to: " + m, theme::accent);
    } else {
      appendInfoLine("Usage: /model <name>", theme::warn);
    }
  } else {
    appendInfoLine("Unknown command: " + cmd + " — try /help", theme::warn);
  }
}

// ---- streaming -------------------------------------------------------------

void App::onToken(const char* s, size_t n, bool reasoning) {
  if (reasoning != _reasoningNow) {  // thinking <-> answer transition
    if (_pendingLine.length()) flushPendingLine();
    if (reasoning) {
      if (!_sawReasoning) appendInfoLine("Thinking...", theme::muted);
      _sawReasoning = true;
    } else if (_sawReasoning) {
      // label the real answer once the thinking is done
      std::vector<VisualLine> out;
      VisualLine lab;
      lab.runs.push_back({theme::bold, theme::assistant, -1, "Assistant", 8});
      finishVisualLine(lab);
      out.push_back(std::move(lab));
      _transcript.append(std::move(out));
    }
    _reasoningNow = reasoning;
  }
  for (size_t i = 0; i < n; ++i) {
    if (s[i] == '\n') flushPendingLine();
    else if (s[i] != '\r') _pendingLine += s[i];  // drop CR from CRLF endings
  }
  if (!reasoning) _assistantBuf += String(s, n);  // history keeps the answer only
  _previewPending = true;
}

void App::flushPendingLine() {
  if (_pendingLine.length() == 0) return;  // avoid spurious spacer lines
  bool fence = _md.isFenceLine(_pendingLine.c_str());
  std::vector<VisualLine> out;
  _md.renderLine(_pendingLine.c_str(), _inCode, out);
  if (fence) _inCode = !_inCode;
  if (_reasoningNow) dimThinkRuns(out);
  _transcript.append(std::move(out));
  _pendingLine = "";
}

void App::finishStream() {
  bool aborted = _llm.wasAborted();
  String error = _llm.errorText();
  LlmClient::State st = _llm.state();
  _streaming = false;

  flushPendingLine();

  if (_assistantBuf.length()) {
    _history.push_back({"assistant", _assistantBuf});
    trimHistory();
  } else if (aborted) {
    appendInfoLine("(stopped)", theme::muted);
  } else if (_sawReasoning && st == LlmClient::State::Done) {
    appendInfoLine("(stopped while thinking - no answer was produced)", theme::warn);
  }
  if (st == LlmClient::State::Failed && error.length()) {
    appendInfoLine(error, theme::error);
  }

  _assistantBuf = "";
  _reasoningNow = false;
  _sawReasoning = false;
  _input.clear();
  _dirty = true;
}

void App::trimHistory() {
  while (_history.size() > MAX_HISTORY_MESSAGES) _history.erase(_history.begin());
  size_t total = 0;
  for (const auto& m : _history) total += m.content.length();
  while (_history.size() > 2 && total > MAX_HISTORY_CHARS) {
    total -= _history[0].content.length();
    _history.erase(_history.begin());
  }
}

// ---- transcript helpers ------------------------------------------------------

int16_t App::viewRightEdge() const {
  const Rect v = _ui.view();
  return v.x + v.w - 4;
}

void App::appendUserMessage(const String& text) {
  std::vector<VisualLine> out;
  VisualLine lab;
  lab.runs.push_back({theme::bold, theme::accent, -1, "You", 8});
  finishVisualLine(lab);
  out.push_back(std::move(lab));
  wrapPlain(M5.Display, viewRightEdge(), text.c_str(), theme::body, theme::text, out);
  _transcript.append(std::move(out));
}

void App::appendAssistantBlock(const String& markdownText) {
  std::vector<VisualLine> out;
  VisualLine lab;
  lab.runs.push_back({theme::bold, theme::assistant, -1, "Assistant", 8});
  finishVisualLine(lab);
  out.push_back(std::move(lab));

  bool inCode = false;
  String rest = markdownText;
  auto renderOneLine = [&](const String& line) {
    bool fence = _md.isFenceLine(line.c_str());
    std::vector<VisualLine> tmp;
    _md.renderLine(line.c_str(), inCode, tmp);
    if (fence) inCode = !inCode;
    for (auto& vl : tmp) out.push_back(std::move(vl));
  };

  int pos;
  while ((pos = rest.indexOf('\n')) >= 0) {
    String line = rest.substring(0, pos);
    rest = rest.substring(pos + 1);
    renderOneLine(line);
  }
  renderOneLine(rest);

  _transcript.append(std::move(out));
}

void App::appendInfoLine(const String& text, uint16_t color) {
  std::vector<VisualLine> out;
  wrapPlain(M5.Display, viewRightEdge(), text.c_str(), theme::italic, color, out);
  _transcript.append(std::move(out));
}

// ---- touch / LED -------------------------------------------------------------

void App::handleTouchScroll() {
  auto t = M5.Touch.getDetail();
  const Rect v = _ui.view();
  if (t.wasPressed()) {  // touch just started (M5Unified 0.3.x API)
    _touchActive = (t.x >= v.x && t.x < v.x + v.w && t.y >= v.y && t.y < v.y + v.h);
    _touchLastY = t.y;
  } else if (_touchActive) {
    if (M5.Touch.getCount() == 0 || t.wasReleased()) {
      _touchActive = false;
    } else if (t.isPressed()) {
      int16_t dy = (int16_t)(_touchLastY - t.y);
      if (dy != 0) {
        _transcript.nudgeScroll(dy);
        _touchLastY = t.y;
        _dirty = true;
      }
    }
  }
}

void App::updateLed() {
  if (millis() - _lastLedMs < 250) return;
  _lastLedMs = millis();
  bool blinkOn = ((millis() / 250) % 2) == 0;
  uint8_t r = 0, g = 0, b = 0;
  if (_phase == Phase::Chat) {
    if (_streaming) {          // green pulse while tokens flow
      g = blinkOn ? 220 : 70;
      b = 40;
    } else if (WiFi.status() != WL_CONNECTED) {  // orange: offline
      r = 190;
      g = 110;
    } else {                   // calm blue-green idle
      g = 60;
      b = 150;
    }
  } else if (_connecting) {    // yellow pulse while connecting
    r = blinkOn ? 200 : 60;
    g = blinkOn ? 170 : 60;
  } else {                     // dim blue in setup screens
    b = 120;
    g = 40;
  }
  _kb.setLed(r, g, b);
}

bool App::cursorBlink() const { return ((millis() / 400) % 2) == 0; }

// ---- frame drawing -------------------------------------------------------------

void App::drawFrame() {
  switch (_phase) {
    case Phase::TrySavedWifi:
    case Phase::ConnectWifi: {
      String status;
      bool err = false;
      String hint;
      if (_connecting) {
        int dots = (int)((millis() - _connectStart) / 400 % 4);
        status = "Connecting to \"" + _settings.wifi_ssid + "\"";
        for (int i = 0; i < dots; ++i) status += ".";
        hint = "[Ctrl+C] change network";
      } else {
        status = _entryStatus;
        err = _entryStatusError;
        hint = (_connectFromSaved && _phase == Phase::TrySavedWifi)
                   ? "[Enter] reconfigure · [Ctrl+C] change network"
                   : "[Enter] retry · [Ctrl+C] change network";
      }
      _ui.drawEntryScreen("WiFi", "Connecting to your network.", "Network (SSID)",
                          _settings.wifi_ssid, _settings.wifi_ssid.length(), false, _connecting,
                          hint, status, err);
      break;
    }
    case Phase::SetupSsid:
    case Phase::SetupPass:
    case Phase::SetupBase:
    case Phase::SetupKey:
    case Phase::SetupModel:
    case Phase::SetupPrompt: {
      EntryMeta m = entryMeta(_phase);
      _ui.drawEntryScreen(m.title, m.desc, m.label, _input.value(), _input.caret(), m.masked,
                          cursorBlink(), m.hint, _entryStatus, _entryStatusError);
      break;
    }
    case Phase::Chat: {
      _ui.drawHeader(_settings.model, WiFi.status() == WL_CONNECTED, WiFi.RSSI(),
                     (int)_history.size(), _streaming);

      std::vector<VisualLine> preview;
      bool havePreview = false;
      if (_streaming && _pendingLine.length()) {
        _md.renderLine(_pendingLine.c_str(), _inCode, preview);
        if (_reasoningNow) dimThinkRuns(preview);
        havePreview = true;
      }
      _transcript.drawAll(havePreview ? &preview : nullptr);

      _ui.drawInput(_input.value(), _input.caret(), cursorBlink(), !_streaming && !_connecting,
                    _streaming);
      break;
    }
    default:
      break;
  }
}
