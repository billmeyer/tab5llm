#pragma once

// ---------------------------------------------------------------------------
// Transcript — stores rendered visual lines and draws the visible window.
// Content only ever appends at the bottom; scrolling is a pixel offset with an
// optional "follow bottom" (auto-scroll) mode driven by touch drags.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <M5GFX.h>
#include <vector>
#include "config.h"
#include "markdown.h"
#include "theme.h"

class Transcript {
 public:
  void begin(M5GFX& lcd, int16_t x, int16_t y, int16_t w, int16_t h) {
    _lcd = &lcd;
    _x = x;
    _y = y;
    _w = w;
    _h = h;
  }

  void clear() {
    _lines.clear();
    _totalH = 0;
    _scrollY = 0;
    _follow = true;
  }

  void append(std::vector<VisualLine>&& lines);

  // Draw the visible window. `preview` (optional) renders uncommitted lines —
  // the in-flight streaming line — right after the committed content.
  void drawAll(const std::vector<VisualLine>* preview = nullptr);

  int totalHeight() const { return _totalH; }
  int scrollY() const { return _scrollY; }
  bool follow() const { return _follow; }
  void setFollow(bool f) { _follow = f; }
  // Relative scroll (dy > 0 = content moves down = scroll up). Clamped.
  void nudgeScroll(int dy);

 private:
  M5GFX* _lcd = nullptr;
  int16_t _x = 0, _y = 0, _w = 0, _h = 0;
  std::vector<VisualLine> _lines;
  int _totalH = 0;
  int _scrollY = 0;
  bool _follow = true;
};
