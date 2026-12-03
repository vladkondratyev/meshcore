#pragma once

// M5Stack Cardputer ADV (ESP32-S3FN8) with the Cap LoRa-1262 (SX1262 + GPS).
// Internal I2C (SDA 8 / SCL 9) goes to Wire1: TCA8418 keyboard, ES8311 codec, BMI270 and the
// PI4IOE5V6408 expander of the Cap. Wire stays on the Grove port (PIN_BOARD_SDA / PIN_BOARD_SCL).

#include <Arduino.h>
#include <Wire.h>
#include <helpers/ESP32Board.h>

class CardputerAdvBoard : public ESP32Board {
  bool _cap_found = false;
  bool enableCapRfSwitch();

public:
  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override { return "M5Stack Cardputer ADV"; }
  bool capFound() const { return _cap_found; }
};
