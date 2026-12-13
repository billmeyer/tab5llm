#pragma once

// ---------------------------------------------------------------------------
// Tab5 LLM Chat — small string helpers
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <cctype>
#include <string>

inline String strTrim(const String& s) {
  size_t b = 0;
  while (b < s.length() && isspace((unsigned char)s[b])) ++b;
  size_t e = s.length();
  while (e > b && isspace((unsigned char)s[e - 1])) --e;
  return s.substring(b, e - b);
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
