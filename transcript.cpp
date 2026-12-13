#include "transcript.h"
#include <algorithm>

void Transcript::append(std::vector<VisualLine>&& lines) {
  for (auto& l : lines) {
    _lines.push_back(std::move(l));
    _totalH += std::max<int>(8, _lines.back().height);
  }
  // Bound memory: drop the oldest rendered lines if we exceed the cap.
  if (_lines.size() > MAX_TRANSCRIPT_LINES) {
    size_t drop = _lines.size() - MAX_TRANSCRIPT_LINES;
    int h = 0;
    for (size_t i = 0; i < drop; ++i) h += std::max<int>(8, _lines[i].height);
    _lines.erase(_lines.begin(), _lines.begin() + drop);
    _totalH -= h;
    _scrollY = std::max(0, _scrollY - h);
  }
}

void Transcript::nudgeScroll(int dy) {
  int maxY = std::max(0, _totalH - _h);
  _scrollY = std::min(std::max(0, _scrollY + dy), maxY);
  _follow = (_scrollY >= maxY);
}

void Transcript::drawAll(const std::vector<VisualLine>* preview) {
  int prevH = 0;
  if (preview) {
    for (const auto& l : *preview) prevH += std::max<int>(8, l.height);
  }
  int total = _totalH + prevH;

  if (_follow) _scrollY = total - _h;
  _scrollY = std::min(std::max(0, _scrollY), std::max(0, total - _h));

  _lcd->startWrite();
  _lcd->fillRect(_x, _y, _w, _h, theme::bg);

  // int (not int16_t): total content height can exceed ±32k px in long chats.
  int y = _y - _scrollY;
  auto drawVl = [&](const VisualLine& vl) {
    if (y + vl.height > _y && y < _y + _h) {
      if (vl.code) {
        _lcd->fillRect(_x, y, _w, vl.height, theme::codeBg);
      }
      for (const auto& run : vl.runs) {
        if (run.bg >= 0) {
          int rw = _lcd->textWidth(run.text.c_str(), run.font);
          _lcd->fillRect(_x + run.x, y, rw, vl.height, run.bg);
        }
        _lcd->setTextDatum(middle_left);
        _lcd->setFont(run.font);
        _lcd->setTextColor(run.fg);
        _lcd->drawString(run.text.c_str(), _x + run.x, y + vl.height / 2);
      }
    }
    y += vl.height;
  };

  for (const auto& vl : _lines) drawVl(vl);
  if (preview) {
    for (const auto& vl : *preview) drawVl(vl);
  }
  _lcd->endWrite();
}
