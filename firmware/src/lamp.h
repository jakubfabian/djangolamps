// Lamp state, command parsing and frame rendering. No Arduino dependencies,
// so it can be tested on a PC (see test_host/).
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cmaps.h"
#include "config.h"

struct LampState {
  bool on = true;
  bool cmapMode = false;
  bool white = false;  // rgb mode shows white; r, g, b are kept
  bool test = false;   // counting pattern; not saved, any other command ends it
  uint8_t r = 255, g = 200, b = 64, a = 128;
  uint8_t cmap = 0, nmaps = 1, speed = 1;
};

constexpr size_t FRAME_BYTES = 4 + 4 * MAX_LEDS + 4 * (MAX_LEDS / 64 + 1);
constexpr uint32_t CMAP_CYCLE = 512;  // 256 colours forward, then back

inline int findCmap(const char* name) {
  for (int i = 0; i < NUM_CMAPS; i++)
    if (!strcmp(name, CMAP_NAMES[i])) return i;
  return -1;
}

// Commands, shared by HTTP paths and WebSocket messages:
//   rgb/R/G/B/A    cmap/NAME[/ALPHA/NMAPS/SPEED]    power/0|1|toggle
//   white/0|1|toggle[/A]   (0: back to the rgb colour)
//   test/1|0   LED 1 white, every 10th red, 50th green, 100th blue
// The state is only changed if the whole command is valid.
inline bool applyCommand(LampState& s, const char* cmd) {
  char buf[96];
  if (*cmd == '/') cmd++;
  if (strlen(cmd) >= sizeof(buf)) return false;
  strcpy(buf, cmd);

  char* part[6];
  int n = 0;
  for (char* p = buf; p;) {
    char* slash = strchr(p, '/');
    if (slash) *slash = 0;
    if (*p) {
      if (n == 6) return false;
      part[n++] = p;
    }
    p = slash ? slash + 1 : nullptr;
  }
  if (n < 2) return false;

  auto number = [](const char* t, int lo, int hi, uint8_t& out) {
    size_t len = strlen(t);
    if (!len || len > 3 || strspn(t, "0123456789") != len) return false;
    int v = atoi(t);
    out = v < lo ? lo : v > hi ? hi : v;
    return true;
  };

  LampState t = s;
  t.test = false;
  if (!strcmp(part[0], "test")) {
    if (n != 2 || (strcmp(part[1], "0") && strcmp(part[1], "1"))) return false;
    t.test = part[1][0] == '1';
  } else if (!strcmp(part[0], "rgb")) {
    if (n != 5 || !number(part[1], 0, 255, t.r) || !number(part[2], 0, 255, t.g) ||
        !number(part[3], 0, 255, t.b) || !number(part[4], 0, 255, t.a))
      return false;
    t.cmapMode = t.white = false;
    t.on = true;
  } else if (!strcmp(part[0], "white")) {
    if (n != 2 && n != 3) return false;
    if (!strcmp(part[1], "toggle")) t.white = t.cmapMode || !t.white;
    else if (!strcmp(part[1], "1")) t.white = true;
    else if (!strcmp(part[1], "0")) t.white = false;
    else return false;
    if (n == 3 && !number(part[2], 0, 255, t.a)) return false;
    t.cmapMode = false;
    t.on = true;
  } else if (!strcmp(part[0], "cmap")) {
    int idx = findCmap(part[1]);
    if (idx < 0 || (n != 2 && n != 5)) return false;
    if (n == 5 && (!number(part[2], 0, 255, t.a) || !number(part[3], 1, 60, t.nmaps) ||
                   !number(part[4], 0, 20, t.speed)))
      return false;
    t.cmap = idx;
    t.cmapMode = true;
    t.on = true;
  } else if (!strcmp(part[0], "power") && n == 2) {
    if (!strcmp(part[1], "toggle")) t.on = !t.on;
    else if (!strcmp(part[1], "1")) t.on = true;
    else if (!strcmp(part[1], "0")) t.on = false;
    else return false;
  } else {
    return false;
  }
  s = t;
  return true;
}

inline uint8_t gammaCorrect(uint8_t v) {
  static uint8_t lut[256];
  static bool ready = false;
  if (!ready) {
    for (int i = 0; i < 256; i++) lut[i] = powf(i / 255.f, 2.8f) * 255 + .5f;
    ready = true;
  }
  return lut[v];
}

// Fills an APA102 frame and returns the estimated strip current in mA,
// after limiting it to MAX_MA.
inline uint32_t renderFrame(const LampState& s, uint32_t phase, uint8_t* out) {
  memset(out, 0, 4);
  memset(out + 4 + 4 * MAX_LEDS, 0xFF, FRAME_BYTES - 4 - 4 * MAX_LEDS);
  memset(out + 4 + 4 * NUM_LEDS, 0, 4 * (MAX_LEDS - NUM_LEDS));
  for (int i = NUM_LEDS; i < MAX_LEDS; i++) out[4 + 4 * i] = 0xE0;

  if (s.test) {
    for (int i = 0; i < MAX_LEDS; i++) {
      int n = i + 1;  // count from 1
      uint8_t* p = out + 4 + 4 * i;
      uint8_t r = n == 1 || n % 10 == 0, g = n == 1 || n % 50 == 0, b = n == 1 || n % 100 == 0;
      if (n % 50 == 0) r = 0;
      if (n % 100 == 0) g = 0;
      p[0] = 0xE0 | 8;
      p[1] = b * 255, p[2] = g * 255, p[3] = r * 255;
    }
    return MAX_LEDS * IDLE_MA_PER_LED + 100;
  }

  // APA102 has 5 bits of global brightness; never round a lit lamp down to off.
  uint8_t level = s.on ? s.a * 31 / 255 : 0;
  if (s.on && s.a && !level) level = 1;

  uint32_t sum = 0;
  for (int i = 0; i < NUM_LEDS; i++) {
    uint8_t r = s.r, g = s.g, b = s.b;
    if (s.cmapMode) {
      uint32_t k = (phase + (uint32_t)i * CMAP_CYCLE * s.nmaps / NUM_LEDS) % CMAP_CYCLE;
      const uint8_t* c = CMAP_DATA[s.cmap][k < 256 ? k : 511 - k];
      r = c[0], g = c[1], b = c[2];
    } else if (s.white) {
      r = g = b = 255;
    }
    uint8_t* p = out + 4 + 4 * i;
    p[0] = 0xE0 | level;
    p[1] = level ? gammaCorrect(b) : 0;
    p[2] = level ? gammaCorrect(g) : 0;
    p[3] = level ? gammaCorrect(r) : 0;
    sum += p[1] + p[2] + p[3];
  }

  const uint32_t idle = NUM_LEDS * IDLE_MA_PER_LED;
  const uint32_t budget = MAX_MA - idle;
  uint32_t ma = (uint64_t)sum * level * MA_PER_CHANNEL / (255 * 31);
  if (ma > budget) {
    for (int i = 0; i < NUM_LEDS; i++)
      for (int c = 1; c < 4; c++) {
        uint8_t& v = out[4 + 4 * i + c];
        v = v * budget / ma;
      }
    ma = budget;
  }
  return ma + idle;
}
