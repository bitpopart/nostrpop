#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void nostr_hex(const uint8_t *b, size_t n, char *out);
bool nostr_pubkey(const uint8_t sk[32], uint8_t pk[32]);
bool nostr_sign(const uint8_t sk[32], const uint8_t msg[32], const uint8_t aux[32], uint8_t sig[64]);

// Signed kind 9734 zap request as JSON (malloc'd, caller frees). NULL on failure.
char *nostr_zap_request(const char *recipient_hex, uint64_t msats, const char *lnurl, const char *comment,
                        uint32_t *created_out);

// Waits for the zap receipt (kind 9735) carrying this invoice.
// 1 = paid, 0 = timed out or stopped, -1 = error. Blocking: run from a task.
int nostr_wait_receipt(const char *bolt11, const char *zapper_hex, const char *recipient_hex, uint32_t since,
                       int timeout_s, bool (*keep_going)(void *), void *ctx);

// Optional: called with a short status text while waiting (from a background task).
void nostr_set_status_cb(void (*cb)(const char *));
