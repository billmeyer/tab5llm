#pragma once

// ---------------------------------------------------------------------------
// App — top-level state machine: boot → WiFi setup → API setup → chat loop.
// Everything runs in the main loop (no FreeRTOS tasks): keyboard events,
// non-blocking WiFi connect, streaming HTTP poll and screen redraws.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <vector>
#include "chat_ui.h"
#include "config.h"
#include "input_line.h"
#include "keyboard_input.h"
#include "llm_client.h"
#include "markdown.h"
#include "settings.h"
#include "transcript.h"

class App {
 public:
  void begin();
  void loop();

 private:
  enum class Phase {
    Boot,
    TrySavedWifi,   // connect using NVS-saved credentials
    SetupSsid,
    SetupPass,
    ConnectWifi,    // connect after on-screen entry (or retry)
    SetupBase,
    SetupKey,
    SetupModel,
    SetupPrompt,
    Chat
  };

  struct EntryMeta {
    String title, desc, label;
    bool masked;
    String hint;
  };

  EntryMeta entryMeta(Phase p) const;
  void enterSetupField(Phase p);
  void tickEntry(Phase p);
  void confirmEntry(Phase p);

  void applyBuildDefaults();
  void startConnect();
  void tickConnect();
  void finishSetupAndEnterChat(bool keepHistory);

  void enterChat();
  void tickChat();
  void submitPrompt(const String& text);
  void doSubmit(const String& text);
  void runCommand(const String& cmd);

  void appendUserMessage(const String& text);
  void appendAssistantBlock(const String& markdownText);
  void appendInfoLine(const String& text, uint16_t color);
  void flushPendingLine();
  void onToken(const char* s, size_t n, bool reasoning);
  void finishStream();
  void trimHistory();

  void handleTouchScroll();
  void updateLed();
  void drawFrame();
  bool cursorBlink() const;
  int16_t viewRightEdge() const;

  // Hardware + services
  KeyboardInput _kb;
  ChatUi _ui;
  Transcript _transcript;
  Markdown _md;
  LlmClient _llm;
  SettingsStore _store;
  Settings _settings;

  Phase _phase = Phase::Boot;
  InputLine _input;

  // WiFi connect state
  bool _connecting = false;
  bool _connectFromSaved = false;
  uint32_t _connectStart = 0;
  String _entryStatus;
  bool _entryStatusError = false;

  // Chat state
  std::vector<ChatMsg> _history;
  String _assistantBuf;    // full text of the in-flight reply (for history)
  String _pendingLine;     // markdown line being built, not yet committed
  bool _inCode = false;    // fenced-code state for the in-flight reply
  bool _reasoningNow = false;  // pending line is reasoning ("thinking") text
  bool _sawReasoning = false;  // this stream emitted any reasoning tokens
  bool _streaming = false;
  bool _previewPending = false;
  uint32_t _lastPreviewMs = 0;

  // Prompt queued while WiFi is (re)connecting
  String _pendingPrompt;

  // Misc
  uint32_t _lastLedMs = 0;
  bool _dirty = true;
  int16_t _touchLastY = 0;
  bool _touchActive = false;
};
