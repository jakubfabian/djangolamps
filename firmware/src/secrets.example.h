// Copy to secrets.h (gitignored) and fill in.
#pragma once
#define WIFI_SSID "your-wifi"
#define WIFI_PASS "your-password"
// If the wifi above is unreachable at boot, the lamp opens its own network
// "lamp" with this password (min. 8 characters). UI: http://192.168.4.1
#define AP_PASS "change-me-please"
// Needed to update the firmware over wifi (min. 8 characters).
#define OTA_PASS "change-me-too"
