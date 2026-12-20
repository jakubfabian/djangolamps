// g++ -std=c++17 -Wall -fsanitize=address,undefined -Isrc test_host/test.cpp -o lamptest
// setarch -R ./lamptest     (-R: ASan clashes with address randomization on newer kernels)
#include <stdio.h>

#include <initializer_list>

#include "lamp.h"
#include "touch.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

// Runs the pad from t0 to t1 at a given reading; returns the last event seen.
static TouchPad::Event run(TouchPad& p, uint32_t raw, uint32_t& t, uint32_t ms) {
  TouchPad::Event last = TouchPad::NONE;
  for (uint32_t end = t + ms; t < end; t += 16) {
    auto e = p.update(raw, t);
    if (e != TouchPad::NONE) last = e;
  }
  return last;
}

int main() {
  static uint8_t f[FRAME_BYTES];
  LampState s;

  CHECK(applyCommand(s, "/rgb/255/0/10/255") && s.r == 255 && s.b == 10 && !s.cmapMode);
  CHECK(!applyCommand(s, "rgb/1/2/3") && !applyCommand(s, "rgb/1/2/x/4") && s.r == 255);
  CHECK(applyCommand(s, "cmap/hot/200/3/0") && s.cmapMode && s.nmaps == 3 && s.speed == 0);
  CHECK(applyCommand(s, "/cmap/viridis") && s.nmaps == 3);
  CHECK(!applyCommand(s, "cmap/nope") && !applyCommand(s, "") && !applyCommand(s, "/"));
  CHECK(applyCommand(s, "power/toggle") && !s.on);
  {
    LampState u;
    CHECK(applyCommand(u, "test/1") && u.test && !applyCommand(u, "test/2") && u.test);
    renderFrame(u, 0, f);
    auto led = [&](int n) { const uint8_t* p = f + 4 * n; return p[3] << 16 | p[2] << 8 | p[1]; };
    CHECK(led(1) == 0xFFFFFF && led(2) == 0 && led(10) == 0xFF0000 && led(50) == 0x00FF00);
    CHECK(led(100) == 0x0000FF && led(150) == 0x00FF00 && led(300) == 0x0000FF && led(299) == 0);
    CHECK(applyCommand(u, "power/1") && !u.test);
    applyCommand(u, "rgb/255/255/255/255");
    renderFrame(u, 0, f);
    CHECK(led(NUM_LEDS) == 0xFFFFFF && led(NUM_LEDS + 1) == 0 && f[4 * (NUM_LEDS + 1)] == 0xE0);
  }
  CHECK(applyCommand(s, "rgb/255/100/0/200") && applyCommand(s, "white/toggle/50") && s.white &&
        s.a == 50 && s.on && s.r == 255 && s.g == 100);
  renderFrame(s, 0, f);
  CHECK(f[5] == 255 && f[6] == 255 && f[7] == 255);
  CHECK(applyCommand(s, "white/toggle") && !s.white);
  CHECK(applyCommand(s, "white/1") && applyCommand(s, "rgb/1/2/3/4") && !s.white);
  CHECK(applyCommand(s, "cmap/hot") && applyCommand(s, "white/toggle") && s.white && !s.cmapMode);
  CHECK(!applyCommand(s, "white/2") && !applyCommand(s, "white/1/x") && s.white);

  // Wire format: one saturated channel, order is brightness, B, G, R.
  CHECK(FRAME_BYTES == 4 + 4 * MAX_LEDS + 4 * (MAX_LEDS / 64 + 1));
  applyCommand(s, "rgb/255/0/0/255");
  uint32_t ma = renderFrame(s, 0, f);
  CHECK(f[0] == 0 && f[4] == 0xFF && f[5] == 0 && f[6] == 0 && f[7] == 255);
  CHECK(f[FRAME_BYTES - 1] == 0xFF && ma == NUM_LEDS * (MA_PER_CHANNEL + IDLE_MA_PER_LED));

  // Full white must be limited, and stay white.
  applyCommand(s, "rgb/255/255/255/255");
  ma = renderFrame(s, 0, f);
  uint32_t real = 0;
  for (int i = 0; i < NUM_LEDS; i++) real += (f[5 + 4 * i] + f[6 + 4 * i] + f[7 + 4 * i]) * 20 / 255;
  CHECK(ma <= MAX_MA && real + NUM_LEDS <= MAX_MA && real > 10000 && f[5] == f[7]);

  applyCommand(s, "rgb/255/255/255/1");
  renderFrame(s, 0, f);
  CHECK(f[4] == 0xE1);
  applyCommand(s, "power/0");
  renderFrame(s, 0, f);
  CHECK(f[4] == 0xE0 && f[5] == 0);
  for (int m = 0; m < NUM_CMAPS; m++)  // no out-of-bounds (run with -fsanitize=address)
    for (int n : {1, 60}) {
      s.on = s.cmapMode = true, s.cmap = m, s.nmaps = n;
      CHECK(renderFrame(s, 511, f) <= MAX_MA);
    }

  const uint32_t idle = 30000, finger = 45000;
  uint32_t t = 1000;
  TouchPad p;
  CHECK(run(p, idle, t, 1000) == TouchPad::NONE);
  run(p, finger, t, 100);
  CHECK(run(p, idle, t, 500) == TouchPad::TAPS && p.taps == 1);
  run(p, finger, t, 100), run(p, idle, t, 100), run(p, finger, t, 100);
  CHECK(run(p, idle, t, 500) == TouchPad::TAPS && p.taps == 2);
  CHECK(run(p, finger, t, 1500) == TouchPad::HOLDING);
  CHECK(run(p, idle, t, 500) == TouchPad::HOLD_END);
  // Finger on the pad while booting: must recover and still detect taps.
  TouchPad q;
  run(q, finger, t, 1000), run(q, idle, t, 1000), run(q, finger, t, 100);
  CHECK(run(q, idle, t, 500) == TouchPad::TAPS && q.taps == 1);

  puts(failed ? "FAILED" : "all ok");
  return failed != 0;
}
