// Network photo printing over IPP (the protocol behind AirPrint and Mopria).
// Works with the Xiaomi Instant Photo Printer 1S on the same Wi-Fi network.
#include "printer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "mdns.h"
#include "net.h"

static const char *TAG = "printer";

#define PRINTJPG(n)                                                                    \
    extern const uint8_t print##n##_start[] asm("_binary_print" #n "_jpg_start"); \
    extern const uint8_t print##n##_end[] asm("_binary_print" #n "_jpg_end");
PRINTJPG(1)
PRINTJPG(2)
PRINTJPG(3)

static bool s_mdns_ok = false;
static char s_formats[400];
const char *printer_formats(void) { return s_formats; }

// --------------------------------------------------------------- discovery

int printer_find(printer_info_t *out, int max)
{
    if (!s_mdns_ok) {
        if (mdns_init() != ESP_OK) {
            return -1;
        }
        s_mdns_ok = true;
    }
    mdns_result_t *res = NULL;
    if (mdns_query_ptr("_ipp", "_tcp", 4000, 12, &res) != ESP_OK) {
        return -1;
    }
    int n = 0;
    for (mdns_result_t *r = res; r && n < max; r = r->next) {
        printer_info_t *p = &out[n];
        memset(p, 0, sizeof(*p));
        snprintf(p->name, sizeof(p->name), "%s", r->instance_name ? r->instance_name : (r->hostname ? r->hostname : "Printer"));
        p->port = r->port ? r->port : 631;
        snprintf(p->path, sizeof(p->path), "ipp/print");
        for (size_t i = 0; i < r->txt_count; i++) {
            if (r->txt[i].key && strcmp(r->txt[i].key, "rp") == 0 && r->txt[i].value) {
                snprintf(p->path, sizeof(p->path), "%s", r->txt[i].value);
            }
        }
        for (mdns_ip_addr_t *a = r->addr; a; a = a->next) {
            if (a->addr.type == ESP_IPADDR_TYPE_V4) {
                snprintf(p->host, sizeof(p->host), IPSTR, IP2STR(&a->addr.u_addr.ip4));
                break;
            }
        }
        if (!p->host[0] && r->hostname) {
            esp_ip4_addr_t ip;
            if (mdns_query_a(r->hostname, 2000, &ip) == ESP_OK) {
                snprintf(p->host, sizeof(p->host), IPSTR, IP2STR(&ip));
            }
        }
        if (p->host[0]) {
            n++;
        }
    }
    mdns_query_results_free(res);
    return n;
}

// ------------------------------------------------------------- IPP request

typedef struct {
    uint8_t *b;
    size_t len, cap;
} buf_t;

static void put(buf_t *b, const void *d, size_t n)
{
    if (b->len + n <= b->cap) {
        memcpy(b->b + b->len, d, n);
        b->len += n;
    }
}
static void put8(buf_t *b, uint8_t v) { put(b, &v, 1); }
static void put16(buf_t *b, uint16_t v)
{
    uint8_t x[2] = {v >> 8, v & 255};
    put(b, x, 2);
}
static void put32(buf_t *b, uint32_t v)
{
    uint8_t x[4] = {v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255};
    put(b, x, 4);
}
static void attr_str(buf_t *b, uint8_t tag, const char *name, const char *val)
{
    put8(b, tag);
    put16(b, strlen(name));
    put(b, name, strlen(name));
    put16(b, strlen(val));
    put(b, val, strlen(val));
}
static void attr_int(buf_t *b, uint8_t tag, const char *name, uint32_t v)
{
    put8(b, tag);
    put16(b, strlen(name));
    put(b, name, strlen(name));
    put16(b, 4);
    put32(b, v);
}

static void header(buf_t *b, uint8_t ver_major, uint16_t op, const printer_info_t *p)
{
    char uri[128];
    snprintf(uri, sizeof(uri), "ipp://%s:%u/%s", p->host, p->port, p->path);
    put8(b, ver_major);
    put8(b, ver_major == 2 ? 0 : 1);
    put16(b, op);
    put32(b, 1);
    put8(b, 0x01);  // operation attributes
    attr_str(b, 0x47, "attributes-charset", "utf-8");
    attr_str(b, 0x48, "attributes-natural-language", "en");
    attr_str(b, 0x45, "printer-uri", uri);
    attr_str(b, 0x42, "requesting-user-name", "ZapArtWall");
}

// Sends one IPP request (head + optional document). Returns the IPP status code, or -1.
static int ipp_send(const printer_info_t *p, const buf_t *head, const uint8_t *doc, size_t doc_len, uint8_t *resp,
                    int resp_cap, int *resp_len)
{
    char url[160];
    snprintf(url, sizeof(url), "http://%s:%u/%s", p->host, p->port, p->path);
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 30000,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        return -1;
    }
    esp_http_client_set_header(c, "Content-Type", "application/ipp");
    int status = -1;
    if (esp_http_client_open(c, head->len + doc_len) == ESP_OK) {
        bool ok = esp_http_client_write(c, (const char *)head->b, head->len) == (int)head->len;
        for (size_t off = 0; ok && off < doc_len;) {
            size_t chunk = doc_len - off > 4096 ? 4096 : doc_len - off;
            int w = esp_http_client_write(c, (const char *)doc + off, chunk);
            if (w <= 0) {
                ok = false;
                break;
            }
            off += w;
        }
        if (ok && esp_http_client_fetch_headers(c) >= 0 && esp_http_client_get_status_code(c) == 200) {
            int n = 0, r;
            while (n < resp_cap && (r = esp_http_client_read(c, (char *)resp + n, resp_cap - n)) > 0) {
                n += r;
            }
            if (resp_len) {
                *resp_len = n;
            }
            if (n >= 4) {
                status = (resp[2] << 8) | resp[3];
            }
        } else {
            ESP_LOGW(TAG, "HTTP %d", esp_http_client_get_status_code(c));
        }
    }
    esp_http_client_cleanup(c);
    return status;
}

// Collects the values of one attribute from an IPP response (comma separated).
static void ipp_values(const uint8_t *r, int len, const char *want, char *out, size_t cap)
{
    out[0] = 0;
    int i = 8;
    bool in_want = false;
    while (i < len) {
        uint8_t tag = r[i++];
        if (tag == 0x03) {
            break;
        }
        if (tag < 0x10) {
            in_want = false;
            continue;  // group delimiter
        }
        if (i + 2 > len) break;
        int nl = (r[i] << 8) | r[i + 1];
        i += 2;
        if (i + nl + 2 > len) break;
        if (nl > 0) {
            in_want = (size_t)nl == strlen(want) && memcmp(r + i, want, nl) == 0;
        }
        i += nl;
        int vl = (r[i] << 8) | r[i + 1];
        i += 2;
        if (i + vl > len) break;
        if (in_want && vl > 0 && strlen(out) + vl + 2 < cap) {
            if (out[0]) strcat(out, ",");
            strncat(out, (const char *)r + i, vl);
        }
        i += vl;
    }
}

static int ipp_int(const uint8_t *r, int len, const char *want)
{
    int i = 8;
    while (i < len) {
        uint8_t tag = r[i++];
        if (tag == 0x03) break;
        if (tag < 0x10) continue;
        if (i + 2 > len) break;
        int nl = (r[i] << 8) | r[i + 1];
        i += 2;
        if (i + nl + 2 > len) break;
        bool hit = (size_t)nl == strlen(want) && memcmp(r + i, want, nl) == 0;
        i += nl;
        int vl = (r[i] << 8) | r[i + 1];
        i += 2;
        if (i + vl > len) break;
        if (hit && vl == 4) {
            return (r[i] << 24) | (r[i + 1] << 16) | (r[i + 2] << 8) | r[i + 3];
        }
        i += vl;
    }
    return -1;
}

static const char *friendly(const char *reasons)
{
    if (strstr(reasons, "media-empty") || strstr(reasons, "media-needed")) return "Out of photo paper.";
    if (strstr(reasons, "marker-supply-empty") || strstr(reasons, "marker-supply-low")) return "Ribbon is empty or missing.";
    if (strstr(reasons, "media-jam")) return "Paper jam.";
    if (strstr(reasons, "door-open") || strstr(reasons, "cover-open")) return "A cover is open.";
    if (strstr(reasons, "document-format") || strstr(reasons, "unsupported")) return "The printer could not read this photo format.";
    if (strstr(reasons, "media-type") || strstr(reasons, "media-size")) return "Wrong paper size loaded.";
    return NULL;
}

bool printer_check(const printer_info_t *p, char *model, size_t mcap, bool *jpeg_ok)
{
    uint8_t hb[512];
    uint8_t *resp = malloc(8192);
    if (!resp) {
        return false;
    }
    int status = -1, rlen = 0;
    for (uint8_t v = 2; v >= 1 && status < 0; v--) {
        buf_t b = {hb, 0, sizeof(hb)};
        header(&b, v, 0x000B, p);  // Get-Printer-Attributes
        put8(&b, 0x03);
        status = ipp_send(p, &b, NULL, 0, resp, 8192, &rlen);
        if (status == 0x0503) {
            status = -1;  // version not supported: try 1.1
        }
    }
    bool ok = status >= 0 && status < 0x0100;
    if (ok) {
        char fmts[400];
        ipp_values(resp, rlen, "document-format-supported", fmts, sizeof(fmts));
        *jpeg_ok = strstr(fmts, "image/jpeg") != NULL;
        ipp_values(resp, rlen, "printer-make-and-model", model, mcap);
        if (!model[0]) {
            snprintf(model, mcap, "%s", p->name);
        }
        ESP_LOGI(TAG, "%s formats: %s", model, fmts);
        snprintf(s_formats, sizeof(s_formats), "%s", fmts);
    }
    free(resp);
    return ok;
}

bool printer_load(printer_info_t *p)
{
    char port[8];
    cfg_get("prn_host", p->host, sizeof(p->host), "");
    cfg_get("prn_path", p->path, sizeof(p->path), "ipp/print");
    cfg_get("prn_name", p->name, sizeof(p->name), "");
    cfg_get("prn_port", port, sizeof(port), "631");
    p->port = atoi(port);
    return p->host[0] != 0;
}

void printer_save(const printer_info_t *p)
{
    char port[8];
    snprintf(port, sizeof(port), "%u", p->port);
    cfg_set("prn_host", p->host);
    cfg_set("prn_path", p->path);
    cfg_set("prn_name", p->name);
    cfg_set("prn_port", port);
}

bool printer_print(int art, int copies, char *err, size_t ecap, void (*progress)(const char *))
{
    printer_info_t p;
    if (!printer_load(&p)) {
        snprintf(err, ecap, "No printer set up. Open Settings > Printer.");
        return false;
    }
    const uint8_t *s[] = {print1_start, print2_start, print3_start};
    const uint8_t *e[] = {print1_end, print2_end, print3_end};
    int k = art >= 0 && art < 3 ? art : 0;
    if (copies < 1) copies = 1;
    if (copies > 10) copies = 10;

    uint8_t hb[512];
    uint8_t *resp = malloc(8192);
    if (!resp) {
        snprintf(err, ecap, "Out of memory.");
        return false;
    }
    int rlen = 0;
    uint8_t ver = 2;
    int status = -1;
    for (uint8_t v = 2; v >= 1 && status < 0; v--) {
        ver = v;
        buf_t b = {hb, 0, sizeof(hb)};
        header(&b, v, 0x0002, &p);  // Print-Job
        attr_str(&b, 0x42, "job-name", "ZapArtWall");
        attr_str(&b, 0x49, "document-format", "image/jpeg");
        put8(&b, 0x02);  // job attributes
        attr_int(&b, 0x21, "copies", copies);
        put8(&b, 0x03);
        status = ipp_send(&p, &b, s[k], e[k] - s[k], resp, 8192, &rlen);
        if (status == 0x0503) {
            status = -1;
        }
    }
    if (status < 0) {
        snprintf(err, ecap, "Printer %s not reachable.", p.host);
        free(resp);
        return false;
    }
    if (status >= 0x0100) {
        char msg[120];
        ipp_values(resp, rlen, "status-message", msg, sizeof(msg));
        snprintf(err, ecap, "Printer refused the job (IPP 0x%04x) %.100s", status, msg);
        free(resp);
        return false;
    }
    int job = ipp_int(resp, rlen, "job-id");
    ESP_LOGI(TAG, "job %d accepted", job);
    if (job <= 0) {
        free(resp);
        return true;  // accepted, but the printer gives no job to follow
    }

    // follow the job until it is done, so problems show on the display
    bool ok = false;
    char line[256];
    for (int t = 0; t < 120; t++) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        buf_t b = {hb, 0, sizeof(hb)};
        header(&b, ver, 0x0009, &p);  // Get-Job-Attributes
        attr_int(&b, 0x21, "job-id", job);
        put8(&b, 0x03);
        rlen = 0;
        if (ipp_send(&p, &b, NULL, 0, resp, 8192, &rlen) < 0) {
            continue;
        }
        int state = ipp_int(resp, rlen, "job-state");
        char reasons[200], jmsg[120];
        ipp_values(resp, rlen, "job-state-reasons", reasons, sizeof(reasons));
        ipp_values(resp, rlen, "job-state-message", jmsg, sizeof(jmsg));
        ESP_LOGI(TAG, "job %d state %d reasons %s", job, state, reasons);
        if (state == 9) {  // completed
            ok = true;
            break;
        }
        if (state == 7 || state == 8) {  // canceled / aborted
            const char *f = friendly(reasons);
            snprintf(err, ecap, "Printer stopped the job%s%.60s\n(%.100s)", f ? ": " : ".", f ? f : "", reasons[0] ? reasons : jmsg);
            free(resp);
            return false;
        }
        // pending, held or stopped: also look at the printer itself
        char preasons[200] = "";
        if (state == 4 || state == 6 || t % 3 == 2) {
            buf_t pb = {hb, 0, sizeof(hb)};
            header(&pb, ver, 0x000B, &p);
            put8(&pb, 0x03);
            int plen = 0;
            uint8_t *pr = malloc(8192);
            if (pr && ipp_send(&p, &pb, NULL, 0, pr, 8192, &plen) >= 0) {
                ipp_values(pr, plen, "printer-state-reasons", preasons, sizeof(preasons));
            }
            free(pr);
        }
        const char *f = friendly(preasons);
        if (!f) f = friendly(reasons);
        const char *st = state == 3 ? "Waiting in the printer queue" : state == 4 ? "Job is on hold" : state == 5 ? "Printing" : state == 6 ? "Printer paused" : "Working";
        if (f) {
            snprintf(line, sizeof(line), "%.40s: %.80s", st, f);
        } else if (preasons[0] && strcmp(preasons, "none") != 0) {
            snprintf(line, sizeof(line), "%s...\n(printer: %.120s)", st, preasons);
        } else {
            snprintf(line, sizeof(line), "%s... (%ds)", st, (t + 1) * 2);
        }
        if (progress) {
            progress(line);
        }
    }
    free(resp);
    if (!ok) {
        snprintf(err, ecap, "No answer from the printer about job %d after 4 minutes.", job);
    }
    return ok;
}
