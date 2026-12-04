// ZapBox default settings. On first start the device asks for Wi-Fi, npub and lightning address by phone,
// so you do not need to edit anything here. These values are only the defaults shown in that form.
#pragma once

// ---- Wi-Fi (2.4 GHz only, the ESP32-C6 does not do 5 GHz)
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASS "your-wifi-password"

// ---- Who gets zapped
// Your public key in npub form. The device converts it to hex itself.
#define NPUB "npub1gwa27rpgum8mr9d30msg8cv7kwj2lhav2nvmdwh3wqnsa5vnudxqlta2sz"
// Shown as a QR code on the idle screen so people can scan and zap you.
// Any text works here (lightning address, LNURL, a lightning: URI).
#define LIGHTNING_ADDRESS "bitpopart@walletofsatoshi.com"

// ---- Relays (secure websockets on port 443). Add or remove freely.
static const char *RELAYS[] = {
  "relay.damus.io",
  "nos.lol",
  "relay.primal.net",
  "relay.ditto.pub",
};

// ---- Character shown by default, an index into the 72 Zapicons (0 = Bit Eyes, 22 = Cat Ears, 45 = Bunny, 46 = Bear).
//  It can be changed on the device in the first run screens.
#define ZAPBOX_ICON 0

// ---- Feel
#define VOLUME 70             // 0 to 100
#define ZAP_SECONDS 6         // how long the celebration lasts
#define ACTIVE_BRIGHTNESS 255 // 0 to 255, used during a zap
#define IDLE_BRIGHTNESS 70    // 0 to 255, AMOLED likes being dim when idle
#define SCREEN_SLEEP_MIN 15   // screen goes black after this many idle minutes, 0 = never
