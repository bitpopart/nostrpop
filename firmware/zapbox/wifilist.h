// Saved Wi-Fi networks. The box remembers up to WIFI_MAX networks (newest first), joins the first one it can see,
// and falls back to the next when it moves to another place. A phone hotspot is just another saved network.
#pragma once

#define WIFI_MAX 5
struct WifiNet { char ssid[33]; char pass[65]; };
static WifiNet wnets[WIFI_MAX];
static int wnetN = 0;
static bool wifiScanning = false;
static uint32_t wifiScanAt = 0;
static uint8_t wifiRot = 0;
static volatile int webJoinIdx = -1;  // the phone page asked to join a saved network now

static void wifiListSave() {
  prefs.putUChar("wn", (uint8_t)wnetN);
  char k[8];
  for (int i = 0; i < WIFI_MAX; i++) {
    snprintf(k, sizeof k, "w%ds", i);
    if (i < wnetN) prefs.putString(k, wnets[i].ssid); else prefs.remove(k);
    snprintf(k, sizeof k, "w%dp", i);
    if (i < wnetN) prefs.putString(k, wnets[i].pass); else prefs.remove(k);
  }
}
static void wifiCurrent() {  // the first network of the list is the one in settings
  if (wnetN > 0) {
    strlcpy(settings.ssid, wnets[0].ssid, sizeof settings.ssid);
    strlcpy(settings.pass, wnets[0].pass, sizeof settings.pass);
  }
}
static void wifiListLoad() {
  wnetN = prefs.getUChar("wn", 0);
  if (wnetN > WIFI_MAX) wnetN = WIFI_MAX;
  char k[8];
  for (int i = 0; i < wnetN; i++) {
    snprintf(k, sizeof k, "w%ds", i);
    strlcpy(wnets[i].ssid, prefs.getString(k, "").c_str(), sizeof wnets[i].ssid);
    snprintf(k, sizeof k, "w%dp", i);
    strlcpy(wnets[i].pass, prefs.getString(k, "").c_str(), sizeof wnets[i].pass);
  }
  if (wnetN == 0 && wifiSaved && settings.ssid[0]) {  // an older version stored a single network
    strlcpy(wnets[0].ssid, settings.ssid, sizeof wnets[0].ssid);
    strlcpy(wnets[0].pass, settings.pass, sizeof wnets[0].pass);
    wnetN = 1;
    wifiListSave();
  }
  wifiCurrent();
}
static int wifiFind(const char *ssid) {
  for (int i = 0; i < wnetN; i++) if (!strcmp(wnets[i].ssid, ssid)) return i;
  return -1;
}
static void wifiPromote(int i) {
  if (i <= 0 || i >= wnetN) return;
  WifiNet t = wnets[i];
  for (int k = i; k > 0; k--) wnets[k] = wnets[k - 1];
  wnets[0] = t;
}
// Adds a network, or updates its password, and makes it the newest.
static void wifiAdd(const char *ssid, const char *pass) {
  int i = wifiFind(ssid);
  if (i < 0) {
    if (wnetN < WIFI_MAX) wnetN++;
    for (int k = wnetN - 1; k > 0; k--) wnets[k] = wnets[k - 1];  // the oldest one drops off when the list is full
    i = 0;
  } else wifiPromote(i);
  strlcpy(wnets[0].ssid, ssid, sizeof wnets[0].ssid);
  strlcpy(wnets[0].pass, pass, sizeof wnets[0].pass);
  wifiCurrent();
  wifiListSave();
}
static void wifiForget(int i) {
  if (i < 0 || i >= wnetN || wnetN <= 1) return;
  for (int k = i; k < wnetN - 1; k++) wnets[k] = wnets[k + 1];
  wnetN--;
  wifiCurrent();
  wifiListSave();
}

// Looks around (without waiting), then joins the first saved network that is in range. Networks that do not
// show up in the scan (hidden ones) are tried one after the other.
static void wifiStart() {
  lastWifiTry = millis();
  if (wnetN == 0) { WiFi.begin(settings.ssid, settings.pass); return; }
  WiFi.disconnect();
  WiFi.scanDelete();
  if (WiFi.scanNetworks(true, true) == WIFI_SCAN_FAILED) {
    int p = wifiRot++ % wnetN;
    WiFi.begin(wnets[p].ssid, wnets[p].pass);
    return;
  }
  wifiScanning = true;
  wifiScanAt = millis();
}
static void wifiTick() {
  if (!wifiScanning) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING && millis() - wifiScanAt < 10000) return;
  wifiScanning = false;
  int pick = -1;
  for (int i = 0; i < wnetN && pick < 0; i++)
    for (int j = 0; j < n; j++) if (WiFi.SSID(j) == wnets[i].ssid) { pick = i; break; }
  WiFi.scanDelete();
  if (pick < 0) pick = wifiRot++ % wnetN;
  strlcpy(settings.ssid, wnets[pick].ssid, sizeof settings.ssid);
  strlcpy(settings.pass, wnets[pick].pass, sizeof settings.pass);
  Serial.printf("wifi: joining %s (%d of %d saved, %d seen)\n", wnets[pick].ssid, pick + 1, wnetN, n < 0 ? 0 : n);
  WiFi.begin(wnets[pick].ssid, wnets[pick].pass);
  lastWifiTry = millis();
}
// The network that worked becomes the newest one, so the box remembers the last Wi-Fi.
static void wifiNoteConnected() {
  static bool was = false;
  bool c = WiFi.status() == WL_CONNECTED;
  if (c && !was) {
    int i = wifiFind(WiFi.SSID().c_str());
    if (i > 0) { wifiPromote(i); wifiCurrent(); wifiListSave(); }
  }
  was = c;
}
static void wifiUseNow(int i) {  // from the phone page
  if (i < 0 || i >= wnetN) return;
  wifiPromote(i);
  wifiCurrent();
  wifiListSave();
  wifiScanning = false;
  WiFi.disconnect();
  WiFi.begin(wnets[0].ssid, wnets[0].pass);
  lastWifiTry = millis();
}
