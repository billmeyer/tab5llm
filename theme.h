#pragma once

// ---------------------------------------------------------------------------
// Tab5 LLM Chat — color palette + font selection (dark theme)
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <M5GFX.h>

namespace theme {

inline constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Colors (GitHub-dark inspired)
inline constexpr uint16_t bg         = rgb565(13, 17, 23);
inline constexpr uint16_t panel      = rgb565(22, 27, 34);
inline constexpr uint16_t border     = rgb565(48, 54, 61);
inline constexpr uint16_t text       = rgb565(209, 213, 216);
inline constexpr uint16_t muted      = rgb565(139, 148, 158);
inline constexpr uint16_t accent     = rgb565(88, 166, 255);   // user label / links
inline constexpr uint16_t assistant  = rgb565(63, 185, 80);    // assistant label
inline constexpr uint16_t error      = rgb565(248, 81, 73);
inline constexpr uint16_t warn       = rgb565(210, 153, 34);
inline constexpr uint16_t codeBg     = rgb565(24, 29, 36);
inline constexpr uint16_t codeFg     = rgb565(226, 223, 200);
inline constexpr uint16_t inlineCode = rgb565(48, 54, 61);     // inline-code background
inline constexpr uint16_t cursor     = rgb565(0, 229, 255);

// Fonts (built-in Adafruit GLCD set shipped with M5GFX 0.3.x).
// lgfx::IFont is the common base of every font object; setFont()/textWidth()
// take a const IFont*.
inline const lgfx::IFont* body        = &fonts::FreeSans12pt7b;
inline const lgfx::IFont* bold        = &fonts::FreeSansBold12pt7b;
inline const lgfx::IFont* italic      = &fonts::FreeSansOblique12pt7b;
inline const lgfx::IFont* heading     = &fonts::FreeSansBold18pt7b;
inline const lgfx::IFont* code        = &fonts::FreeMono9pt7b;
inline const lgfx::IFont* inlineCodeF = &fonts::FreeMono12pt7b;

// Leading: extra clear space added on top of each line's glyph box so
// consecutive transcript lines never touch. Line height = tallest run's font
// height + lineGap (see finishVisualLine in markdown.h). Tune here.
inline constexpr int16_t lineGap = 6;

}  // namespace theme
