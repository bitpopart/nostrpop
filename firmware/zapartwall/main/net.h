#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char pr[1200];      // bolt11 invoice
    char verify[300];   // LUD-21 verify URL, empty when the wallet gives none
    char err[100];      // human readable error
    bool nostr;         // a zap request went along: watch relays for the receipt
    char zapper[65];    // wallet's nostr pubkey that signs receipts
    char recipient[65]; // artist's nostr pubkey (hex)
    uint32_t since;     // zap request time
} invoice_t;

void net_init(void);                        // NVS, Wi-Fi, stored settings
bool net_connected(void);
const char *net_status(void);               // short status text for the UI

void cfg_get(const char *key, char *out, size_t n, const char *def);
void cfg_set(const char *key, const char *val);
void net_wifi_apply(const char *ssid, const char *pass);   // saves and (re)connects

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secure;
} net_ap_t;

// Scan for nearby Wi-Fi networks (blocking, about 2 s). Strongest first, no duplicates.
// Returns the number found, or -1 when the scan could not run.
int net_scan(net_ap_t *out, int max);

// Saved networks (every network that connected once, newest first).
int net_known_list(char names[][33], int max);
int net_known_version(void);              // changes when the list changes
bool net_known_connect(const char *ssid); // switch to a saved network
void net_known_forget(const char *ssid);
bool net_current_ssid(char *out, size_t n);

// Blocking calls: run them from a task, never from the LVGL task.
bool net_make_invoice(const char *ln_address, uint32_t sats, const char *comment, invoice_t *out);
bool net_check_settled(const char *verify_url, bool *settled);

#ifdef __cplusplus
}
#endif
