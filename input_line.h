#pragma once

// ---------------------------------------------------------------------------
// InputLine — a single-line text buffer fed by keyboard character events.
// Used for the chat prompt and every setup-screen field.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include "config.h"

class InputLine {
 public:
  explicit InputLine(size_t max_chars = MAX_INPUT_CHARS) : _maxChars(max_chars) {}

  // Feed one keyboard event (Character mode). Returns true if Enter was in it.
  bool applyChars(const char* chars, size_t len);

  const String& value() const { return _buf; }
  void setValue(const String& v) {
    _buf = v;
    if (_buf.length() > _maxChars) _buf = _buf.substring(0, _maxChars);
  }
  void clear() { _buf = ""; }
  size_t length() const { return _buf.length(); }

 private:
  String _buf;
  size_t _maxChars;
};
