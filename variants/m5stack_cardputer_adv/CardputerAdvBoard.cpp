#include "CardputerAdvBoard.h"

// PI4IOE5V6408 on the Cap LoRa-1262: its P0 powers the antenna switch of the radio.
#define PI4IO_ADDR        0x43
#define PI4IO_REG_IO_DIR  0x03
#define PI4IO_REG_OUT_SET 0x05
#define PI4IO_REG_OUT_HIZ 0x07

static bool pi4ioWrite(uint8_t reg, uint8_t val) {
  Wire1.beginTransmission(PI4IO_ADDR);
  Wire1.write(reg);
  Wire1.write(val);
  return Wire1.endTransmission() == 0;
}

bool CardputerAdvBoard::enableCapRfSwitch() {
  Wire1.beginTransmission(PI4IO_ADDR);
  if (Wire1.endTransmission() != 0) return false;   // no Cap, or the Cap LoRa868 without an expander
  bool ok = pi4ioWrite(PI4IO_REG_IO_DIR, 0x01);       // P0 output
  ok = ok && pi4ioWrite(PI4IO_REG_OUT_HIZ, 0x00);
  ok = ok && pi4ioWrite(PI4IO_REG_OUT_SET, 0x01);     // P0 high
  delay(5);
  return ok;
}

void CardputerAdvBoard::begin() {
  // the SD card shares the radio SPI bus: keep it deselected
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);

  ESP32Board::begin();

  Wire1.begin(PIN_INT_SDA, PIN_INT_SCL, 400000);
  _cap_found = enableCapRfSwitch();
  if (!_cap_found) {
    Serial.println("Cardputer: PI4IOE of the Cap LoRa-1262 not found (no Cap, or Cap LoRa868)");
  }

  esp_reset_reason_t reason = esp_reset_reason();
  if (reason == ESP_RST_DEEPSLEEP) {
    long wakeup_source = esp_sleep_get_ext1_wakeup_status();
    if (wakeup_source & (1 << P_LORA_DIO_1)) {
      startup_reason = BD_STARTUP_RX_PACKET;
    }
    rtc_gpio_hold_dis((gpio_num_t)P_LORA_NSS);
    rtc_gpio_deinit((gpio_num_t)P_LORA_DIO_1);
  }
}

uint16_t CardputerAdvBoard::getBattMilliVolts() {
  // 100k + 100k divider on GPIO10
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_VBAT_READ);
  return (uint16_t)(mv / 8 * 2);
}
