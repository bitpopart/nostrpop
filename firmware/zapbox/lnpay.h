// "Pay me": the box asks the lightning address for an invoice of a chosen amount (LNURL-pay), shows it as a QR code,
// and then asks the provider every few seconds whether it was paid (LUD-21 verify). It runs in its own task so the
// screen and the touch keep working. The provider's HTTPS certificate is checked against the built-in CA bundle.
#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <ArduinoJson.h>

extern const uint8_t lnpay_ca_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t lnpay_ca_end[] asm("_binary_x509_crt_bundle_end");

#define LNPAY_WAIT_MS 900000UL  // stop checking after 15 minutes

static char payInvoice[1100];
static char payVerify[300];
static char payErr[48];
static char payAddr[64];
static volatile uint32_t paySats = 0;
static volatile int payRes = 0;          // 0 working, 1 invoice ready, 2 failed, 3 paid
static volatile bool payCancel = false;
static volatile bool payBusy = false;
static volatile bool payCanVerify = false;

static bool lnGet(const String &url, String &body, int &code) {
  NetworkClientSecure client;
  client.setCACertBundle(lnpay_ca_start, lnpay_ca_end - lnpay_ca_start);
  client.setTimeout(8);
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  http.setUserAgent("ZapBox");
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) { code = -1; return false; }
  code = http.GET();
  if (code == 200) body = http.getString();
  http.end();
  return code == 200;
}

static void payFail(const char *m) {
  strlcpy(payErr, m, sizeof payErr);
  payRes = 2;
}

static void payTask(void *) {
  payBusy = true;
  String body;
  int code = 0;
  do {
    const char *at = strchr(payAddr, '@');
    if (!at || at == payAddr || !at[1]) { payFail("Bad lightning address"); break; }
    String url = String("https://") + (at + 1) + "/.well-known/lnurlp/" + String(payAddr).substring(0, at - payAddr);
    Serial.printf("pay: %s, free heap %u, largest block %u\n", url.c_str(), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    if (!lnGet(url, body, code)) { Serial.printf("pay: lnurl fetch failed, http %d\n", code); payFail(code < 0 ? "Could not connect" : "Provider said no"); break; }
    JsonDocument info;
    if (deserializeJson(info, body)) { payFail("Unreadable answer"); break; }
    const char *cb = info["callback"] | "";
    uint64_t minS = info["minSendable"] | 1000ULL, maxS = info["maxSendable"] | 0ULL;
    uint64_t msat = (uint64_t)paySats * 1000ULL;
    if (strncmp(cb, "https://", 8) != 0) { payFail("Provider gave no callback"); break; }
    if (msat < minS) { payFail("Amount below the minimum"); break; }
    if (maxS && msat > maxS) { payFail("Amount above the maximum"); break; }
    String cbUrl = String(cb) + (strchr(cb, '?') ? "&" : "?") + "amount=" + String((unsigned long long)msat);
    body = "";
    if (payCancel) break;
    if (!lnGet(cbUrl, body, code)) { Serial.printf("pay: invoice fetch failed, http %d\n", code); payFail("No invoice from provider"); break; }
    JsonDocument inv;
    if (deserializeJson(inv, body)) { payFail("Unreadable invoice"); break; }
    const char *pr = inv["pr"] | "";
    if (strncmp(pr, "ln", 2) != 0 || strlen(pr) >= sizeof payInvoice) { payFail(*pr ? "Invoice too long" : "No invoice came back"); break; }
    strlcpy(payInvoice, pr, sizeof payInvoice);
    const char *vf = inv["verify"] | "";
    payVerify[0] = 0;
    if (strncmp(vf, "https://", 8) == 0 && strlen(vf) < sizeof payVerify) strlcpy(payVerify, vf, sizeof payVerify);
    payCanVerify = payVerify[0] != 0;
    Serial.printf("pay: invoice %u chars, verify %s\n", (unsigned)strlen(pr), payCanVerify ? "yes" : "NO");
    payRes = 1;
    if (!payCanVerify) break;

    uint32_t t0 = millis();
    while (!payCancel && millis() - t0 < LNPAY_WAIT_MS) {
      for (int i = 0; i < 40 && !payCancel; i++) delay(100);  // about 4 seconds between checks
      if (payCancel) break;
      body = "";
      if (!lnGet(String(payVerify), body, code)) continue;
      JsonDocument v;
      if (deserializeJson(v, body)) continue;
      if (v["settled"] | false) { Serial.println("pay: settled"); payRes = 3; break; }
    }
  } while (false);
  payBusy = false;
  vTaskDelete(nullptr);
}

static bool payBegin(const char *addr, uint32_t sats) {
  if (payBusy) return false;
  strlcpy(payAddr, addr, sizeof payAddr);
  paySats = sats;
  payRes = 0;
  payCancel = false;
  payInvoice[0] = 0;
  payVerify[0] = 0;
  payErr[0] = 0;
  payCanVerify = false;
  return xTaskCreate(payTask, "pay", 12288, nullptr, 1, nullptr) == pdPASS;
}
