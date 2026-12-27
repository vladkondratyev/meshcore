#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <string>

#define ENABLE_WIFI_INTERFACE 1   // the WiFi settings are part of the test
#include "../../src/helpers/CompanionNodePrefs.h"

// CommonRadioPrefs.cpp needs a board's target.h; these two are not under test
bool CommonRadioPrefs::getByKey(const char*, char*, size_t) { return false; }
bool CommonRadioPrefs::setByKey(const char*, const char*) { return false; }

class ReplayStream : public Stream {
  const char* _text;
  int _pos = 0;
  int _len;

public:
  explicit ReplayStream(const char* text) : _text(text), _len(strlen(text)) { }

  int available() override { return _len - _pos; }
  int read() override { return _pos < _len ? _text[_pos++] : -1; }
  int peek() override { return _pos < _len ? _text[_pos] : -1; }
};

class CaptureStream : public Stream {
  std::string _text;

  size_t emit(long long value) {
    char text[24];
    int length = snprintf(text, sizeof(text), "%lld", value);
    return write(reinterpret_cast<const uint8_t*>(text), length);
  }

public:
  size_t write(uint8_t value) override {
    _text.push_back(static_cast<char>(value));
    return 1;
  }

  size_t write(const uint8_t* buffer, size_t size) override {
    _text.append(reinterpret_cast<const char*>(buffer), size);
    return size;
  }

  size_t print(unsigned char value, int = DEC) override { return emit(value); }
  size_t print(int value, int = DEC) override { return emit(value); }
  size_t print(unsigned int value, int = DEC) override { return emit(value); }
  size_t print(long value, int = DEC) override { return emit(value); }
  size_t print(unsigned long value, int = DEC) override { return emit(value); }
  size_t print(long long value, int = DEC) override { return emit(value); }
  size_t print(unsigned long long value, int = DEC) override { return emit(value); }

  const std::string& text() const { return _text; }
};

#if 0
// Re-enable test once we can SET fem_ values in companion
TEST(CompanionNodePrefs, RxGainSettingsRoundTripIndependently) {
  NodePrefs saved;
  saved.rx_boosted_gain = 0;
  saved.radio_fem_rxgain = 1;
  saved.radio_fem_txgain = 0;

  CaptureStream output;
  ASSERT_TRUE(saved.saveSerial(output));
  EXPECT_NE(std::string::npos, output.text().find("rxgain:0"));
  EXPECT_NE(std::string::npos, output.text().find("fem_rxgain:1"));
  EXPECT_NE(std::string::npos, output.text().find("fem_txgain:0"));

  ReplayStream input("{radio:{rxgain:1,fem_rxgain:0,fem_txgain:1}}");
  NodePrefs loaded;
  loaded.rx_boosted_gain = 0;
  loaded.radio_fem_rxgain = 1;
  loaded.radio_fem_txgain = 0;

  ASSERT_TRUE(loaded.loadSerial(input));
  EXPECT_EQ(1, loaded.rx_boosted_gain);
  EXPECT_EQ(0, loaded.radio_fem_rxgain);
  EXPECT_EQ(1, loaded.radio_fem_txgain);
}
#endif

// Settings added by this fork: big clock and the beacon distance trigger,
// with a beacon interval of 0 (distance only), survive a save and a load.
TEST(CompanionNodePrefs, BigClockAndBeaconMoveRoundTrip) {
  NodePrefs saved;
  saved.charge_clock = 1;
  saved.beacon_move = 3;          // 200 m
  saved.beacon_group_mins = 0;    // time off, distance only
  saved.beacon_chat_mins = 15;

  CaptureStream output;
  ASSERT_TRUE(saved.saveSerial(output));
  EXPECT_NE(std::string::npos, output.text().find("chclk:1"));
  EXPECT_NE(std::string::npos, output.text().find("bcn_mv:3"));

  ReplayStream input(output.text().c_str());
  NodePrefs loaded;
  ASSERT_EQ(0, loaded.charge_clock);   // defaults before the load
  ASSERT_EQ(0, loaded.beacon_move);
  ASSERT_TRUE(loaded.loadSerial(input));
  EXPECT_EQ(1, loaded.charge_clock);
  EXPECT_EQ(3, loaded.beacon_move);
  EXPECT_EQ(0, loaded.beacon_group_mins);
  EXPECT_EQ(15, loaded.beacon_chat_mins);
}

// sport stopwatch (milliseconds next to the seconds) survives a save and a load
TEST(CompanionNodePrefs, SportStopwatchRoundTrip) {
  NodePrefs saved;
  saved.sw_sport = 1;
  CaptureStream output;
  ASSERT_TRUE(saved.saveSerial(output));
  EXPECT_NE(std::string::npos, output.text().find("swsp:1"));
  ReplayStream input(output.text().c_str());
  NodePrefs loaded;
  ASSERT_EQ(0, loaded.sw_sport);
  ASSERT_TRUE(loaded.loadSerial(input));
  EXPECT_EQ(1, loaded.sw_sport);
}

// Fork releases up to 0.1.21 kept the time zone in minutes ("tz") and the
// network as "wf_ssid" / "wf_pwd": an update must not lose them.
TEST(CompanionNodePrefs, OldForkSettingsMoveOver) {
  ReplayStream input("{comp:{tz:330,wf_ssid:\"home\",wf_pwd:\"secret12\"}}");
  NodePrefs p;
  ASSERT_TRUE(p.loadSerial(input));
  EXPECT_TRUE(p.migrateForkPrefs());
  EXPECT_EQ(330, p.tzMins());
  EXPECT_FLOAT_EQ(5.5f, p.tz_offset);
  EXPECT_STREQ("home", p.wifi_ssid);
  EXPECT_STREQ("secret12", p.wifi_pwd);
  EXPECT_FALSE(p.migrateForkPrefs());   // once only
}

TEST(CompanionNodePrefs, OldForkSettingsDoNotReplaceNewOnes) {
  NodePrefs p;
  p.setTzMins(180);
  strcpy(p.wifi_ssid, "new");
  p.old_tz_mins = 60;
  strcpy(p.old_wifi_ssid, "old");
  EXPECT_TRUE(p.migrateForkPrefs());
  EXPECT_EQ(180, p.tzMins());
  EXPECT_STREQ("new", p.wifi_ssid);
}

TEST(CompanionNodePrefs, TimeZoneMinutesSurviveTheFloat) {
  NodePrefs p;
  for (int m = -14 * 60; m <= 14 * 60; m++) {
    p.setTzMins(m);
    ASSERT_EQ(m, p.tzMins());
  }
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
