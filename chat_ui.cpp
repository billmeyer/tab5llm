#include "chat_ui.h"
#include <algorithm>
#include "config.h"   // MAX_INPUT_CHARS
#include "markdown.h"  // wrapPlain

void ChatUi::begin(M5GFX& lcd) {
  _lcd = &lcd;
  const int16_t W = lcd.width();
  const int16_t H = lcd.height();
  _header = Rect{0, 0, W, 44};
  _input  = Rect{0, (int16_t)(H - 78), W, 78};
  _view   = Rect{12, 56, (int16_t)(W - 24), (int16_t)(H - 56 - 78 - 12)};
}

void ChatUi::drawSplash(const String& line1, const String& line2) {
  auto& lcd = *_lcd;
  lcd.startWrite();
  lcd.fillScreen(theme::bg);
  lcd.setTextDatum(middle_center);
  lcd.setFont(theme::heading);
  lcd.setTextColor(theme::accent);
  lcd.drawString(line1.c_str(), lcd.width() / 2, lcd.height() / 2 - 30);
  lcd.setFont(theme::body);
  lcd.setTextColor(theme::muted);
  lcd.drawString(line2.c_str(), lcd.width() / 2, lcd.height() / 2 + 14);
  lcd.endWrite();
}

void ChatUi::drawHeader(const String& model, bool wifiUp, int8_t rssi, int historyMsgs,
                        bool streaming) {
  auto& lcd = *_lcd;
  const Rect& r = _header;
  lcd.fillRect(r.x, r.y, r.w, r.h, theme::bg);
  lcd.drawLine(r.x, r.y + r.h - 1, r.x + r.w, r.y + r.h - 1, theme::border);

  lcd.setTextDatum(middle_left);
  lcd.setFont(theme::bold);
  lcd.setTextColor(theme::accent);
  lcd.drawString("Tab5 LLM", 12, r.y + r.h / 2);
  int x = 12 + lcd.textWidth("Tab5 LLM", theme::bold) + 10;

  lcd.setFont(theme::body);
  lcd.setTextColor(theme::muted);
  String sub = "· " + model;
  lcd.drawString(sub.c_str(), x, r.y + r.h / 2);
  x += lcd.textWidth(sub.c_str(), theme::body) + 16;

  if (streaming) {
    lcd.fillCircle(x + 4, r.y + r.h / 2, 4, theme::assistant);
    x += 14;
    String s = "streaming";
    lcd.setTextColor(theme::assistant);
    lcd.drawString(s.c_str(), x, r.y + r.h / 2);
    x += lcd.textWidth(s.c_str(), theme::body) + 16;
  }

  String msgs = "msgs " + String(historyMsgs);
  lcd.setTextColor(theme::muted);
  lcd.drawString(msgs.c_str(), x, r.y + r.h / 2);

  // WiFi bars (right edge)
  int bars = wifiUp ? (rssi > -55 ? 4 : rssi > -70 ? 3 : rssi > -85 ? 2 : 1) : 0;
  int bx = r.x + r.w - 44;
  for (int i = 0; i < 4; ++i) {
    int bh = 6 + i * 4;
    uint16_t c = (i < bars) ? theme::assistant : theme::border;
    lcd.fillRect(bx + i * 9, r.y + r.h - 8 - bh, 6, bh, c);
  }
}

void ChatUi::drawInput(const String& text, size_t caret, bool cursorOn, bool enabled,
                       bool streaming) {
  auto& lcd = *_lcd;
  const Rect& r = _input;
  lcd.fillRect(r.x, r.y, r.w, r.h, theme::panel);
  lcd.drawLine(r.x, r.y, r.x + r.w, r.y, theme::border);

  // Prompt glyph
  lcd.setTextDatum(top_left);
  lcd.setFont(theme::inlineCodeF);
  lcd.setTextColor(enabled ? theme::accent : theme::muted);
  lcd.drawString(">", r.x + 10, r.y + 8);

  // Text: show up to two wrapped lines (terminal-style), following the caret.
  const int16_t x0 = r.x + 26;
  const int16_t rightEdge = r.x + r.w - 12;
  std::vector<VisualLine> lines;
  wrapPlain(lcd, rightEdge, text.c_str(), theme::inlineCodeF,
            enabled ? theme::text : theme::muted, lines, x0);

  // Locate the caret: the run containing char `caret`, or past the last char.
  const size_t len = text.length();
  int16_t cursorX = x0;
  size_t caretLine = lines.empty() ? 0 : lines.size() - 1;
  if (len > 0) {
    bool found = false;
    for (size_t i = 0; i < lines.size() && !found; ++i) {
      for (const auto& run : lines[i].runs) {
        const size_t rs = run.srcStart, rl = run.text.length();
        if (caret < len && rs <= caret && caret < rs + rl) {
          caretLine = i;
          std::string pre = run.text.substr(0, caret - rs);
          cursorX = run.x + std::max<int>(0, (int)lcd.textWidth(pre.c_str(), run.font));
          found = true;
          break;
        }
      }
    }
    if (!found && caret >= len) {  // after the last character: end of final run
      for (size_t i = lines.size(); i-- > 0;) {
        if (lines[i].runs.empty()) continue;
        const StyleRun& run = lines[i].runs.back();
        caretLine = i;
        cursorX = run.x + std::max<int>(0, (int)lcd.textWidth(run.text.c_str(), run.font));
        break;
      }
    }
  }

  // Window: bottom two lines, unless the caret sits above them.
  size_t start = lines.size() > 2 ? std::min(caretLine, lines.size() - 2) : 0;
  int16_t y = r.y + 8;
  int16_t caretY = r.y + 8;
  for (size_t i = start; i < lines.size(); ++i) {
    if (i == caretLine) caretY = y;
    const VisualLine& vl = lines[i];
    for (const auto& run : vl.runs) {
      lcd.setFont(run.font);
      lcd.setTextColor(run.fg);
      lcd.drawString(run.text.c_str(), run.x, y);  // run.x is absolute
    }
    y += 20;
  }

  if (cursorOn && enabled) {
    lcd.fillRect(cursorX + 1, caretY, 9, 18, theme::cursor);
  }

  // Hint strip
  const int16_t hy = r.y + 56;
  lcd.setFont(theme::body);
  lcd.setTextDatum(top_left);
  String hint = streaming ? "[Ctrl+C] stop stream" : "[Enter] send   [arrows / Bksp / Del] edit";
  lcd.setTextColor(theme::muted);
  lcd.drawString(hint.c_str(), r.x + 12, hy);
  String cnt = String(text.length()) + "/" + String(MAX_INPUT_CHARS);
  int cw = lcd.textWidth(cnt.c_str(), theme::body);
  lcd.drawString(cnt.c_str(), r.x + r.w - 12 - cw, hy);
}

void ChatUi::drawEntryScreen(const String& title, const String& description, const String& label,
                             const String& value, size_t caret, bool masked, bool cursorOn,
                             const String& hint, const String& status, bool statusError) {
  auto& lcd = *_lcd;
  lcd.startWrite();
  lcd.fillScreen(theme::bg);

  const int16_t pw = 800;
  const int16_t ph = 430;
  const int16_t px = (lcd.width() - pw) / 2;
  const int16_t py = (lcd.height() - ph) / 2;

  lcd.fillRect(px, py, pw, ph, theme::panel);
  lcd.drawRect(px, py, pw, ph, theme::border);

  // Title
  lcd.setTextDatum(top_left);
  lcd.setFont(theme::heading);
  lcd.setTextColor(theme::accent);
  lcd.drawString(title.c_str(), px + 24, py + 18);

  // Description (up to two lines)
  std::vector<VisualLine> desc;
  wrapPlain(lcd, px + pw - 24, description.c_str(), theme::body, theme::muted, desc, px + 24);
  int16_t dy = py + 58;
  for (size_t i = 0; i < desc.size() && i < 2; ++i) {
    for (const auto& run : desc[i].runs) {
      lcd.setFont(run.font);
      lcd.setTextColor(run.fg);
      lcd.drawString(run.text.c_str(), run.x, dy);  // run.x is absolute
    }
    dy += 18;
  }

  // Field label
  lcd.setFont(theme::body);
  lcd.setTextColor(theme::muted);
  String up = label;
  up.toUpperCase();
  lcd.drawString(up.c_str(), px + 24, py + 150);

  // Entry box
  const int16_t bx = px + 24;
  const int16_t by = py + 178;
  const int16_t bw = pw - 48;
  const int16_t bh = 64;
  lcd.fillRect(bx, by, bw, bh, theme::bg);
  lcd.drawRect(bx, by, bw, bh, theme::accent);

  String shown;
  if (masked) {
    shown.reserve(value.length());
    for (size_t i = 0; i < value.length(); ++i) shown += '*';
  } else {
    shown = value;
  }
  static const lgfx::IFont* entryFont = &fonts::FreeMono18pt7b;
  // Keep the value inside the box: truncate by measured width.
  int16_t tx = bx + 12;
  lcd.setFont(entryFont);
  lcd.setTextColor(theme::text);
  String drawn;
  for (size_t i = 0; i < shown.length(); ++i) {
    String test = drawn + shown[i];
    if (lcd.textWidth(test.c_str(), entryFont) > bw - 40) break;
    drawn = test;
  }
  lcd.drawString(drawn.c_str(), tx, by + bh / 2);
  // Caret clamped to the visible (width-truncated) prefix; font is monospace.
  const size_t c = std::min(caret, drawn.length());
  int16_t valW = lcd.textWidth(drawn.substring(0, c).c_str(), entryFont);
  if (cursorOn) {
    lcd.fillRect(tx + valW + 3, by + 14, 10, bh - 28, theme::cursor);
  }

  // Status line
  if (status.length()) {
    lcd.setFont(theme::body);
    lcd.setTextColor(statusError ? theme::error : theme::muted);
    lcd.drawString(status.c_str(), px + 24, py + 268);
  }

  // Hint
  lcd.setFont(theme::body);
  lcd.setTextColor(theme::muted);
  lcd.drawString(hint.c_str(), px + 24, py + ph - 34);

  lcd.endWrite();
}
