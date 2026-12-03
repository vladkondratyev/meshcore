#include "CardputerKeyboard.h"
#include <helpers/ui/UIScreen.h>

#define TCA_ADDR          0x34
#define REG_CFG           0x01
#define REG_INT_STAT      0x02
#define REG_KEY_LCK_EC    0x03
#define REG_KEY_EVENT_A   0x04
#define REG_GPIO_INT_EN_1 0x1A
#define REG_KP_GPIO_1     0x1D
#define REG_KP_GPIO_2     0x1E
#define REG_KP_GPIO_3     0x1F
#define REG_GPI_EM_1      0x20
#define REG_GPIO_DIR_1    0x23
#define CFG_KE_IEN        0x01
#define INT_ALL           0x1F

#define POLL_MS   30     // the INT line is checked on every loop, the FIFO at least this often
#define RETRY_MS  3000

// layout entries
enum : uint8_t {
  K_NONE = 0, K_BKSP = 8, K_TAB = 9, K_ESC = 27,
  K_FN = 0x80, K_SHIFT, K_CTRL, K_OPT, K_ALT,
  K_ENT = 0x90, K_UP, K_DOWN, K_LEFT, K_RIGHT,
};
#define MOD_FN    0x01
#define MOD_SHIFT 0x02
#define MOD_CTRL  0x04
#define MOD_OPT   0x08
#define MOD_ALT   0x10

struct KeyDef { uint8_t normal, shifted, fn; };

// 4 rows x 14 columns, as printed on the keys
static const KeyDef LAYOUT[4][14] = {
  {{'`', '~', K_ESC}, {'1', '!', 0}, {'2', '@', 0}, {'3', '#', 0}, {'4', '$', 0}, {'5', '%', 0},
   {'6', '^', 0}, {'7', '&', 0}, {'8', '*', 0}, {'9', '(', 0}, {'0', ')', 0}, {'-', '_', 0},
   {'=', '+', 0}, {K_BKSP, K_BKSP, K_BKSP}},
  {{K_TAB, K_TAB, 0}, {'q', 'Q', 0}, {'w', 'W', 0}, {'e', 'E', 0}, {'r', 'R', 0}, {'t', 'T', 0},
   {'y', 'Y', 0}, {'u', 'U', 0}, {'i', 'I', 0}, {'o', 'O', 0}, {'p', 'P', 0}, {'[', '{', 0},
   {']', '}', 0}, {'\\', '|', 0}},
  {{K_FN, K_FN, K_FN}, {K_SHIFT, K_SHIFT, 0}, {'a', 'A', 0}, {'s', 'S', 0}, {'d', 'D', 0},
   {'f', 'F', 0}, {'g', 'G', 0}, {'h', 'H', 0}, {'j', 'J', 0}, {'k', 'K', 0}, {'l', 'L', 0},
   {';', ':', K_UP}, {'\'', '"', 0}, {K_ENT, K_ENT, K_ENT}},
  {{K_CTRL, K_CTRL, 0}, {K_OPT, K_OPT, 0}, {K_ALT, K_ALT, 0}, {'z', 'Z', 0}, {'x', 'X', 0},
   {'c', 'C', 0}, {'v', 'V', 0}, {'b', 'B', 0}, {'n', 'N', 0}, {'m', 'M', 0}, {',', '<', K_LEFT},
   {'.', '>', K_DOWN}, {'/', '?', K_RIGHT}, {' ', ' ', 0}},
};

// TCA8418 key number (1..80, = row*10 + col + 1 of the chip) -> position on the keyboard
static bool toGrid(uint8_t key, int& row, int& col) {
  if (key < 1 || key > 80) return false;
  int n = key - 1;
  int r = n / 10, c = n % 10;
  if (r >= 7 || c >= 8) return false;
  col = r * 2 + (c > 3 ? 1 : 0);
  row = c % 4;
  return true;
}

static uint8_t modBit(uint8_t k) {
  switch (k) {
    case K_FN: return MOD_FN;
    case K_SHIFT: return MOD_SHIFT;
    case K_CTRL: return MOD_CTRL;
    case K_OPT: return MOD_OPT;
    case K_ALT: return MOD_ALT;
    default: return 0;
  }
}

bool CardputerKeyboard::rd(uint8_t reg, uint8_t& v) {
  Wire1.beginTransmission(TCA_ADDR);
  Wire1.write(reg);
  if (Wire1.endTransmission(false) != 0) return false;
  if (Wire1.requestFrom((uint8_t)TCA_ADDR, (uint8_t)1) != 1) return false;
  v = Wire1.read();
  return true;
}

bool CardputerKeyboard::wr(uint8_t reg, uint8_t v) {
  Wire1.beginTransmission(TCA_ADDR);
  Wire1.write(reg);
  Wire1.write(v);
  return Wire1.endTransmission() == 0;
}

bool CardputerKeyboard::begin() {
  pinMode(PIN_KB_INT, INPUT_PULLUP);
  _ok = false;
  _mods = 0;
  _q_len = _q_pos = 0;
  Wire1.beginTransmission(TCA_ADDR);
  if (Wire1.endTransmission() != 0) {
    Serial.println("Cardputer: TCA8418 keyboard does not answer");
    return false;
  }
  bool ok = true;
  for (uint8_t i = 0; i < 3; i++) {
    ok &= wr(REG_GPIO_DIR_1 + i, 0x00);
    ok &= wr(REG_GPI_EM_1 + i, 0xFF);
    ok &= wr(REG_GPIO_INT_EN_1 + i, 0x00);
  }
  ok &= wr(REG_KP_GPIO_1, 0x7F);   // rows 0..6
  ok &= wr(REG_KP_GPIO_2, 0xFF);   // columns 0..7
  ok &= wr(REG_KP_GPIO_3, 0x00);
  ok &= wr(REG_CFG, CFG_KE_IEN);

  uint8_t ev = 0;   // drop what was pressed during boot
  for (int i = 0; i < 16 && rd(REG_KEY_EVENT_A, ev) && ev; i++) { }
  wr(REG_INT_STAT, INT_ALL);
  _ok = ok;
  return ok;
}

bool CardputerKeyboard::fetch() {
  uint32_t now = millis();
  bool int_low = digitalRead(PIN_KB_INT) == LOW;
  if (!int_low && now - _last_poll < POLL_MS) return false;
  _last_poll = now;

  uint8_t count = 0;
  if (!rd(REG_KEY_LCK_EC, count)) return false;
  count &= 0x0F;
  _q_len = _q_pos = 0;
  for (uint8_t i = 0; i < count && i < sizeof(_queue); i++) {
    uint8_t ev = 0;
    if (!rd(REG_KEY_EVENT_A, ev) || ev == 0) break;
    _queue[_q_len++] = ev;
  }
  wr(REG_INT_STAT, INT_ALL);
  return _q_len > 0;
}

char CardputerKeyboard::decode(uint8_t ev) {
  bool pressed = ev & 0x80;
  int row, col;
  if (!toGrid(ev & 0x7F, row, col)) return 0;
  const KeyDef& d = LAYOUT[row][col];
  if (uint8_t m = modBit(d.normal)) {
    if (pressed) _mods |= m; else _mods &= ~m;
    return 0;
  }
  if (!pressed) return 0;

  uint8_t k;
  if ((_mods & MOD_FN) && d.fn) k = d.fn;
  else if (_mods & MOD_SHIFT) k = d.shifted;
  else k = d.normal;

  switch (k) {
    case K_NONE: return 0;
    case K_ENT: return KEY_ENTER;
    case K_UP: return (char)KEY_UP;
    case K_DOWN: return (char)KEY_DOWN;
    case K_LEFT: return (char)KEY_LEFT;
    case K_RIGHT: return (char)KEY_RIGHT;
    default: return (char)k;
  }
}

char CardputerKeyboard::poll() {
  if (!_ok) {
    uint32_t now = millis();
    if (now - _last_retry < RETRY_MS) return 0;
    _last_retry = now;
    if (!begin()) return 0;
  }
  for (;;) {
    while (_q_pos < _q_len) {
      char c = decode(_queue[_q_pos++]);
      if (c) return c;
    }
    if (!fetch()) return 0;
  }
}

bool CardputerKeyboard::fnHeld() const { return _mods & MOD_FN; }
