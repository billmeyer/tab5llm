#pragma once

// ---------------------------------------------------------------------------
// Tab5 LLM Chat — small string helpers
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <cctype>
#include <string>

// TRAP: the m5stack/esp32 core overrides String::substring(beginIndex, endIndex)
// to take an END INDEX, where standard Arduino takes beginIndex + LENGTH.
// (See WString.h in the core: "substring(unsigned int beginIndex, unsigned int
// endIndex)".) A two-arg call with a non-zero start silently drops characters
// from the end under one semantics or the other, so this helper builds the
// result from single-arg substring() + remove(), which behave identically on
// every core. (Elsewhere in this project all two-arg calls use the substring(0,
// n) form, which is the same under either semantics.)
inline String strTrim(const String& s) {
  size_t b = 0;
  while (b < s.length() && isspace((unsigned char)s[b])) ++b;
  size_t e = s.length();
  while (e > b && isspace((unsigned char)s[e - 1])) --e;
  if (b == 0 && e == s.length()) return s;
  String out = s.substring(b);  // single-arg: s[b..end) on every core
  out.remove(e - b);            // drop chars from index (e-b) on
  return out;
}

inline String strToLower(const String& s) {
  String r = s;
  r.toLowerCase();
  return r;
}

// std::string overload (markdown renderer works with plain C++ strings)
inline std::string strTrim(const std::string& s) {
  size_t b = 0;
  while (b < s.size() && isspace((unsigned char)s[b])) ++b;
  size_t e = s.size();
  while (e > b && isspace((unsigned char)s[e - 1])) --e;
  return s.substr(b, e - b);
}

// Normalize a user-entered base URL: add scheme if missing, strip trailing '/'.
inline String normalizeBaseUrl(const String& in) {
  String s = strTrim(in);
  if (s.length() == 0) return s;
  int p = s.indexOf("://");  // ESP32 core 3.x: indexOf returns int, -1 = not found
  if (p < 0) {
    s = "https://" + s;
  } else if (s.substring(0, p) != "http" && s.substring(0, p) != "https") {
    // unknown scheme — keep as typed, HTTPClient will reject it
  }
  while (s.endsWith("/")) s.remove(s.length() - 1);
  return s;
}
