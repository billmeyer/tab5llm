#include "markdown.h"
#include <algorithm>
#include <cstring>
#include "strutil.h"

namespace {

// Split into whitespace tokens; runs of spaces become their own token so the
// wrapper can drop leading spaces on a new line.
void tokenize(const std::string& s, std::vector<std::string>& toks) {
  size_t i = 0;
  while (i < s.size()) {
    if (s[i] == ' ') {
      size_t j = i;
      while (j < s.size() && s[j] == ' ') ++j;
      toks.push_back(s.substr(i, j - i));
      i = j;
    } else {
      size_t j = i;
      while (j < s.size() && s[j] != ' ') ++j;
      toks.push_back(s.substr(i, j - i));
      i = j;
    }
  }
}

size_t leadingSpaces(const char* s) {
  size_t i = 0;
  while (s[i] == ' ' || s[i] == '\t') ++i;
  return i;
}

}  // namespace

void wrapPlain(M5GFX& lcd, int16_t rightEdge, const std::string& text,
               const lgfx::IFont* font, uint16_t fg,
               std::vector<VisualLine>& out, int16_t x0) {
  if (text.empty()) {
    VisualLine vl;
    vl.height = 8;  // paragraph spacer
    out.push_back(std::move(vl));
    return;
  }

  std::vector<std::string> toks;
  tokenize(text, toks);

  VisualLine vl;
  int16_t x = x0;
  size_t srcPos = 0;  // index of the next unconsumed source character
  auto newLine = [&]() {
    finishVisualLine(vl);
    out.push_back(std::move(vl));
    vl = VisualLine{};
    x = x0;
  };

  for (const auto& tok : toks) {
    bool isSpace = !tok.empty() && tok[0] == ' ';
    if (isSpace && x == x0) { srcPos += tok.length(); continue; }
    int w = lcd.textWidth(tok.c_str(), font);
    if (x != x0 && x + w > rightEdge) newLine();
    if (isSpace && x == x0) { srcPos += tok.length(); continue; }  // became a leading space after the wrap
    if (x == x0 && w > rightEdge - x0) {
      // Unbreakable token wider than the line (long URL, minified code): hard break.
      for (char ch : tok) {
        std::string one(1, ch);
        int cw = lcd.textWidth(one.c_str(), font);
        if (x != x0 && x + cw > rightEdge) newLine();
        vl.runs.push_back({font, fg, -1, one, x, srcPos});
        ++srcPos;
        x += cw;
      }
      continue;
    }
    vl.runs.push_back({font, fg, -1, tok, x, srcPos});
    srcPos += tok.length();
    x += w;
  }
  finishVisualLine(vl);
  out.push_back(std::move(vl));
}

bool Markdown::isFenceLine(const char* text) const {
  return strncmp(text + leadingSpaces(text), "```", 3) == 0;
}

void Markdown::renderLine(const char* ctext, bool inCode, std::vector<VisualLine>& out) {
  std::string text(ctext);
  if (isFenceLine(text.c_str())) {
    fenceBar(text, out);
    return;
  }
  if (inCode) {
    wrapPlain(*_lcd, _right, text, theme::code, theme::codeFg, out, 10);
    return;
  }
  textLine(text, out);
}

void Markdown::fenceBar(const std::string& text, std::vector<VisualLine>& out) {
  size_t i = leadingSpaces(text.c_str());
  std::string lang = strTrim(text.substr(i + 3));
  if (lang.empty()) lang = "code";
  VisualLine vl;
  vl.code = true;
  vl.runs.push_back({theme::body, theme::muted, -1, "[" + lang + "]", 10});
  finishVisualLine(vl);
  out.push_back(std::move(vl));
}

void Markdown::textLine(const std::string& text, std::vector<VisualLine>& out) {
  // Heading: 1-6 '#' followed by a space.
  size_t h = 0;
  while (h < text.size() && text[h] == '#') ++h;
  if (h > 0 && h <= 6 && h < text.size() && text[h] == ' ') {
    wrapPlain(*_lcd, _right, text.substr(h + 1), theme::heading, theme::text, out, 8);
    return;
  }

  std::vector<StyleSeg> segs;
  parseInline(text, segs);

  if (segs.empty()) {
    VisualLine vl;
    vl.height = 8;
    out.push_back(std::move(vl));
    return;
  }

  VisualLine vl;
  int16_t x = 8;
  auto newLine = [&]() {
    finishVisualLine(vl);
    out.push_back(std::move(vl));
    vl = VisualLine{};
    x = 8;
  };

  for (const auto& seg : segs) {
    std::vector<std::string> toks;
    tokenize(seg.text, toks);
    for (const auto& tok : toks) {
      bool isSpace = !tok.empty() && tok[0] == ' ';
      if (isSpace && x == 8) continue;
      int w = _lcd->textWidth(tok.c_str(), seg.font);
      if (x != 8 && x + w > _right) newLine();
      if (isSpace && x == 8) continue;
      if (x == 8 && w > _right - 8) {
        for (char ch : tok) {
          std::string one(1, ch);
          int cw = _lcd->textWidth(one.c_str(), seg.font);
          if (x != 8 && x + cw > _right) newLine();
          vl.runs.push_back({seg.font, seg.fg, seg.bg, one, x});
          x += cw;
        }
        continue;
      }
      vl.runs.push_back({seg.font, seg.fg, seg.bg, tok, x});
      x += w;
    }
  }
  finishVisualLine(vl);
  out.push_back(std::move(vl));
}

void Markdown::parseInline(const std::string& text, std::vector<StyleSeg>& segs) const {
  size_t i = 0;
  const size_t n = text.size();
  size_t plainStart = 0;

  auto flushPlain = [&](size_t upTo) {
    if (upTo > plainStart) {
      segs.push_back({theme::body, theme::text, -1, text.substr(plainStart, upTo - plainStart)});
    }
    plainStart = upTo;
  };

  while (i < n) {
    char c = text[i];
    if (c == '`') {
      size_t j = text.find('`', i + 1);
      if (j != std::string::npos) {
        flushPlain(i);
        segs.push_back({theme::inlineCodeF, theme::codeFg, theme::inlineCode,
                        text.substr(i + 1, j - i - 1)});
        i = j + 1;
        plainStart = i;
        continue;
      }
    } else if (c == '*' && i + 1 < n && text[i + 1] == '*') {
      size_t j = text.find("**", i + 2);
      if (j != std::string::npos) {
        flushPlain(i);
        segs.push_back({theme::bold, theme::text, -1, text.substr(i + 2, j - i - 2)});
        i = j + 2;
        plainStart = i;
        continue;
      }
    } else if (c == '*' || c == '_') {
      size_t j = text.find(c, i + 1);
      if (j != std::string::npos) {
        flushPlain(i);
        segs.push_back({theme::italic, theme::text, -1, text.substr(i + 1, j - i - 1)});
        i = j + 1;
        plainStart = i;
        continue;
      }
    } else if (c == '[') {
      size_t close = text.find(']', i + 1);
      if (close != std::string::npos && close + 1 < n && text[close + 1] == '(') {
        size_t paren = text.find(')', close + 2);
        if (paren != std::string::npos) {
          flushPlain(i);
          segs.push_back({theme::body, theme::accent, -1, text.substr(i + 1, close - i - 1)});
          i = paren + 1;
          plainStart = i;
          continue;
        }
      }
    }
    ++i;
  }
  flushPlain(n);
}
