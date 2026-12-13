// Wi-Fi, stored settings and Lightning address (LNURL-pay) invoice requests.
#include "net.h"
#include "nostr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include <time.h>
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "net";
#define NS "zapart"

static volatile bool s_connected = false;
static char s_status[64] = "Wi-Fi not set up";
static bool s_have_creds = false;

// ---------------------------------------------------------------- settings

void cfg_get(const char *key, char *out, size_t n, const char *def)
{
    nvs_handle_t h;
    size_t len = n;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        esp_err_t err = nvs_get_str(h, key, out, &len);
        nvs_close(h);
        if (err == ESP_OK) {
            return;
        }
    }
    snprintf(out, n, "%s", def ? def : "");
}

void cfg_set(const char *key, const char *val)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, key, val);
        nvs_commit(h);
        nvs_close(h);
    }
}

// ------------------------------------------------------------------- Wi-Fi

// Networks that worked before, newest first. Kept in NVS so the display joins
// them again on its own when it is back in the same room.
#define MAX_KNOWN 8
typedef struct {
    char ssid[33];
    char pass[65];
} known_t;
static known_t s_known[MAX_KNOWN];
static int s_nknown = 0;
static SemaphoreHandle_t s_known_mu;
static volatile bool s_roaming = false;
static volatile int s_fails = 0;

static void known_load(void)
{
    nvs_handle_t h;
    size_t len = sizeof(s_known);
    s_nknown = 0;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "known", s_known, &len) == ESP_OK) {
            s_nknown = len / sizeof(known_t);
            if (s_nknown > MAX_KNOWN) {
                s_nknown = MAX_KNOWN;
            }
        }
        nvs_close(h);
    }
}

static volatile int s_known_ver = 0;

static void known_store(void)
{
    s_known_ver++;
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "known", s_known, s_nknown * sizeof(known_t));
        nvs_commit(h);
        nvs_close(h);
    }
}

static void known_remember(const char *ssid, const char *pass)
{
    if (!ssid[0] || !s_known_mu) {
        return;
    }
    xSemaphoreTake(s_known_mu, portMAX_DELAY);
    int at = -1;
    for (int i = 0; i < s_nknown; i++) {
        if (strcmp(s_known[i].ssid, ssid) == 0) {
            at = i;
            break;
        }
    }
    if (at < 0) {
        at = s_nknown < MAX_KNOWN ? s_nknown++ : MAX_KNOWN - 1;
    }
    for (int i = at; i > 0; i--) {
        s_known[i] = s_known[i - 1];
    }
    memset(&s_known[0], 0, sizeof(known_t));
    strncpy(s_known[0].ssid, ssid, sizeof(s_known[0].ssid) - 1);
    strncpy(s_known[0].pass, pass, sizeof(s_known[0].pass) - 1);
    known_store();
    xSemaphoreGive(s_known_mu);
}

static void connect_to(const char *ssid, const char *pass)
{
    wifi_config_t cfg = {0};
    strncpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid) - 1);
    strncpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    esp_wifi_connect();
}

// Looks for a saved network in range, strongest first, and joins it. Repeats
// every 15 s until something connects.
static void roam_task(void *arg)
{
    net_ap_t *aps = calloc(24, sizeof(net_ap_t));
    while (aps && !s_connected) {
        snprintf(s_status, sizeof(s_status), "Wi-Fi: looking for saved networks...");
        esp_wifi_disconnect();
        int n = net_scan(aps, 24);
        bool joined = false;
        for (int i = 0; i < n && !joined; i++) {
            xSemaphoreTake(s_known_mu, portMAX_DELAY);
            for (int k = 0; k < s_nknown; k++) {
                if (strcmp(aps[i].ssid, s_known[k].ssid) == 0) {
                    known_t kn = s_known[k];
                    xSemaphoreGive(s_known_mu);
                    snprintf(s_status, sizeof(s_status), "Wi-Fi: joining %.30s...", kn.ssid);
                    s_roaming = false;
                    s_fails = 0;
                    connect_to(kn.ssid, kn.pass);
                    joined = true;
                    goto next;
                }
            }
            xSemaphoreGive(s_known_mu);
        next:;
        }
        if (joined) {
            // give it time to get an address, then check again
            for (int t = 0; t < 20 && !s_connected; t++) {
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
            if (s_connected) {
                break;
            }
            s_roaming = true;
        } else {
            snprintf(s_status, sizeof(s_status), "Wi-Fi: no saved network in range");
            vTaskDelay(pdMS_TO_TICKS(15000));
        }
    }
    free(aps);
    s_roaming = false;
    vTaskDelete(NULL);
}

static void roam_start(void)
{
    if (s_roaming || s_nknown == 0) {
        return;
    }
    s_roaming = true;
    if (xTaskCreate(roam_task, "roam", 5 * 1024, NULL, 3, NULL) != pdPASS) {
        s_roaming = false;
    }
}

static void on_ip_task(void *arg)
{
    static bool sntp_started = false;
    if (!sntp_started) {
        esp_sntp_config_t sn = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        if (esp_netif_sntp_init(&sn) == ESP_OK) {
            sntp_started = true;
        }
    }
    wifi_config_t *cur = calloc(1, sizeof(wifi_config_t));
    if (cur) {
        if (esp_wifi_get_config(WIFI_IF_STA, cur) == ESP_OK) {
            known_remember((const char *)cur->sta.ssid, (const char *)cur->sta.password);
        }
        free(cur);
    }
    vTaskDelete(NULL);
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_have_creds) {
            esp_wifi_connect();
        } else {
            roam_start();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        if (s_roaming) {
            return;
        }
        if (s_have_creds || s_nknown > 0) {
            // a few quick retries on the current network, then look around for any saved one
            if (++s_fails >= 4) {
                roam_start();
            } else if (s_have_creds) {
                snprintf(s_status, sizeof(s_status), "Wi-Fi: reconnecting...");
                esp_wifi_connect();
            }
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_connected = true;
        s_fails = 0;
        snprintf(s_status, sizeof(s_status), "Wi-Fi connected");
        // slow work (clock, saving the network) runs in its own task: this handler has a tiny stack
        xTaskCreate(on_ip_task, "onip", 4096, NULL, 3, NULL);
    }
}

bool net_connected(void) { return s_connected; }
const char *net_status(void) { return s_status; }

int net_known_version(void) { return s_known_ver; }

int net_known_list(char names[][33], int max)
{
    if (!s_known_mu) {
        return 0;
    }
    xSemaphoreTake(s_known_mu, portMAX_DELAY);
    int n = s_nknown < max ? s_nknown : max;
    for (int i = 0; i < n; i++) {
        strncpy(names[i], s_known[i].ssid, 32);
        names[i][32] = 0;
    }
    xSemaphoreGive(s_known_mu);
    return n;
}

bool net_known_connect(const char *ssid)
{
    known_t kn;
    bool found = false;
    xSemaphoreTake(s_known_mu, portMAX_DELAY);
    for (int i = 0; i < s_nknown; i++) {
        if (strcmp(s_known[i].ssid, ssid) == 0) {
            kn = s_known[i];
            found = true;
            break;
        }
    }
    xSemaphoreGive(s_known_mu);
    if (found) {
        net_wifi_apply(kn.ssid, kn.pass);
    }
    return found;
}

void net_known_forget(const char *ssid)
{
    xSemaphoreTake(s_known_mu, portMAX_DELAY);
    for (int i = 0; i < s_nknown; i++) {
        if (strcmp(s_known[i].ssid, ssid) == 0) {
            for (int k = i; k < s_nknown - 1; k++) {
                s_known[k] = s_known[k + 1];
            }
            s_nknown--;
            known_store();
            break;
        }
    }
    xSemaphoreGive(s_known_mu);
}

bool net_current_ssid(char *out, size_t n)
{
    wifi_ap_record_t ap;
    if (!s_connected || esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        out[0] = 0;
        return false;
    }
    snprintf(out, n, "%s", (const char *)ap.ssid);
    return true;
}

void net_wifi_apply(const char *ssid, const char *pass)
{
    cfg_set("ssid", ssid);
    cfg_set("pass", pass);
    s_have_creds = ssid[0] != '\0';
    s_fails = 0;
    wifi_config_t cfg = {0};
    strncpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid) - 1);
    strncpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_disconnect();
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (s_have_creds) {
        snprintf(s_status, sizeof(s_status), "Wi-Fi: connecting...");
        esp_wifi_connect();
    } else {
        snprintf(s_status, sizeof(s_status), "Wi-Fi not set up");
    }
}

void net_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    s_known_mu = xSemaphoreCreateMutex();
    known_load();
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&init);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL);
    esp_wifi_set_mode(WIFI_MODE_STA);

    char ssid[33], pass[65];
    cfg_get("ssid", ssid, sizeof(ssid), "");
    cfg_get("pass", pass, sizeof(pass), "");
    s_have_creds = ssid[0] != '\0';
    wifi_config_t cfg = {0};
    strncpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid) - 1);
    strncpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    esp_wifi_start();
    if (s_have_creds) {
        snprintf(s_status, sizeof(s_status), "Wi-Fi: connecting...");
    }
}

int net_scan(net_ap_t *out, int max)
{
    wifi_scan_config_t sc = {0};
    sc.show_hidden = false;
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) {
        return -1;
    }
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    if (n > 30) {
        n = 30;
    }
    wifi_ap_record_t *recs = calloc(n ? n : 1, sizeof(wifi_ap_record_t));
    if (!recs) {
        return -1;
    }
    esp_wifi_scan_get_ap_records(&n, recs);
    int cnt = 0;
    for (int i = 0; i < n && cnt < max; i++) {
        const char *s = (const char *)recs[i].ssid;
        if (!s[0]) {
            continue;
        }
        bool dup = false;
        for (int k = 0; k < cnt; k++) {
            if (strcmp(out[k].ssid, s) == 0) {
                dup = true;
                if (recs[i].rssi > out[k].rssi) {
                    out[k].rssi = recs[i].rssi;
                }
            }
        }
        if (dup) {
            continue;
        }
        strncpy(out[cnt].ssid, s, sizeof(out[cnt].ssid) - 1);
        out[cnt].ssid[sizeof(out[cnt].ssid) - 1] = 0;
        out[cnt].rssi = recs[i].rssi;
        out[cnt].secure = recs[i].authmode != WIFI_AUTH_OPEN;
        cnt++;
    }
    free(recs);
    for (int i = 1; i < cnt; i++) {
        net_ap_t t = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].rssi < t.rssi) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = t;
    }
    return cnt;
}

// -------------------------------------------------------------------- HTTP

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} body_t;

static esp_err_t http_evt(esp_http_client_event_t *e)
{
    body_t *b = (body_t *)e->user_data;
    if (e->event_id == HTTP_EVENT_ON_DATA && b) {
        if (b->len + e->data_len + 1 > b->cap) {
            return ESP_OK;   // too big, ignore the rest
        }
        memcpy(b->buf + b->len, e->data, e->data_len);
        b->len += e->data_len;
        b->buf[b->len] = 0;
    }
    return ESP_OK;
}

// Fetch a URL into a malloc'd, NUL-terminated buffer. Caller frees. NULL on failure.
static char s_last_err[64];

static void wait_for_time(void)
{
    // HTTPS needs a correct clock for the certificate check
    for (int i = 0; i < 100 && time(NULL) < 1700000000; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static char *http_get(const char *url, int *status_out)
{
    s_last_err[0] = 0;
    wait_for_time();
    const size_t cap = 6 * 1024;
    body_t b = {.buf = calloc(1, cap), .len = 0, .cap = cap};
    if (!b.buf) {
        return NULL;
    }
    esp_http_client_config_t cfg = {
        .url = url,
        .event_handler = http_evt,
        .user_data = &b,
        .timeout_ms = 12000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .max_redirection_count = 4,
        .buffer_size_tx = 4096,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        free(b.buf);
        return NULL;
    }
    esp_http_client_set_header(c, "Accept", "application/json");
    esp_http_client_set_header(c, "User-Agent", "ZapArtWall/1.0");
    esp_err_t err = esp_http_client_perform(c);
    if (err == ESP_ERR_HTTP_CONNECT) {
        // one retry: the first TLS handshake after joining Wi-Fi sometimes fails
        ESP_LOGW(TAG, "connect failed (errno %d, free internal %u), retrying", esp_http_client_get_errno(c),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        vTaskDelay(pdMS_TO_TICKS(800));
        b.len = 0;
        b.buf[0] = 0;
        err = esp_http_client_perform(c);
    }
    int status = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    if (status_out) {
        *status_out = status;
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "GET failed: %s", esp_err_to_name(err));
        snprintf(s_last_err, sizeof(s_last_err), "%s (%u KB free)", esp_err_to_name(err),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        free(b.buf);
        return NULL;
    }
    return b.buf;
}

static void url_encode(const char *in, char *out, size_t n)
{
    static const char *hex = "0123456789ABCDEF";
    size_t o = 0;
    for (; *in && o + 4 < n; in++) {
        unsigned char c = (unsigned char)*in;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out[o++] = c;
        } else {
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 15];
        }
    }
    out[o] = 0;
}

// ---------------------------------------------------------------- Lightning

bool net_make_invoice(const char *ln_address, uint32_t sats, const char *comment, invoice_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!s_connected) {
        snprintf(out->err, sizeof(out->err), "No Wi-Fi. Set it up in Settings.");
        return false;
    }
    const char *at = strchr(ln_address, '@');
    if (!at || at == ln_address || !at[1]) {
        snprintf(out->err, sizeof(out->err), "Lightning address looks wrong.");
        return false;
    }
    char user[64], host[96], url[256];
    snprintf(user, sizeof(user), "%.*s", (int)(at - ln_address), ln_address);
    snprintf(host, sizeof(host), "%s", at + 1);
    snprintf(url, sizeof(url), "https://%s/.well-known/lnurlp/%s", host, user);

    int status = 0;
    char *body = http_get(url, &status);
    if (!body || status != 200) {
        if (s_last_err[0]) {
            snprintf(out->err, sizeof(out->err), "Wallet lookup failed: %s%s", s_last_err, time(NULL) < 1700000000 ? " (no clock)" : "");
        } else {
            snprintf(out->err, sizeof(out->err), "Wallet lookup failed (HTTP %d).", status);
        }
        free(body);
        return false;
    }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) {
        snprintf(out->err, sizeof(out->err), "Wallet answered with unknown data.");
        return false;
    }
    const cJSON *cb = cJSON_GetObjectItem(root, "callback");
    const cJSON *minS = cJSON_GetObjectItem(root, "minSendable");
    const cJSON *maxS = cJSON_GetObjectItem(root, "maxSendable");
    const cJSON *cmax = cJSON_GetObjectItem(root, "commentAllowed");
    const cJSON *anostr = cJSON_GetObjectItem(root, "allowsNostr");
    const cJSON *npk = cJSON_GetObjectItem(root, "nostrPubkey");
    if (!cJSON_IsString(cb)) {
        snprintf(out->err, sizeof(out->err), "Wallet gave no payment link.");
        cJSON_Delete(root);
        return false;
    }
    uint64_t msats = (uint64_t)sats * 1000ULL;
    if (cJSON_IsNumber(minS) && msats < (uint64_t)minS->valuedouble) {
        snprintf(out->err, sizeof(out->err), "Minimum is %u sats.", (unsigned)((uint64_t)minS->valuedouble / 1000));
        cJSON_Delete(root);
        return false;
    }
    if (cJSON_IsNumber(maxS) && msats > (uint64_t)maxS->valuedouble) {
        snprintf(out->err, sizeof(out->err), "Maximum is %u sats.", (unsigned)((uint64_t)maxS->valuedouble / 1000));
        cJSON_Delete(root);
        return false;
    }

    char cbk[300];
    snprintf(cbk, sizeof(cbk), "%s", cb->valuestring);
    int max_comment = cJSON_IsNumber(cmax) ? (int)cmax->valuedouble : 0;
    bool use_nostr = cJSON_IsTrue(anostr) && cJSON_IsString(npk) && strlen(npk->valuestring) == 64;
    if (use_nostr) {
        snprintf(out->zapper, sizeof(out->zapper), "%s", npk->valuestring);
    }
    cJSON_Delete(root);

    const size_t fcap = 5000;
    char *full = malloc(fcap);
    if (!full) {
        snprintf(out->err, sizeof(out->err), "Out of memory.");
        return false;
    }
    int n = snprintf(full, fcap, "%s%camount=%llu", cbk, strchr(cbk, '?') ? '&' : '?', (unsigned long long)msats);
    if (use_nostr) {
        cfg_get("npubhex", out->recipient, sizeof(out->recipient),
                "43baaf0c28e6cfb195b17ee083e19eb3a4afdfac54d9b6baf170270ed193e34c");
        char *zr = nostr_zap_request(out->recipient, msats, "", comment, &out->since);
        if (zr) {
            char *enc = malloc(fcap);
            if (enc) {
                url_encode(zr, enc, fcap - n - 16);
                n += snprintf(full + n, fcap - n, "&nostr=%s", enc);
                out->nostr = true;
                free(enc);
            }
            free(zr);
        }
    }
    if (!out->nostr && comment && comment[0] && max_comment > 0) {
        char cut[160];
        snprintf(cut, sizeof(cut), "%.*s", max_comment < 150 ? max_comment : 150, comment);
        char enc[480];
        url_encode(cut, enc, sizeof(enc));
        snprintf(full + n, fcap - n, "&comment=%s", enc);
    }

    body = http_get(full, &status);
    free(full);
    if (!body || status != 200) {
        snprintf(out->err, sizeof(out->err), "Invoice request failed (%d).", status);
        free(body);
        return false;
    }
    root = cJSON_Parse(body);
    free(body);
    const cJSON *pr = root ? cJSON_GetObjectItem(root, "pr") : NULL;
    const cJSON *ver = root ? cJSON_GetObjectItem(root, "verify") : NULL;
    if (!cJSON_IsString(pr)) {
        const cJSON *reason = root ? cJSON_GetObjectItem(root, "reason") : NULL;
        snprintf(out->err, sizeof(out->err), "%s", cJSON_IsString(reason) ? reason->valuestring : "No invoice returned.");
        cJSON_Delete(root);
        return false;
    }
    snprintf(out->pr, sizeof(out->pr), "%s", pr->valuestring);
    if (cJSON_IsString(ver)) {
        snprintf(out->verify, sizeof(out->verify), "%s", ver->valuestring);
    }
    cJSON_Delete(root);
    return true;
}

bool net_check_settled(const char *verify_url, bool *settled)
{
    *settled = false;
    int status = 0;
    char *body = http_get(verify_url, &status);
    if (!body || status != 200) {
        free(body);
        return false;
    }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) {
        return false;
    }
    const cJSON *s = cJSON_GetObjectItem(root, "settled");
    *settled = cJSON_IsTrue(s);
    cJSON_Delete(root);
    return true;
}
