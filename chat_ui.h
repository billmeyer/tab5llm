#pragma once

// ---------------------------------------------------------------------------
// ChatUi — screen layout + chrome (header, input box, setup entry screens).
// The transcript itself is drawn by Transcript inside the "view" rect.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <M5GFX.h>
#include "theme.h"

struct Rect {
  int16_t x = 0, y = 0, w = 0, h = 0;
};

class ChatUi {
 public:
  void begin(M5GFX& lcd);

  const Rect& header() const { return _header; }
  const Rect& view() const { return _view; }
  const Rect& input() const { return _input; }

  void drawSplash(const String& line1, const String& line2);
  void drawHeader(const String& model, bool wifiUp, int8_t rssi, int historyMsgs, bool streaming);
  // `caret` is the insertion point (0..text.length()); the visible window
  // follows it.
  void drawInput(const String& text, size_t caret, bool cursorOn, bool enabled, bool streaming);

  // Full-screen setup dialog: one labeled text field at a time.
  void drawEntryScreen(const String& title, const String& description, const String& label,
                       const String& value, size_t caret, bool masked, bool cursorOn,
                       const String& hint, const String& status, bool statusError);

 private:
  M5GFX* _lcd = nullptr;
  Rect _header, _view, _input;
};
