# Lamp firmware (ESP32-S3 mini)

Replaces the Django/Celery/Postgres stack: drives the 242-LED APA102 strip,
serves the web UI and reads one capacitive touch pad.

## Wiring

| From | To |
|---|---|
| GPIO 11 | strip DI (data), via 74AHCT125 level shifter |
| GPIO 12 | strip CI (clock), via 74AHCT125 level shifter |
| GPIO 4 | touch pad (short wire, away from the clock line) |
| RS-100-5 +V | strip 5 V, board 5V pin |
| RS-100-5 -V | strip GND, board GND |

- Do not connect USB and the external 5 V at the same time unless you know the
  board isolates them. Flash over USB with the 5 V wire off.
- Feed 5 V into the strip at both ends and ideally the middle, with a fuse in
  each feed sized for its wire.
- The RS-100-5 has open mains terminals: earth it and put it in an enclosure.
- `MAX_MA` in `src/config.h` caps the estimated strip current at 12 A (the supply
  is rated 16 A). It is an estimate, not a replacement for fuses.

## Build

    cp src/secrets.example.h src/secrets.h   # then edit
    pio run -e s3mini -t upload               # first time, over USB
    pio device monitor
    pio run -e ota -t upload                  # later, over wifi
    pio run -e ota -t upload --upload-port 192.168.178.81   # if lamp.local fails

Then open http://lamp.local. There is no login: anyone on the network can
control the lamp.

## Touch

| Gesture | Action |
|---|---|
| tap | on/off |
| hold | dim; direction alternates; blinks twice at min/max |
| double tap | colormap mode, then next colormap |
| triple tap | back to plain colour |

Tune `TOUCH_PERCENT` in `src/config.h` if it misses or imagines touches.

## HTTP

`/rgb/R/G/B/A`, `/cmap/NAME`, `/cmap/NAME/ALPHA/REPEATS/SPEED`,
`/rgb/get_lamp_colors` (as in the Django app), `/power/0|1|toggle`, `/api/state`.

`tools/gen_cmaps.py` regenerates `src/cmaps.h`; `test_host/test.cpp` tests the
logic on a PC.
