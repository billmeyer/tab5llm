#include "input_line.h"
#include <string.h>

namespace {

// The Character-mode firmware sends the key *name* ("enter", "backspace",
// "left", ...) as the payload for non-printable keys instead of control
// characters. One event is emitted per key press, so whole-payload matching
// can never collide with typed text (typing e-n-t-e-r arrives as five
// single-char events).
bool eqName(const char* s, size_t n, const char* name) {
  size_t m = strlen(name);
  if (n != m) return false;
  for (size_t i = 0; i < m; ++i)
    if (tolower((unsigned char)s[i]) != (uint8_t)name[i]) return false;
  return true;
}

// A payload of length > 1 made only of letters, digits and hyphens can only
// be a key name: one printable key press emits exactly one character, and
// multi-byte UTF-8 characters always contain bytes >= 0x80.
bool looksLikeKeyName(const char* s, size_t n) {
  if (n < 2) return false;
  for (size_t i = 0; i < n; ++i) {
    uint8_t c = (uint8_t)s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

// Length in bytes of the UTF-8 character starting at `pos`.
size_t utf8CharLen(const String& s, size_t pos) {
  uint8_t c = (uint8_t)s[pos];
  if (c < 0x80) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;  // stray continuation byte: treat as one
}

}  // namespace

bool InputLine::applyChars(const char* chars, size_t len) {
  if (len > 0) {
    if (eqName(chars, len, "enter")) return true;
    if (eqName(chars, len, "backspace")) {
      // Delete the whole UTF-8 character before the caret.
      size_t start = _pos;
      while (start > 0 && ((uint8_t)_buf[start - 1] & 0xC0) == 0x80) --start;
      if (start < _pos) { _buf.remove(start, _pos - start); _pos = start; }
      return false;
    }
    if (eqName(chars, len, "del")) {
      if (_pos < _buf.length()) _buf.remove(_pos, utf8CharLen(_buf, _pos));
      return false;
    }
    if (eqName(chars, len, "left"))  { if (_pos > 0) --_pos; return false; }
    if (eqName(chars, len, "right")) { if (_pos < _buf.length()) ++_pos; return false; }
    if (eqName(chars, len, "home"))  { _pos = 0; return false; }
    if (eqName(chars, len, "end"))   { _pos = _buf.length(); return false; }
    // "up", "down", "tab", "esc", "capslock", ...: no meaning in a single-line field.
    if (looksLikeKeyName(chars, len)) return false;
  }

  bool enter = false;
  for (size_t i = 0; i < len; ++i) {
    uint8_t c = (uint8_t)chars[i];
    if (c == '\r' || c == '\n') {
      enter = true;            // Enter submits; ignore any further chars in event
      break;
    }
    if (c == 0x7F || c == '\b') {
      size_t start = _pos;
      while (start > 0 && ((uint8_t)_buf[start - 1] & 0xC0) == 0x80) --start;
      if (start < _pos) { _buf.remove(start, _pos - start); _pos = start; }
      continue;
    }
    if (c == '\t') continue;   // Tab has no meaning in these fields
    if ((c >= 0x20 && c < 0x7F) || c >= 0x80) {
      // ASCII printable or UTF-8 pass-through (keyboard firmware may emit both).
      // This core's String has no insert(): splice with substrings.
      if (_buf.length() < _maxChars) {
        String out = _buf.substring(0, _pos);
        out += (char)c;
        out += _buf.substring(_pos);
        _buf = out;
        ++_pos;
      }
    }
  }
  return enter;
}
