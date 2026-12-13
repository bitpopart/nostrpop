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
#include "esp_heap_caps.h"
#include "mdns.h"
#include "esp32s3/rom/tjpgd.h"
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
static char s_media[64];
static char s_media_list[400];
static char s_job_media[64];
const char *printer_media(void) { return s_media; }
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
        char media[200];
        ipp_values(resp, rlen, "media-ready", media, sizeof(media));
        if (!media[0]) {
            ipp_values(resp, rlen, "media-default", media, sizeof(media));
        }
        char *comma = strchr(media, ',');
        if (comma) *comma = 0;
        media[63] = 0;
        snprintf(s_media, sizeof(s_media), "%.63s", media);
        ipp_values(resp, rlen, "media-supported", s_media_list, sizeof(s_media_list));
        ESP_LOGI(TAG, "media: %s", s_media);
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

// ------------------------------------------------------------ raster output
// The photo is decoded from JPEG in 16-line strips and sent as PWG raster
// (Mopria) or URF (AirPrint). Most photo printers only print these formats.

#define PW 1200  // source photo: 4 x 6 inch at 300 dpi, portrait
#define PH 1800
static int OW = PW, OH = PH;  // output page in pixels (the loaded paper)

// "jpn_hagaki_100x148mm" -> pixels at 300 dpi (portrait)
static void media_pixels(const char *m)
{
    OW = PW;
    OH = PH;
    const char *u = strrchr(m, '_');
    if (!u) return;
    float a = 0, b = 0;
    char unit[4] = "";
    if (sscanf(u + 1, "%fx%f%2s", &a, &b, unit) != 3 || a <= 0 || b <= 0) return;
    float k = strcmp(unit, "mm") == 0 ? 300.0f / 25.4f : 300.0f;
    int w = (int)(a * k + 0.5f), h = (int)(b * k + 0.5f);
    if (w > h) {
        int t = w;
        w = h;
        h = t;
    }
    if (w > 600 && w < 2400 && h > 900 && h < 3600) {
        OW = w;
        OH = h;
    }
}

typedef struct {
    const uint8_t *src;
    size_t len, pos;
    uint8_t *band;      // PW x 16 RGB
    int band_top;
    uint8_t *line;      // encoded line
    uint8_t *row;       // one output row (OW pixels)
    int16_t *xmap;      // output column -> source column, -1 = white
    int next_ty, offy, SH;
    esp_http_client_handle_t c;
    size_t total;       // bytes of encoded raster
    bool send, fail;
} rast_t;

static UINT jin(JDEC *jd, BYTE *buf, UINT n)
{
    rast_t *r = (rast_t *)jd->device;
    if (r->pos + n > r->len) {
        n = r->len - r->pos;
    }
    if (buf) {
        memcpy(buf, r->src + r->pos, n);
    }
    r->pos += n;
    return n;
}

// PWG/URF line: repeat count, then runs (0..127 = repeat next pixel n+1, 129..255 = 257-n literal pixels)
static int encode_line(const uint8_t *row, uint8_t *o, int PWL)
{
    int n = 0;
    o[n++] = 0;
    for (int x = 0; x < PWL;) {
        int r = 1;
        while (x + r < PWL && r < 128 && memcmp(row + x * 3, row + (x + r) * 3, 3) == 0) r++;
        if (r > 1) {
            o[n++] = r - 1;
            memcpy(o + n, row + x * 3, 3);
            n += 3;
            x += r;
        } else {
            int s = x, l = 0;
            while (x < PWL && l < 128) {
                if (x + 1 < PWL && memcmp(row + x * 3, row + (x + 1) * 3, 3) == 0) break;
                x++;
                l++;
            }
            if (l == 1) {
                o[n++] = 0;
            } else {
                o[n++] = 257 - l;
            }
            memcpy(o + n, row + s * 3, l * 3);
            n += l * 3;
        }
    }
    return n;
}

static bool http_write_all(esp_http_client_handle_t c, const uint8_t *d, size_t n)
{
    while (n) {
        int w = esp_http_client_write(c, (const char *)d, n);
        if (w <= 0) return false;
        d += w;
        n -= w;
    }
    return true;
}

static bool emit_row(rast_t *r)
{
    int n = encode_line(r->row, r->line, OW);
    r->total += n;
    if (r->send && !http_write_all(r->c, r->line, n)) {
        r->fail = true;
        return false;
    }
    return true;
}

static bool emit_white(rast_t *r, int rows)
{
    memset(r->row, 0xff, OW * 3);
    for (int i = 0; i < rows; i++) {
        if (!emit_row(r)) return false;
    }
    return true;
}

static UINT jout(JDEC *jd, void *bmp, JRECT *rc)
{
    rast_t *r = (rast_t *)jd->device;
    int w = rc->right - rc->left + 1;
    for (int y = rc->top; y <= rc->bottom; y++) {
        int by = y - r->band_top;
        if (by < 0 || by >= 16) return 0;
        memcpy(r->band + (by * PW + rc->left) * 3, (uint8_t *)bmp + (y - rc->top) * w * 3, w * 3);
    }
    if (rc->right == PW - 1) {  // strip complete: emit every output row that maps into it
        while (r->next_ty < r->offy + r->SH) {
            int sy = (r->next_ty - r->offy) * PH / r->SH;
            if (sy > rc->bottom) break;
            const uint8_t *src = r->band + (sy - r->band_top) * PW * 3;
            for (int x = 0; x < OW; x++) {
                int sx = r->xmap[x];
                if (sx < 0) {
                    memset(r->row + x * 3, 0xff, 3);
                } else {
                    memcpy(r->row + x * 3, src + sx * 3, 3);
                }
            }
            if (!emit_row(r)) return 0;
            r->next_ty++;
        }
        r->band_top = rc->bottom + 1;
    }
    return 1;
}

static bool decode_pass(rast_t *r)
{
    void *work = malloc(4096);
    JDEC *jd = malloc(sizeof(JDEC));
    bool ok = false;
    r->pos = 0;
    r->band_top = 0;
    // fit the photo on the paper, keeping its shape
    int SW, SH;
    if ((long)OW * PH <= (long)OH * PW) {
        SW = OW;
        SH = PH * OW / PW;
    } else {
        SH = OH;
        SW = PW * OH / PH;
    }
    int offx = (OW - SW) / 2;
    r->offy = (OH - SH) / 2;
    r->SH = SH;
    for (int x = 0; x < OW; x++) {
        r->xmap[x] = (x < offx || x >= offx + SW) ? -1 : (int16_t)((x - offx) * PW / SW);
    }
    r->next_ty = r->offy;
    if (work && jd && jd_prepare(jd, jin, work, 4096, r) == JDR_OK && jd->width == PW && jd->height == PH) {
        ok = emit_white(r, r->offy) && jd_decomp(jd, jout, 0) == JDR_OK && !r->fail;
        if (ok) ok = emit_white(r, OH - r->next_ty);
    } else {
        ESP_LOGE(TAG, "jpeg prepare failed");
    }
    free(work);
    free(jd);
    return ok;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

// raster file + page header; returns its length
static int raster_header(bool pwg, uint8_t *h)
{
    if (!pwg) {
        memset(h, 0, 44);
        memcpy(h, "UNIRAST", 8);
        be32(h + 8, 1);
        uint8_t *p = h + 12;
        p[0] = 24;  // bits per pixel
        p[1] = 1;   // sRGB
        p[2] = 1;   // no duplex
        p[3] = 4;   // normal quality
        be32(p + 12, OW);
        be32(p + 16, OH);
        be32(p + 20, 300);
        return 44;
    }
    memset(h, 0, 4 + 1796);
    memcpy(h, "RaS2", 4);
    uint8_t *p = h + 4;
    strcpy((char *)p, "PwgRaster");
    be32(p + 276, 300);
    be32(p + 280, 300);
    be32(p + 340, 1);       // NumCopies
    be32(p + 352, (OW * 72 + 150) / 300);  // PageSize in points
    be32(p + 356, (OH * 72 + 150) / 300);
    be32(p + 372, OW);
    be32(p + 376, OH);
    be32(p + 384, 8);       // bits per color
    be32(p + 388, 24);      // bits per pixel
    be32(p + 392, OW * 3);  // bytes per line
    be32(p + 396, 0);       // chunky
    be32(p + 400, 19);      // sRGB
    be32(p + 420, 3);       // colors
    be32(p + 452, 1);       // total pages
    be32(p + 456, 1);       // cross feed transform
    be32(p + 460, 1);       // feed transform
    be32(p + 472, OW);      // image box right
    be32(p + 476, OH);      // image box bottom
    be32(p + 480, 0xffffff);
    snprintf((char *)p + 1732, 64, "%s", s_job_media[0] ? s_job_media : "na_index-4x6_4x6in");
    return 4 + 1796;
}

// Sends Print-Job with the photo as raster. Returns the IPP status or -1; job id in *job.
static int print_raster(const printer_info_t *p, uint8_t ver, bool pwg, const uint8_t *jpg, size_t jlen, int copies,
                        uint8_t *resp, int rcap, int *rlen)
{
    rast_t r = {.src = jpg, .len = jlen};
    r.band = heap_caps_malloc(PW * 16 * 3, MALLOC_CAP_SPIRAM);
    media_pixels(s_job_media);
    r.line = malloc(OW * 3 + OW + 8);
    r.row = malloc(OW * 3);
    r.xmap = malloc(OW * sizeof(int16_t));
    uint8_t *rh = malloc(1800);
    int status = -1;
    if (!r.band || !r.line || !r.row || !r.xmap || !rh) goto out;
    if (!decode_pass(&r)) {
        ESP_LOGE(TAG, "decode failed");
        goto out;
    }
    size_t body = r.total;
    int rhl = raster_header(pwg, rh);

    uint8_t hb[512];
    buf_t b = {hb, 0, sizeof(hb)};
    header(&b, ver, 0x0002, p);
    attr_str(&b, 0x42, "job-name", "ZapArtWall");
    attr_str(&b, 0x49, "document-format", pwg ? "image/pwg-raster" : "image/urf");
    put8(&b, 0x02);
    attr_int(&b, 0x21, "copies", copies);
    if (s_job_media[0]) {
        attr_str(&b, 0x44, "media", s_job_media);
    }
    put8(&b, 0x03);

    char url[160];
    snprintf(url, sizeof(url), "http://%s:%u/%s", p->host, p->port, p->path);
    esp_http_client_config_t cfg = {
        .url = url, .method = HTTP_METHOD_POST, .timeout_ms = 60000, .buffer_size = 2048, .buffer_size_tx = 1024};
    r.c = esp_http_client_init(&cfg);
    if (!r.c) goto out;
    esp_http_client_set_header(r.c, "Content-Type", "application/ipp");
    if (esp_http_client_open(r.c, b.len + rhl + body) == ESP_OK && http_write_all(r.c, hb, b.len) &&
        http_write_all(r.c, rh, rhl)) {
        r.send = true;
        r.total = 0;
        if (decode_pass(&r) && esp_http_client_fetch_headers(r.c) >= 0 && esp_http_client_get_status_code(r.c) == 200) {
            int n = 0, k;
            while (n < rcap && (k = esp_http_client_read(r.c, (char *)resp + n, rcap - n)) > 0) n += k;
            *rlen = n;
            if (n >= 4) status = (resp[2] << 8) | resp[3];
        }
    }
    esp_http_client_cleanup(r.c);
out:
    heap_caps_free(r.band);
    free(r.line);
    free(r.row);
    free(r.xmap);
    free(rh);
    return status;
}

// Cancels jobs that are still waiting (old test prints can block the queue).
static void clear_queue(const printer_info_t *p, uint8_t ver)
{
    uint8_t hb[512];
    uint8_t *resp = malloc(8192);
    if (!resp) return;
    buf_t b = {hb, 0, sizeof(hb)};
    header(&b, ver, 0x000A, p);  // Get-Jobs (not completed)
    put8(&b, 0x03);
    int rlen = 0;
    if (ipp_send(p, &b, NULL, 0, resp, 8192, &rlen) >= 0) {
        int i = 8;
        while (i + 3 < rlen) {
            uint8_t tag = resp[i++];
            if (tag == 0x03) break;
            if (tag < 0x10) continue;
            int nl = (resp[i] << 8) | resp[i + 1];
            i += 2;
            bool hit = nl == 6 && memcmp(resp + i, "job-id", 6) == 0;
            i += nl;
            int vl = (resp[i] << 8) | resp[i + 1];
            i += 2;
            if (hit && vl == 4) {
                int id = (resp[i] << 24) | (resp[i + 1] << 16) | (resp[i + 2] << 8) | resp[i + 3];
                buf_t cb = {hb, 0, sizeof(hb)};
                header(&cb, ver, 0x0008, p);  // Cancel-Job
                attr_int(&cb, 0x21, "job-id", id);
                put8(&cb, 0x03);
                uint8_t tmp[128];
                ipp_send(p, &cb, NULL, 0, tmp, sizeof(tmp), NULL);
                ESP_LOGI(TAG, "cancelled old job %d", id);
            }
            i += vl;
        }
    }
    free(resp);
}

// ------------------------------------------------------------ diagnostics
static void ipp_int_list(const uint8_t *r, int len, const char *want, char *out, size_t cap)
{
    out[0] = 0;
    int i = 8;
    bool in_want = false;
    while (i < len) {
        uint8_t tag = r[i++];
        if (tag == 0x03) break;
        if (tag < 0x10) {
            in_want = false;
            continue;
        }
        if (i + 2 > len) break;
        int nl = (r[i] << 8) | r[i + 1];
        i += 2;
        if (i + nl + 2 > len) break;
        if (nl > 0) in_want = (size_t)nl == strlen(want) && memcmp(r + i, want, nl) == 0;
        i += nl;
        int vl = (r[i] << 8) | r[i + 1];
        i += 2;
        if (i + vl > len) break;
        if (in_want && (vl == 4 || vl == 1) && strlen(out) + 12 < cap) {
            int v = vl == 4 ? (r[i] << 24) | (r[i + 1] << 16) | (r[i + 2] << 8) | r[i + 3] : r[i];
            char t[12];
            snprintf(t, sizeof(t), "%s%x", out[0] ? "," : "", v);
            strcat(out, t);
        }
        i += vl;
    }
}

void printer_diag(char *out, size_t cap)
{
    printer_info_t p;
    out[0] = 0;
    if (!printer_load(&p)) {
        snprintf(out, cap, "No printer set up.");
        return;
    }
    uint8_t hb[512];
    uint8_t *resp = malloc(16384);
    if (!resp) return;
    buf_t b = {hb, 0, sizeof(hb)};
    header(&b, 2, 0x000B, &p);
    put8(&b, 0x03);
    int rlen = 0;
    int st = ipp_send(&p, &b, NULL, 0, resp, 16384, &rlen);
    size_t n = 0;
    n += snprintf(out + n, cap - n, "%s  %s:%u/%s  IPP status %d, %d bytes\n", p.name, p.host, p.port, p.path, st, rlen);
    if (st >= 0) {
        static const char *keys[] = {"printer-make-and-model", "printer-state-reasons", "printer-state-message",
                                     "media-ready", "media-default", "media-supported", "document-format-supported",
                                     "urf-supported", "ipp-versions-supported", "printer-uri-supported"};
        char v[320];
        ipp_int_list(resp, rlen, "printer-state", v, sizeof(v));
        n += snprintf(out + n, cap - n, "state: %s  ", v);
        ipp_int_list(resp, rlen, "printer-is-accepting-jobs", v, sizeof(v));
        n += snprintf(out + n, cap - n, "accepting: %s\n", v);
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]) && n < cap - 40; k++) {
            ipp_values(resp, rlen, keys[k], v, sizeof(v));
            n += snprintf(out + n, cap - n, "%s: %s\n", keys[k], v);
        }
        ipp_int_list(resp, rlen, "operations-supported", v, sizeof(v));
        if (n < cap - 40) n += snprintf(out + n, cap - n, "operations: %s\n", v);
    }
    // jobs in the queue
    b.len = 0;
    header(&b, 2, 0x000A, &p);
    const char *ra[] = {"job-id", "job-state", "job-state-reasons", "job-state-message"};
    for (int k = 0; k < 4; k++) {
        put8(&b, 0x44);
        const char *nm = k == 0 ? "requested-attributes" : "";
        put16(&b, strlen(nm));
        put(&b, nm, strlen(nm));
        put16(&b, strlen(ra[k]));
        put(&b, ra[k], strlen(ra[k]));
    }
    put8(&b, 0x03);
    rlen = 0;
    st = ipp_send(&p, &b, NULL, 0, resp, 16384, &rlen);
    if (st >= 0 && n < cap - 60) {
        char ids[120], states[120], reasons[200];
        ipp_int_list(resp, rlen, "job-id", ids, sizeof(ids));
        ipp_int_list(resp, rlen, "job-state", states, sizeof(states));
        ipp_values(resp, rlen, "job-state-reasons", reasons, sizeof(reasons));
        n += snprintf(out + n, cap - n, "jobs (hex): %s  states: %s\njob reasons: %s\n", ids, states, reasons);
    }
    free(resp);
}

// Paper choice: "6" = largest paper the printer lists, "3" = smallest, else the loaded paper.
static float media_area(const char *m, size_t len)
{
    char tmp[64];
    if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
    memcpy(tmp, m, len);
    tmp[len] = 0;
    const char *u = strrchr(tmp, '_');
    float a = 0, b = 0;
    char unit[4] = "";
    if (!u || sscanf(u + 1, "%fx%f%2s", &a, &b, unit) != 3) return -1;
    if (strcmp(unit, "in") == 0) {
        a *= 25.4f;
        b *= 25.4f;
    }
    return a * b;
}

static void resolve_media(void)
{
    char want[4];
    cfg_get("paper", want, sizeof(want), "6");
    snprintf(s_job_media, sizeof(s_job_media), "%s", s_media);
    if (!s_media_list[0]) return;
    float best = want[0] == '3' ? 1e12f : -1;
    const char *p = s_media_list;
    while (*p) {
        const char *e = strchr(p, ',');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        float a = media_area(p, len);
        if (a > 0 && len < sizeof(s_job_media) && ((want[0] == '3' && a < best) || (want[0] != '3' && a > best))) {
            best = a;
            memcpy(s_job_media, p, len);
            s_job_media[len] = 0;
        }
        if (!e) break;
        p = e + 1;
    }
    ESP_LOGI(TAG, "paper %s -> %s (loaded %s)", want, s_job_media, s_media);
}

const char *printer_job_media(void)
{
    resolve_media();
    return s_job_media;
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

    // which photo format does this printer print?
    if (!s_formats[0]) {
        char model[80];
        bool j;
        printer_check(&p, model, sizeof(model), &j);
    }
    resolve_media();
    bool pwg = strstr(s_formats, "image/pwg-raster") != NULL;
    bool urf = strstr(s_formats, "image/urf") != NULL;
    // JPEG first: small and fast. Raster (slow, made on the display) only as a backup.
    bool jpeg = strstr(s_formats, "image/jpeg") != NULL || (!pwg && !urf);
    bool use_jpeg = jpeg;
    if (progress) {
        progress(use_jpeg ? "Sending the photo..." : pwg ? "Preparing the photo (PWG raster)..." : "Preparing the photo (URF)...");
    }
    clear_queue(&p, 2);
    if (!use_jpeg) {
        for (uint8_t v = 2; v >= 1 && status < 0; v--) {
            ver = v;
            status = print_raster(&p, v, pwg, s[k], e[k] - s[k], copies, resp, 8192, &rlen);
            if (status == 0x0503) status = -1;
        }
    }
    for (uint8_t v = 2; v >= 1 && status < 0 && use_jpeg; v--) {
        ver = v;
        buf_t b = {hb, 0, sizeof(hb)};
        header(&b, v, 0x0002, &p);  // Print-Job
        attr_str(&b, 0x42, "job-name", "ZapArtWall");
        attr_str(&b, 0x49, "document-format", "image/jpeg");
        put8(&b, 0x02);  // job attributes
        attr_int(&b, 0x21, "copies", copies);
        if (s_job_media[0]) {
            attr_str(&b, 0x44, "media", s_job_media);
        }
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
        // JPEG still not started after 30 s: cancel it and send the raster version instead
        if (use_jpeg && state == 3 && t >= 14 && (pwg || urf)) {
            buf_t cb = {hb, 0, sizeof(hb)};
            header(&cb, ver, 0x0008, &p);  // Cancel-Job
            attr_int(&cb, 0x21, "job-id", job);
            put8(&cb, 0x03);
            uint8_t tmp[128];
            ipp_send(&p, &cb, NULL, 0, tmp, sizeof(tmp), NULL);
            use_jpeg = false;
            if (progress) {
                progress(pwg ? "Not started yet. Trying PWG raster (takes longer)..." : "Not started yet. Trying URF (takes longer)...");
            }
            rlen = 0;
            int st = print_raster(&p, ver, pwg, s[k], e[k] - s[k], copies, resp, 8192, &rlen);
            int nj = st >= 0 && st < 0x0100 ? ipp_int(resp, rlen, "job-id") : -1;
            if (nj <= 0) {
                snprintf(err, ecap, "The printer did not take the photo (JPEG or raster).");
                free(resp);
                return false;
            }
            job = nj;
            t = 0;
            continue;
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
        snprintf(err, ecap, "Job %d never started. Printer formats: %.100s", job, s_formats);
    }
    return ok;
}
