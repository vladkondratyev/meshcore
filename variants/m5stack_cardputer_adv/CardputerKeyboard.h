#pragma once

// TCA8418 keyboard of the Cardputer ADV (internal I2C on Wire1, INT on GPIO11).
// poll() returns 0 when nothing was pressed, otherwise an ASCII character or one of the
// KEY_* codes of UIScreen.h (arrows with Fn, Enter, Esc) plus 8 = Backspace, 9 = Tab.

#include <Arduino.h>
#include <Wire.h>

class CardputerKeyboard {
  bool _ok = false;
  uint8_t _mods = 0;
  uint32_t _last_poll = 0;
  uint32_t _last_retry = 0;
  uint8_t _queue[10];
  uint8_t _q_len = 0, _q_pos = 0;

  bool rd(uint8_t reg, uint8_t& v);
  bool wr(uint8_t reg, uint8_t v);
  bool fetch();
  char decode(uint8_t ev);

public:
  bool begin();
  char poll();
  bool isOk() const { return _ok; }
  bool fnHeld() const;
};
