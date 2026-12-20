#pragma once
#include <stdint.h>

constexpr int PIN_DATA = 11;
constexpr int PIN_CLOCK = 12;
constexpr int PIN_TOUCH = 4;  // must be GPIO 1-14 on the S3

constexpr int NUM_LEDS = 242;
constexpr int MAX_LEDS = 300;  // data is sent this far; LEDs past NUM_LEDS stay dark
constexpr uint32_t SPI_HZ = 1000000;  // a frame is ~10 ms; must stay below FRAME_MS
constexpr uint32_t FRAME_MS = 16;

// Power budget for the strip. Mean Well RS-100-5 = 16 A; 242 LEDs at full white ~14.8 A.
constexpr uint32_t MAX_MA = 15000;
constexpr uint32_t MA_PER_CHANNEL = 20;  // one colour channel of one LED, full on
constexpr uint32_t IDLE_MA_PER_LED = 1;

// Touch: percent above the idle reading that counts as a touch.
constexpr uint32_t TOUCH_PERCENT = 15;
constexpr uint32_t HOLD_MS = 500;
constexpr uint32_t MULTITAP_MS = 300;
constexpr uint32_t DIM_FULL_MS = 3000;       // time for a full 0-100% dim sweep
constexpr uint32_t BLINK_MS = 100;           // dimming hit min/max: off, on, off, on
constexpr uint32_t TOUCH_STUCK_MS = 10000;   // recalibrate after this long

constexpr const char* HOSTNAME = "lamp";  // http://lamp.local
