// Nostr zaps (NIP-57): a signed zap request goes with the invoice request, and
// the display watches a relay for the zap receipt (kind 9735) the wallet
// publishes once the invoice is paid. That receipt is the proof of payment.
#include "nostr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/bignum.h"
#include "mbedtls/ecp.h"
#include "mbedtls/sha256.h"

#ifndef NOSTR_HOST_TEST
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "net.h"
static const char *TAG = "nostr";
static void fill_random(uint8_t *b, size_t n) { esp_fill_random(b, n); }
#else
#include <stdint.h>
void host_fill_random(uint8_t *b, size_t n);
static void fill_random(uint8_t *b, size_t n) { host_fill_random(b, n); }
#endif

static int rng(void *p, unsigned char *b, size_t n)
{
    (void)p;
    fill_random(b, n);
    return 0;
}

static void sha256(const uint8_t *d, size_t n, uint8_t out[32]) { mbedtls_sha256(d, n, out, 0); }

static void tagged_hash(const char *tag, const uint8_t *a, size_t na, const uint8_t *b, size_t nb,
                        const uint8_t *c, size_t nc, uint8_t out[32])
{
    uint8_t th[32];
    sha256((const uint8_t *)tag, strlen(tag), th);
    mbedtls_sha256_context s;
    mbedtls_sha256_init(&s);
    mbedtls_sha256_starts(&s, 0);
    mbedtls_sha256_update(&s, th, 32);
    mbedtls_sha256_update(&s, th, 32);
    if (na) mbedtls_sha256_update(&s, a, na);
    if (nb) mbedtls_sha256_update(&s, b, nb);
    if (nc) mbedtls_sha256_update(&s, c, nc);
    mbedtls_sha256_finish(&s, out);
    mbedtls_sha256_free(&s);
}

void nostr_hex(const uint8_t *b, size_t n, char *out)
{
    static const char *h = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = h[b[i] >> 4];
        out[2 * i + 1] = h[b[i] & 15];
    }
    out[2 * n] = 0;
}

// x-only public key of a 32-byte secret key
bool nostr_pubkey(const uint8_t sk[32], uint8_t pk[32])
{
    mbedtls_ecp_group g;
    mbedtls_ecp_point P;
    mbedtls_mpi d;
    mbedtls_ecp_group_init(&g);
    mbedtls_ecp_point_init(&P);
    mbedtls_mpi_init(&d);
    bool ok = mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_SECP256K1) == 0 && mbedtls_mpi_read_binary(&d, sk, 32) == 0 &&
              mbedtls_ecp_mul(&g, &P, &d, &g.G, rng, NULL) == 0 &&
              mbedtls_mpi_write_binary(&P.MBEDTLS_PRIVATE(X), pk, 32) == 0;
    mbedtls_mpi_free(&d);
    mbedtls_ecp_point_free(&P);
    mbedtls_ecp_group_free(&g);
    return ok;
}

// BIP-340 Schnorr signature of a 32-byte message
bool nostr_sign(const uint8_t sk[32], const uint8_t msg[32], const uint8_t aux[32], uint8_t sig[64])
{
    mbedtls_ecp_group g;
    mbedtls_ecp_point P, R;
    mbedtls_mpi d, k, e, s;
    mbedtls_ecp_group_init(&g);
    mbedtls_ecp_point_init(&P);
    mbedtls_ecp_point_init(&R);
    mbedtls_mpi_init(&d);
    mbedtls_mpi_init(&k);
    mbedtls_mpi_init(&e);
    mbedtls_mpi_init(&s);
    bool ok = false;
    uint8_t px[32], db[32], t[32], h[32], rx[32];

    if (mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_SECP256K1) != 0) goto done;
    if (mbedtls_mpi_read_binary(&d, sk, 32) != 0) goto done;
    if (mbedtls_ecp_mul(&g, &P, &d, &g.G, rng, NULL) != 0) goto done;
    if (mbedtls_mpi_get_bit(&P.MBEDTLS_PRIVATE(Y), 0)) {
        if (mbedtls_mpi_sub_mpi(&d, &g.N, &d) != 0) goto done;
    }
    mbedtls_mpi_write_binary(&P.MBEDTLS_PRIVATE(X), px, 32);
    mbedtls_mpi_write_binary(&d, db, 32);

    tagged_hash("BIP0340/aux", aux, 32, NULL, 0, NULL, 0, h);
    for (int i = 0; i < 32; i++) t[i] = db[i] ^ h[i];
    tagged_hash("BIP0340/nonce", t, 32, px, 32, msg, 32, h);
    if (mbedtls_mpi_read_binary(&k, h, 32) != 0) goto done;
    if (mbedtls_mpi_mod_mpi(&k, &k, &g.N) != 0) goto done;
    if (mbedtls_mpi_cmp_int(&k, 0) == 0) goto done;
    if (mbedtls_ecp_mul(&g, &R, &k, &g.G, rng, NULL) != 0) goto done;
    if (mbedtls_mpi_get_bit(&R.MBEDTLS_PRIVATE(Y), 0)) {
        if (mbedtls_mpi_sub_mpi(&k, &g.N, &k) != 0) goto done;
    }
    mbedtls_mpi_write_binary(&R.MBEDTLS_PRIVATE(X), rx, 32);

    tagged_hash("BIP0340/challenge", rx, 32, px, 32, msg, 32, h);
    if (mbedtls_mpi_read_binary(&e, h, 32) != 0) goto done;
    if (mbedtls_mpi_mod_mpi(&e, &e, &g.N) != 0) goto done;
    // s = k + e*d mod n
    if (mbedtls_mpi_mul_mpi(&s, &e, &d) != 0) goto done;
    if (mbedtls_mpi_add_mpi(&s, &s, &k) != 0) goto done;
    if (mbedtls_mpi_mod_mpi(&s, &s, &g.N) != 0) goto done;
    memcpy(sig, rx, 32);
    if (mbedtls_mpi_write_binary(&s, sig + 32, 32) != 0) goto done;
    ok = true;
done:
    mbedtls_mpi_free(&d);
    mbedtls_mpi_free(&k);
    mbedtls_mpi_free(&e);
    mbedtls_mpi_free(&s);
    mbedtls_ecp_point_free(&P);
    mbedtls_ecp_point_free(&R);
    mbedtls_ecp_group_free(&g);
    return ok;
}

#ifndef NOSTR_HOST_TEST

#include "nvs.h"

#define RELAY_1 "wss://nos.lol"
#define RELAY_2 "wss://relay.primal.net"
#define RELAY_3 "wss://relay.damus.io"

static void (*s_status_cb)(const char *) = NULL;
void nostr_set_status_cb(void (*cb)(const char *)) { s_status_cb = cb; }
static void status(const char *s)
{
    if (s_status_cb) {
        s_status_cb(s);
    }
}

// The display's own key, made once and kept in NVS. It only signs zap requests.
static bool device_key(uint8_t sk[32])
{
    nvs_handle_t h;
    size_t len = 32;
    if (nvs_open("zapart", NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    if (nvs_get_blob(h, "nsk", sk, &len) != ESP_OK || len != 32) {
        uint8_t pk[32];
        do {
            fill_random(sk, 32);
        } while (!nostr_pubkey(sk, pk));
        nvs_set_blob(h, "nsk", sk, 32);
        nvs_commit(h);
    }
    nvs_close(h);
    return true;
}

static void json_escape(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in && o + 7 < n; in++) {
        unsigned char c = (unsigned char)*in;
        if (c == '"' || c == '\\') {
            out[o++] = '\\';
            out[o++] = c;
        } else if (c == '\n') {
            out[o++] = '\\';
            out[o++] = 'n';
        } else if (c < 0x20) {
            o += snprintf(out + o, n - o, "\\u%04x", c);
        } else {
            out[o++] = c;
        }
    }
    out[o] = 0;
}

char *nostr_zap_request(const char *recipient_hex, uint64_t msats, const char *lnurl, const char *comment,
                        uint32_t *created_out)
{
    uint8_t sk[32], pk[32], id[32], sig[64], aux[32];
    if (!device_key(sk) || !nostr_pubkey(sk, pk)) {
        return NULL;
    }
    char pkh[65], idh[65], sigh[129];
    nostr_hex(pk, 32, pkh);
    uint32_t created = (uint32_t)time(NULL);
    char content[200];
    json_escape(comment ? comment : "", content, sizeof(content));

    char tags[700];
    char lt[300] = "";
    if (lnurl && lnurl[0]) {
        snprintf(lt, sizeof(lt), "[\"lnurl\",\"%s\"],", lnurl);
    }
    snprintf(tags, sizeof(tags),
             "[[\"relays\",\"" RELAY_1 "\",\"" RELAY_2 "\",\"" RELAY_3 "\"],[\"amount\",\"%llu\"],"
             "%s[\"p\",\"%s\"]]",
             (unsigned long long)msats, lt, recipient_hex);

    size_t cap = 1600;
    char *ser = malloc(cap);
    char *ev = malloc(cap + 300);
    if (!ser || !ev) {
        free(ser);
        free(ev);
        return NULL;
    }
    snprintf(ser, cap, "[0,\"%s\",%lu,9734,%s,\"%s\"]", pkh, (unsigned long)created, tags, content);
    sha256((const uint8_t *)ser, strlen(ser), id);
    fill_random(aux, 32);
    if (!nostr_sign(sk, id, aux, sig)) {
        free(ser);
        free(ev);
        return NULL;
    }
    nostr_hex(id, 32, idh);
    nostr_hex(sig, 64, sigh);
    snprintf(ev, cap + 300,
             "{\"id\":\"%s\",\"pubkey\":\"%s\",\"created_at\":%lu,\"kind\":9734,\"tags\":%s,\"content\":\"%s\",\"sig\":\"%s\"}",
             idh, pkh, (unsigned long)created, tags, content, sigh);
    free(ser);
    if (created_out) {
        *created_out = created;
    }
    return ev;
}

// ---------------------------------------------------------- receipt watch

typedef struct {
    char *buf;
    size_t len, cap;
    const char *bolt11;
    const char *zapper;   // wallet's nostr pubkey (receipt signer), may be empty
    volatile bool found;
    volatile bool open;
} watch_t;

static bool same_ci(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return false;
    }
    return *a == 0 && *b == 0;
}

static void check_msg(watch_t *w, const char *msg)
{
    cJSON *arr = cJSON_Parse(msg);
    if (!cJSON_IsArray(arr)) {
        cJSON_Delete(arr);
        return;
    }
    const cJSON *type = cJSON_GetArrayItem(arr, 0);
    const cJSON *ev = cJSON_GetArrayItem(arr, 2);
    if (cJSON_IsString(type) && strcmp(type->valuestring, "EVENT") == 0 && cJSON_IsObject(ev)) {
        const cJSON *pk = cJSON_GetObjectItem(ev, "pubkey");
        bool signer_ok = !w->zapper[0] || (cJSON_IsString(pk) && same_ci(pk->valuestring, w->zapper));
        const cJSON *tags = cJSON_GetObjectItem(ev, "tags");
        const cJSON *t;
        cJSON_ArrayForEach(t, tags)
        {
            const cJSON *k = cJSON_GetArrayItem(t, 0), *v = cJSON_GetArrayItem(t, 1);
            if (cJSON_IsString(k) && cJSON_IsString(v) && strcmp(k->valuestring, "bolt11") == 0 &&
                same_ci(v->valuestring, w->bolt11) && signer_ok) {
                w->found = true;
            }
        }
    }
    cJSON_Delete(arr);
}

static void ws_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    watch_t *w = (watch_t *)arg;
    esp_websocket_event_data_t *d = (esp_websocket_event_data_t *)data;
    if (id == WEBSOCKET_EVENT_CONNECTED) {
        w->open = true;
    } else if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_CLOSED) {
        w->open = false;
    } else if (id == WEBSOCKET_EVENT_DATA && (d->op_code == 0x1 || d->op_code == 0x0 || d->payload_offset > 0)) {
        if (d->payload_offset == 0) {
            w->len = 0;
        }
        if (w->len + d->data_len + 1 < w->cap) {
            memcpy(w->buf + w->len, d->data_ptr, d->data_len);
            w->len += d->data_len;
            w->buf[w->len] = 0;
        }
        if (d->payload_offset + d->data_len >= d->payload_len) {
            check_msg(w, w->buf);
            w->len = 0;
        }
    }
}

int nostr_wait_receipt(const char *bolt11, const char *zapper_hex, const char *recipient_hex, uint32_t since,
                       int timeout_s, bool (*keep_going)(void *), void *ctx)
{
    static const char *relays[] = {RELAY_1, RELAY_2, RELAY_3};
    watch_t w = {.cap = 16 * 1024, .bolt11 = bolt11, .zapper = zapper_hex ? zapper_hex : ""};
    w.buf = malloc(w.cap);
    if (!w.buf) {
        return -1;
    }
    char req[300];
    snprintf(req, sizeof(req), "[\"REQ\",\"zw\",{\"kinds\":[9735],\"#p\":[\"%s\"],\"since\":%lu}]", recipient_hex,
             (unsigned long)(since > 60 ? since - 60 : 0));

    int result = 0;
    int elapsed = 0;
    for (int r = 0; elapsed < timeout_s && !w.found && keep_going(ctx); r = (r + 1) % 3) {
        esp_websocket_client_config_t cfg = {
            .uri = relays[r],
            .crt_bundle_attach = esp_crt_bundle_attach,
            .buffer_size = 8192,
            .network_timeout_ms = 10000,
            .reconnect_timeout_ms = 10000,
            .task_stack = 6144,
        };
        {
            char st[80];
            snprintf(st, sizeof(st), "Waiting for payment...\n(connecting to %s)", relays[r] + 6);
            status(st);
        }
        esp_websocket_client_handle_t c = esp_websocket_client_init(&cfg);
        if (!c) {
            break;
        }
        w.open = false;
        esp_websocket_register_events(c, WEBSOCKET_EVENT_ANY, ws_event, &w);
        esp_websocket_client_start(c);
        for (int i = 0; i < 100 && !w.open; i++) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        elapsed += 10;
        if (w.open) {
            ESP_LOGI(TAG, "watching %s", relays[r]);
            char st[80];
            snprintf(st, sizeof(st), "Waiting for payment...\n(listening on %s)", relays[r] + 6);
            status(st);
            esp_websocket_client_send_text(c, req, strlen(req), pdMS_TO_TICKS(3000));
            // stay on this relay while it is up
            while (w.open && !w.found && elapsed < timeout_s && keep_going(ctx)) {
                vTaskDelay(pdMS_TO_TICKS(1000));
                elapsed++;
            }
        } else {
            ESP_LOGW(TAG, "could not open %s", relays[r]);
            char st[80];
            snprintf(st, sizeof(st), "Waiting for payment...\n(%s not reachable, trying next)", relays[r] + 6);
            status(st);
        }
        esp_websocket_client_stop(c);
        esp_websocket_client_destroy(c);
    }
    if (w.found) {
        result = 1;
    }
    free(w.buf);
    return result;
}

#endif
