#pragma once

// ---------------------------------------------------------------------------
// KeyboardInput — Tab5 Keyboard (SKU A164) in Character mode.
//
// The keyboard plugs into the Tab5 Ext.Port1 connector and talks I2C:
//   SDA = G0, SCL = G1, INT = G50 (defaults from the M5Tab5 BSP).
// In Character mode the keyboard firmware applies Sym/Aa shifting and reports
// ready-to-type strings (up to 9 bytes per event), so text input is trivial.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include "config.h"  // defines USING_UNIT_TAB5_KEYBOARD (must precede the unit header)
#include <M5UnitUnified.h>
#include <M5UnitUnifiedKEYBOARD.h>

constexpr int8_t KB_SDA = 0;
constexpr int8_t KB_SCL = 1;
constexpr int8_t KB_IRQ = 50;

class KeyboardInput {
 public:
  struct CharEvent {
    String chars;   // copied out of the unit's event queue (safe after discard)
    bool ctrl = false;
    bool alt = false;
  };

  bool begin();      // configure Character mode + I2C bus, start event drain
  void update();     // call once per loop()
  bool available() const { return !_kb.empty(); }
  CharEvent oldest();  // consume one pending character event
  bool connected() const { return _ok; }

  // Left status LED (custom RGB mode). Throttle on the caller side.
  void setLed(uint8_t r, uint8_t g, uint8_t b);

 private:
  m5::unit::UnitUnified _units;
  m5::unit::UnitTab5Keyboard _kb;
  bool _ok = false;
  bool _ledCustom = false;
};
