#pragma once

// ---------------------------------------------------------------------------
// Markdown — basic markdown → styled visual lines for the transcript.
//
// The renderer is *line based and stateless*: streaming code feeds one logical
// line at a time (as newlines arrive). Fenced-code state is tracked by the
// caller (see App), which keeps preview rendering side-effect free.
// Supported: # headings, **bold**, *italic*, `inline code`, [text](url) links,
// ``` fenced code blocks. Everything else renders as plain text.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <M5GFX.h>
#include <algorithm>
#include <string>
#include <vector>
#include "theme.h"

// One styled span of text inside a visual line.
struct StyleRun {
  const lgfx::IFont* font;
  uint16_t fg;
  int16_t bg;        // -1 = transparent (line background shows through)
  std::string text;
  int16_t x;         // left offset within the visual line (px)
  size_t srcStart = 0;  // index of this run's first char in the source string
                       // (only wrapPlain fills this in; used to place a caret)
};

// One wrapped line ready for drawing.
struct VisualLine {
  std::vector<StyleRun> runs;
  int16_t height = 16;
  bool code = false;  // part of a fenced code block (shaded background)
};

// Full glyph-box height of a font (max ascent + descent over all glyphs),
// per M5GFX's own font metrics. The built-in 7b fonts are much taller than
// the old 16px assumption (body ~25px, 18pt headings ~36px), so lines must
// be sized from this or adjacent lines' glyphs collide.
inline int16_t fontPixelHeight(const lgfx::IFont* f) {
  lgfx::FontMetrics m{};
  f->getDefaultMetric(&m);
  return m.height;
}

// Size a visual line's box to its tallest run's glyph height + theme leading.
// Call on every completed line (run-less spacers keep the height they were
// given). The transcript draws text centered in the box, so the leading is
// split evenly above and below the glyphs.
inline void finishVisualLine(VisualLine& vl) {
  int16_t h = 0;
  for (const auto& r : vl.runs) {
    if (r.font) h = std::max(h, fontPixelHeight(r.font));
  }
  if (h > 0) vl.height = h + theme::lineGap;
}

// Word-wrap plain text into visual lines (user messages, labels, info lines).
void wrapPlain(M5GFX& lcd, int16_t rightEdge, const std::string& text,
               const lgfx::IFont* font, uint16_t fg,
               std::vector<VisualLine>& out, int16_t x0 = 8);

// A styled (unwrapped) segment produced by inline parsing.
struct StyleSeg {
  const lgfx::IFont* font;
  uint16_t fg;
  int16_t bg;
  std::string text;
};

class Markdown {
 public:
  void begin(M5GFX& lcd, int16_t rightEdge) {
    _lcd = &lcd;
    _right = rightEdge;
  }

  // True if the line opens/closes a fenced code block (``` after leading spaces).
  // Takes const char* so Arduino String arguments convert implicitly.
  bool isFenceLine(const char* text) const;

  // Render one logical line. `inCode` is the caller-tracked fence state;
  // fence lines themselves draw as a labeled bar.
  void renderLine(const char* text, bool inCode, std::vector<VisualLine>& out);

 private:
  void textLine(const std::string& text, std::vector<VisualLine>& out);
  void fenceBar(const std::string& text, std::vector<VisualLine>& out);
  void parseInline(const std::string& text, std::vector<StyleSeg>& segs) const;

  M5GFX* _lcd = nullptr;
  int16_t _right = 0;
};
