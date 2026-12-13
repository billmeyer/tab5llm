#include "input_line.h"

bool InputLine::applyChars(const char* chars, size_t len) {
  bool enter = false;
  for (size_t i = 0; i < len; ++i) {
    uint8_t c = (uint8_t)chars[i];
    if (c == '\r' || c == '\n') {
      enter = true;            // Enter submits; ignore any further chars in event
      break;
    }
    if (c == 0x7F || c == '\b') {
      if (_buf.length()) _buf.remove(_buf.length() - 1);
      continue;
    }
    if (c == '\t') continue;   // Tab has no meaning in these fields
    if ((c >= 0x20 && c < 0x7F) || c >= 0x80) {
      // ASCII printable or UTF-8 pass-through (keyboard firmware may emit both)
      if (_buf.length() < _maxChars) _buf += (char)c;
    }
  }
  return enter;
}
