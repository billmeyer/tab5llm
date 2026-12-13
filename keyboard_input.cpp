#include "keyboard_input.h"
#include <M5Unified.h>
#include <Wire.h>

bool KeyboardInput::begin() {
  auto cfg = _kb.config();
  cfg.mode    = m5::unit::tab5_keyboard::Mode::Character;
  cfg.irq_pin = KB_IRQ;
  _kb.config(cfg);

  // M5.begin() already owns the default I2C bus (internal sensors/touch).
  // The keyboard lives on its own bus: re-point Wire, then hand it to the unit.
  Wire.end();
  Wire.begin(KB_SDA, KB_SCL, _kb.component_config().clock);
  if (!_units.add(_kb, Wire) || !_units.begin()) {
    return false;
  }

  // Take over the left LED for app status feedback (right LED keeps mode color).
  _ledCustom = _kb.writeRgbMode(m5::unit::tab5_keyboard::RgbMode::Custom);
  if (_ledCustom) {
    _kb.writeBrightness(60);
    _kb.writeRgb(0, 40, 80, 200);  // idle: dim blue
  }

  M5_LOGI("Tab5 keyboard ready (fw %u)", _kb.firmwareVersion());
  _ok = true;
  return true;
}

void KeyboardInput::update() { _units.update(); }

KeyboardInput::CharEvent KeyboardInput::oldest() {
  auto evt = _kb.oldest();
  CharEvent out;
  if (evt.type == m5::unit::tab5_keyboard::EventType::Character) {
    out.chars = evt.chr.chars;  // copy before discard invalidates the slot
    out.ctrl  = evt.isCtrl();
    out.alt   = evt.isAlt();
  }
  _kb.discard();
  return out;
}

void KeyboardInput::setLed(uint8_t r, uint8_t g, uint8_t b) {
  if (!_ledCustom) return;
  _kb.writeRgb(0, r, g, b);
}
