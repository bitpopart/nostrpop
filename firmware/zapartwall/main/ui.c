#include <strings.h>
// ArtZapWall UI for the Waveshare ESP32-S3-Touch-LCD-7 (800 x 480), LVGL 9.
// Black and grey look, orange zap button. Mirrors the design in /project.
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl_port.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "net.h"
#include "nostr.h"
#include "usbdrive.h"
#include "printer.h"
#include "version.h"

static const char *TAG = "ui";

#define N_ART 8
#define PRICE_PRINT 2100
#define ARTIST_LABEL "BitPopArt"

// ------------------------------------------------------------------ artwork

extern const uint8_t _binary_art0_rgb565_start[];
extern const uint8_t _binary_art1_rgb565_start[];
extern const uint8_t _binary_art2_rgb565_start[];
#define ART_W 480
#define ART_H 339

typedef struct {
    char name[32];
    uint32_t zaps;
    const uint8_t *data;   // RGB565 480x339 or NULL for a placeholder tile
    uint32_t c1, c2;       // placeholder gradient
} art_t;

static art_t arts[N_ART] = {
    {"Connected", 42, NULL, 0, 0},
    {"Summer POP 2026", 21, NULL, 0, 0},
    {"Busy People", 88, NULL, 0, 0},
    {"Artwork 04", 13, NULL, 0x2dd4bf, 0x3b8bff},
    {"Artwork 05", 7, NULL, 0xff5fa2, 0xffb86b},
    {"Artwork 06", 19, NULL, 0xa78bfa, 0xff5fa2},
    {"Artwork 07", 34, NULL, 0x34d399, 0x22d3ee},
    {"Artwork 08", 5, NULL, 0xffd400, 0xff2fa0},
};
static lv_image_dsc_t art_dsc[3];

// -------------------------------------------------------------------- state

static int sel = 0;
static int target = 0;          // 0 = artist, 1 = this artwork
static uint32_t amount = 210;
static int copies = 1;

static lv_obj_t *scr;
#define N_PAGES 4
static lv_obj_t *pages[N_PAGES];
static lv_obj_t *rail_btn[N_PAGES];
static lv_obj_t *wifi_ico_rail, *wifi_ico_set;
static lv_obj_t *kb;

// home widgets
static lv_obj_t *h_img, *h_ph, *h_name, *h_zaps, *h_count;
static lv_obj_t *h_amount, *h_seg[2], *h_target;
static lv_obj_t *h_copies, *h_total;
// viewer
static lv_obj_t *viewer, *v_img, *v_ph, *v_name, *v_zaps;
// zap list page
static lv_obj_t *zlist_zaps[N_ART];
// settings
static lv_obj_t *s_ssid, *s_pass, *s_ln, *s_zap, *s_status, *s_scan_btn, *s_scan_list, *s_saved_list;
static lv_obj_t *h_testbtn, *h_prn, *h_paper6, *h_paper3;
static bool s_test_pay;
static int s_saved_ver = -1;
static char s_saved_cur[33] = "";
static bool s_scanning;
// payment overlay
static lv_obj_t *pay;
static lv_obj_t *pay_title, *pay_msg, *pay_qr, *pay_btn, *pay_btn_lbl;
static volatile uint32_t pay_gen = 0;
static bool pay_close_removed = false;

#define C_BG1 0x101012
#define C_BG2 0x1c1c1f
#define C_CARD 0x2b2b30
#define C_TXT 0xffffff
#define C_DIM 0xa0a0a8
#define C_ORANGE1 0xffd27a
#define C_ORANGE2 0xff8a1f
#define C_PINK1 0xffb0dc
#define C_PINK2 0xe24bf0

static void refresh_all(void);

// ------------------------------------------------------------------ helpers

static lv_obj_t *plain(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = plain(parent, x, y, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_80, 0);
    lv_obj_set_style_radius(o, 22, 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, lv_color_white(), 0);
    lv_obj_set_style_border_opa(o, LV_OPA_20, 0);
    return o;
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, const char *text, uint32_t c1, uint32_t c2,
                        lv_event_cb_t cb, void *ud)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, h / 3 > 16 ? h / 3 : 16, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(c1), 0);
    lv_obj_set_style_bg_grad_color(b, lv_color_hex(c2), 0);
    lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_white(), 0);
    lv_obj_set_style_border_opa(b, LV_OPA_30, 0);
    lv_obj_set_style_transform_pivot_x(b, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(b, lv_pct(50), 0);
    lv_obj_set_style_transform_scale(b, 245, LV_STATE_PRESSED);
    lv_obj_t *l = label(b, text, &lv_font_montserrat_16, C_TXT);
    lv_obj_center(l);
    if (cb) {
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    }
    return b;
}

static void btn_text(lv_obj_t *b, const char *t) { lv_label_set_text(lv_obj_get_child(b, 0), t); }

static void show(lv_obj_t *o, bool on)
{
    if (on) {
        lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

static void set_art_image(lv_obj_t *img, lv_obj_t *ph, int i, int scale)
{
    if (arts[i].data) {
        lv_image_set_src(img, &art_dsc[i]);
        lv_image_set_scale(img, scale);
        show(img, true);
        show(ph, false);
    } else {
        lv_obj_set_style_bg_color(ph, lv_color_hex(arts[i].c1), 0);
        lv_obj_set_style_bg_grad_color(ph, lv_color_hex(arts[i].c2), 0);
        lv_obj_set_style_bg_grad_dir(ph, LV_GRAD_DIR_VER, 0);
        show(ph, true);
        show(img, false);
    }
}

static void fmt_sats(char *out, size_t n, uint32_t v)
{
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%lu", (unsigned long)v);
    size_t len = strlen(tmp), o = 0;
    for (size_t i = 0; i < len && o + 2 < n; i++) {
        if (i && (len - i) % 3 == 0) {
            out[o++] = ',';
        }
        out[o++] = tmp[i];
    }
    out[o] = 0;
}

// ----------------------------------------------------------------- keyboard

static lv_obj_t *kb_ta;

static void kb_hide(void)
{
    if (kb_ta) {
        lv_obj_remove_state(kb_ta, LV_STATE_FOCUSED);
        kb_ta = NULL;
    }
    lv_keyboard_set_textarea(kb, NULL);
    show(kb, false);
}

static void ta_focus_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target_obj(e);
    if (kb_ta && kb_ta != ta) {
        lv_obj_remove_state(kb_ta, LV_STATE_FOCUSED);
    }
    kb_ta = ta;
    lv_obj_add_state(ta, LV_STATE_FOCUSED);
    lv_keyboard_set_mode(kb, ta == h_amount ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(kb, ta);
    show(kb, true);
}

static void kb_cb(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_READY || c == LV_EVENT_CANCEL) {
        kb_hide();
        refresh_all();
    }
}

static lv_obj_t *field(lv_obj_t *parent, int x, int y, int w, const char *caption, const char *placeholder, bool pw)
{
    lv_obj_t *cap = label(parent, caption, &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(cap, x + 4, y);
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, 120);
    lv_textarea_set_placeholder_text(ta, placeholder);
    lv_textarea_set_password_mode(ta, pw);
    lv_obj_set_pos(ta, x, y + 22);
    lv_obj_set_size(ta, w, 48);
    lv_obj_set_style_bg_color(ta, lv_color_hex(0x15151a), 0);
    lv_obj_set_style_text_color(ta, lv_color_white(), 0);
    lv_obj_set_style_text_font(ta, &lv_font_montserrat_16, 0);
    lv_obj_set_style_border_color(ta, lv_color_hex(0x6a6a72), 0);
    lv_obj_set_style_radius(ta, 12, 0);
    lv_obj_add_event_cb(ta, ta_focus_cb, LV_EVENT_CLICKED, NULL);
    return ta;
}

// ---------------------------------------------------------------- navigation

static void go_page(int p)
{
    kb_hide();
    for (int i = 0; i < N_PAGES; i++) {
        show(pages[i], i == p);
        lv_obj_set_style_bg_opa(rail_btn[i], i == p ? LV_OPA_COVER : LV_OPA_40, 0);
    }
}

static void rail_cb(lv_event_t *e) { go_page((int)(intptr_t)lv_event_get_user_data(e)); }

static void art_step(int d)
{
    sel = (sel + N_ART + d) % N_ART;
    refresh_all();
}

static void prev_cb(lv_event_t *e) { art_step(-1); }
static void next_cb(lv_event_t *e) { art_step(+1); }

static uint32_t last_swipe_tick;

static void swipe_cb(lv_event_t *e)
{
    lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    last_swipe_tick = lv_tick_get();
    if (d == LV_DIR_LEFT) {
        art_step(+1);
    } else if (d == LV_DIR_RIGHT) {
        art_step(-1);
    }
}

static void viewer_open_cb(lv_event_t *e)
{
    if (last_swipe_tick && lv_tick_elaps(last_swipe_tick) < 400) {
        return;
    }
    show(viewer, true);
    refresh_all();
}

static void viewer_close_cb(lv_event_t *e) { show(viewer, false); }

// ------------------------------------------------------------------ payments

typedef struct {
    uint32_t gen;
    int kind;    // 0 artist zap, 1 artwork zap, 2 print
    int idx;
    uint32_t sats;
} pay_job_t;

static void pay_close(void)
{
    pay_gen++;
    if (pay) {
        lv_obj_delete(pay);
        pay = NULL;
    }
}

static void pay_close_cb(lv_event_t *e) { pay_close(); }

// ------------------------------------------------------------ celebration
// Confetti, a big bolt and an orange flash when a zap comes in. Everything
// lives on the top layer and removes itself after about 3.5 s.

static void anim_y(void *o, int32_t v) { lv_obj_set_y(o, v); }
static void anim_x(void *o, int32_t v) { lv_obj_set_x(o, v); }
static void anim_opa(void *o, int32_t v) { lv_obj_set_style_opa(o, v, 0); }
static void anim_scale(void *o, int32_t v) { lv_obj_set_style_transform_scale(o, v, 0); }
static void anim_rot(void *o, int32_t v) { lv_obj_set_style_transform_rotation(o, v, 0); }
static void anim_del(lv_anim_t *a) { lv_obj_delete(a->var); }

static void run(lv_obj_t *o, lv_anim_exec_xcb_t cb, int32_t from, int32_t to, uint32_t ms, uint32_t delay,
                lv_anim_path_cb_t path, bool del)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, o);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_delay(&a, delay);
    lv_anim_set_path_cb(&a, path);
    if (del) {
        lv_anim_set_completed_cb(&a, anim_del);
    }
    lv_anim_start(&a);
}

static void celebrate(void)
{
    lv_obj_t *top = lv_layer_top();
    static const uint32_t cols[] = {0xff8a1f, 0xffd27a, 0xe24bf0, 0xffb0dc, 0x4cd964, 0x3fa9ff, 0xffffff};

    // orange flash
    lv_obj_t *flash = lv_obj_create(top);
    lv_obj_remove_style_all(flash);
    lv_obj_set_size(flash, 800, 480);
    lv_obj_set_style_bg_color(flash, lv_color_hex(0xff8a1f), 0);
    lv_obj_set_style_bg_opa(flash, LV_OPA_COVER, 0);
    lv_obj_remove_flag(flash, LV_OBJ_FLAG_CLICKABLE);
    run(flash, anim_opa, 140, 0, 700, 0, lv_anim_path_ease_out, true);

    // big bolt that pops and fades
    lv_obj_t *bolt = lv_label_create(top);
    lv_label_set_text(bolt, LV_SYMBOL_CHARGE);
    lv_obj_set_style_text_font(bolt, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(bolt, lv_color_hex(0xffd27a), 0);
    lv_obj_align(bolt, LV_ALIGN_CENTER, 0, -40);
    lv_obj_update_layout(bolt);
    lv_obj_set_style_transform_pivot_x(bolt, lv_obj_get_width(bolt) / 2, 0);
    lv_obj_set_style_transform_pivot_y(bolt, lv_obj_get_height(bolt) / 2, 0);
    run(bolt, anim_scale, 128, 1400, 900, 0, lv_anim_path_overshoot, false);
    run(bolt, anim_opa, 255, 0, 600, 1500, lv_anim_path_linear, true);

    lv_obj_t *txt = lv_label_create(top);
    lv_label_set_text(txt, "ZAPPED!");
    lv_obj_set_style_text_font(txt, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(txt, lv_color_white(), 0);
    lv_obj_align(txt, LV_ALIGN_CENTER, 0, 70);
    run(txt, anim_opa, 0, 255, 300, 200, lv_anim_path_linear, false);
    run(txt, anim_opa, 255, 0, 600, 2000, lv_anim_path_linear, true);

    // confetti from the top
    for (int i = 0; i < 46; i++) {
        lv_obj_t *c = lv_obj_create(top);
        lv_obj_remove_style_all(c);
        int w = 8 + (int)(lv_rand(0, 8));
        lv_obj_set_size(c, w, w / 2 + 4);
        lv_obj_set_style_bg_color(c, lv_color_hex(cols[i % 7]), 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(c, i % 3 == 0 ? LV_RADIUS_CIRCLE : 2, 0);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
        int x0 = (int)lv_rand(0, 800);
        int drift = (int)lv_rand(0, 160) - 80;
        uint32_t delay = lv_rand(0, 600);
        uint32_t dur = 1800 + lv_rand(0, 1200);
        lv_obj_set_pos(c, x0, -20);
        run(c, anim_x, x0, x0 + drift, dur, delay, lv_anim_path_ease_in_out, false);
        run(c, anim_rot, 0, (int32_t)lv_rand(900, 3600), dur, delay, lv_anim_path_linear, false);
        run(c, anim_y, -20, 500, dur, delay, lv_anim_path_ease_in, true);
    }
}

static void pay_close_cb(lv_event_t *e);

// paper size choice on the Print card (the paper loaded in the printer)
static void paper_refresh(void)
{
    char v[4];
    cfg_get("paper", v, sizeof(v), "6");
    bool six = v[0] != '3';
    if (h_paper6) lv_obj_set_style_opa(h_paper6, six ? LV_OPA_COVER : LV_OPA_40, 0);
    if (h_paper3) lv_obj_set_style_opa(h_paper3, six ? LV_OPA_40 : LV_OPA_COVER, 0);
}

static void paper_cb(lv_event_t *e)
{
    int p = (int)(intptr_t)lv_event_get_user_data(e);
    cfg_set("paper", p == 3 ? "3" : "6");
    paper_refresh();
}

// ----------------------------------------------------------------- printer
static lv_obj_t *ps_ov, *ps_msg, *ps_btn;
static int ps_idx, ps_copies;
static bool ps_test;
static lv_obj_t *prn_ov, *prn_list, *prn_msg, *prn_find_btn;
static printer_info_t prn_found[8];
static int prn_nfound;
static bool prn_busy;

static void printer_label_refresh(void)
{
    if (!h_prn) {
        return;
    }
    printer_info_t p;
    lv_obj_t *l = lv_obj_get_child(h_prn, 0);
    if (printer_load(&p)) {
        lv_label_set_text_fmt(l, LV_SYMBOL_OK " %.22s", p.name[0] ? p.name : p.host);
    } else {
        lv_label_set_text(l, LV_SYMBOL_PLUS " Set up printer");
    }
}

typedef struct {
    int art, copies;
} print_job_t;

static void print_progress(const char *s)
{
    if (lvp_lock(-1)) {
        if (ps_ov && ps_msg) {
            lv_label_set_text(ps_msg, s);
        }
        if (prn_ov && prn_msg) {
            lv_label_set_text(prn_msg, s);
        }
        lvp_unlock();
    }
}

static void print_task(void *arg)
{
    print_job_t j = *(print_job_t *)arg;
    free(arg);
    char err[200] = "";
    bool ok = printer_print(j.art, j.copies, err, sizeof(err), print_progress);
    if (lvp_lock(-1)) {
        const char *m = ok ? LV_SYMBOL_OK " Printed! Take your photo from the printer." : err;
        if (pay && pay_msg) {
            lv_label_set_text(pay_msg, m);
        }
        if (prn_ov && prn_msg) {
            lv_label_set_text(prn_msg, m);
        }
        if (ps_ov && ps_msg) {
            lv_label_set_text(ps_msg, ok ? LV_SYMBOL_OK " Printed!\nTake your photo from the printer." : err);
            if (ps_btn) {
                show(ps_btn, !ok || ps_test);
                btn_text(ps_btn, ok ? LV_SYMBOL_IMAGE "  Print again" : LV_SYMBOL_REFRESH "  Try again");
            }
        }
        prn_busy = false;
        lvp_unlock();
    }
    vTaskDelete(NULL);
}

static void print_start(int art, int copies)
{
    print_job_t *j = malloc(sizeof(print_job_t));
    if (!j) {
        return;
    }
    j->art = art < 3 ? art : 0;
    j->copies = copies;
    prn_busy = true;
    if (xTaskCreate(print_task, "print", 8 * 1024, j, 4, NULL) != pdPASS) {
        free(j);
        prn_busy = false;
    }
}

static void prn_close_cb(lv_event_t *e)
{
    if (prn_ov) {
        lv_obj_delete(prn_ov);
        prn_ov = prn_list = prn_msg = prn_find_btn = NULL;
    }
}

typedef struct {
    int idx;
} pick_t;

static void prn_check_task(void *arg)
{
    int i = (int)(intptr_t)arg;
    char model[80] = "";
    bool jpeg = false;
    bool ok = printer_check(&prn_found[i], model, sizeof(model), &jpeg);
    if (ok) {
        printer_save(&prn_found[i]);
    }
    if (lvp_lock(-1)) {
        if (prn_msg) {
            if (!ok) {
                lv_label_set_text_fmt(prn_msg, "Could not talk to %s.", prn_found[i].host);
            } else if (jpeg) {
                lv_label_set_text_fmt(prn_msg, LV_SYMBOL_OK " Connected: %.40s\nPhotos (JPEG) supported. Formats: %.120s", model, printer_formats());
            } else {
                lv_label_set_text_fmt(prn_msg, "Connected: %.40s\nNo JPEG listed. Formats: %.120s", model, printer_formats());
            }
        }
        printer_label_refresh();
        prn_busy = false;
        lvp_unlock();
    }
    vTaskDelete(NULL);
}

static void prn_pick_cb(lv_event_t *e)
{
    if (prn_busy) {
        return;
    }
    prn_busy = true;
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    lv_label_set_text_fmt(prn_msg, "Connecting to %s...", prn_found[i].host);
    xTaskCreate(prn_check_task, "prnchk", 8 * 1024, (void *)(intptr_t)i, 4, NULL);
}

static void prn_find_task(void *arg)
{
    int n = printer_find(prn_found, 8);
    if (lvp_lock(-1)) {
        prn_nfound = n > 0 ? n : 0;
        if (prn_list) {
            lv_obj_clean(prn_list);
            for (int i = 0; i < prn_nfound; i++) {
                lv_obj_t *b = button(prn_list, 0, i * 50, 400, 44, "", 0x4a4a52, 0x24242a, prn_pick_cb, (void *)(intptr_t)i);
                lv_obj_set_size(b, lv_pct(100), 44);
                lv_obj_t *l = lv_obj_get_child(b, 0);
                lv_label_set_text_fmt(l, "%.40s   (%s)", prn_found[i].name, prn_found[i].host);
                lv_obj_align(l, LV_ALIGN_LEFT_MID, 12, 0);
            }
            lv_label_set_text(prn_msg, n < 0   ? "Search failed. Is the display on Wi-Fi?"
                                       : n == 0 ? "No printer found. Is it on and on the same Wi-Fi (2.4 GHz)?"
                                                : "Tap your printer.");
            btn_text(prn_find_btn, LV_SYMBOL_REFRESH "  Find printer");
        }
        prn_busy = false;
        lvp_unlock();
    }
    vTaskDelete(NULL);
}

static void prn_find_cb(lv_event_t *e)
{
    if (prn_busy) {
        return;
    }
    if (!net_connected()) {
        lv_label_set_text(prn_msg, "Connect the display to Wi-Fi first.");
        return;
    }
    prn_busy = true;
    btn_text(prn_find_btn, "Searching...");
    lv_label_set_text(prn_msg, "Looking for printers on this Wi-Fi...");
    xTaskCreate(prn_find_task, "prnfind", 8 * 1024, NULL, 4, NULL);
}

static void prn_test_cb(lv_event_t *e)
{
    printer_info_t p;
    if (prn_busy) {
        return;
    }
    if (!printer_load(&p)) {
        lv_label_set_text(prn_msg, "Find and tap your printer first.");
        return;
    }
    lv_label_set_text(prn_msg, "Sending a test photo...");
    print_start(sel, 1);
}

static void prn_info_task(void *arg)
{
    char *txt = malloc(3000);
    if (txt) {
        printer_diag(txt, 3000);
    }
    if (lvp_lock(-1)) {
        if (prn_list && txt) {
            lv_obj_clean(prn_list);
            lv_obj_t *l = label(prn_list, txt, &lv_font_montserrat_14, C_TXT);
            lv_obj_set_width(l, 650);
            lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
            lv_obj_set_pos(l, 4, 4);
            lv_label_set_text(prn_msg, "Printer info above (scroll). A photo of it helps with troubleshooting.");
        }
        prn_busy = false;
        lvp_unlock();
    }
    free(txt);
    vTaskDelete(NULL);
}

static void prn_info_cb(lv_event_t *e)
{
    if (prn_busy) {
        return;
    }
    prn_busy = true;
    lv_label_set_text(prn_msg, "Asking the printer...");
    xTaskCreate(prn_info_task, "prninfo", 8 * 1024, NULL, 4, NULL);
}

static void printer_open_cb(lv_event_t *e)
{
    if (prn_ov) {
        return;
    }
    kb_hide();
    prn_ov = plain(lv_layer_top(), 0, 0, 800, 480);
    lv_obj_set_style_bg_color(prn_ov, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(prn_ov, LV_OPA_90, 0);
    lv_obj_add_flag(prn_ov, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = card(prn_ov, 40, 14, 720, 452);

    lv_obj_t *h = label(panel, LV_SYMBOL_IMAGE "  Printer: Xiaomi Instant Photo Printer 1S", &lv_font_montserrat_20, C_TXT);
    lv_obj_set_pos(h, 24, 18);
    lv_obj_t *t = label(panel,
                        "1. Set the printer up once in the Xiaomi Home app, on the same 2.4 GHz Wi-Fi as this display.\n"
                        "2. Press Find printer and tap it in the list.",
                        &lv_font_montserrat_14, C_DIM);
    lv_obj_set_width(t, 660);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(t, 24, 52);

    prn_find_btn = button(panel, 24, 104, 210, 48, LV_SYMBOL_REFRESH "  Find printer", C_ORANGE1, C_ORANGE2, prn_find_cb, NULL);
    button(panel, 246, 104, 230, 48, LV_SYMBOL_IMAGE "  Print test photo", 0x55555c, 0x1a1a1d, prn_test_cb, NULL);
    button(panel, 488, 104, 208, 48, LV_SYMBOL_LIST "  Printer info", 0x55555c, 0x1a1a1d, prn_info_cb, NULL);

    prn_list = plain(panel, 24, 164, 672, 150);
    lv_obj_add_flag(prn_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(prn_list, LV_DIR_VER);

    printer_info_t p;
    prn_msg = label(panel, "", &lv_font_montserrat_16, C_TXT);
    lv_obj_set_width(prn_msg, 660);
    lv_label_set_long_mode(prn_msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(prn_msg, 24, 322);
    if (printer_load(&p)) {
        lv_label_set_text_fmt(prn_msg, "Current printer: %.40s (%s)", p.name, p.host);
    } else {
        lv_label_set_text(prn_msg, "No printer set up yet.");
    }

    button(panel, 260, 392, 200, 46, "Close", 0x55555c, 0x1a1a1d, prn_close_cb, NULL);
    button(panel, 720 - 62, 10, 52, 44, LV_SYMBOL_CLOSE, 0x55555c, 0x1a1a1d, prn_close_cb, NULL);
}

// ------------------------------------------------------------ print screen
// Opens after a paid (or test) Zap & print: preview, printer, progress.
static void ps_close_cb(lv_event_t *e)
{
    if (ps_ov) {
        lv_obj_delete(ps_ov);
        ps_ov = ps_msg = ps_btn = NULL;
    }
}

static void ps_send(void)
{
    printer_info_t p;
    if (!printer_load(&p)) {
        lv_label_set_text(ps_msg, "No printer set up yet.\nPress Set up printer, then Print.");
        btn_text(ps_btn, LV_SYMBOL_SETTINGS "  Set up printer");
        show(ps_btn, true);
        return;
    }
    if (prn_busy) {
        return;
    }
    lv_label_set_text_fmt(ps_msg, "Sending to %.30s...", p.name[0] ? p.name : p.host);
    show(ps_btn, false);
    print_start(ps_idx, ps_copies);
}

static void ps_btn_cb(lv_event_t *e)
{
    printer_info_t p;
    if (!printer_load(&p)) {
        printer_open_cb(e);
        // after setup the same button prints
        btn_text(ps_btn, LV_SYMBOL_IMAGE "  Print");
        lv_label_set_text(ps_msg, "Set up the printer, close that screen, then press Print.");
        return;
    }
    ps_send();
}

static void print_screen_open(void)
{
    if (ps_ov) {
        ps_close_cb(NULL);
    }
    pay_close();
    ps_ov = plain(lv_layer_top(), 0, 0, 800, 480);
    lv_obj_set_style_bg_color(ps_ov, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ps_ov, LV_OPA_90, 0);
    lv_obj_add_flag(ps_ov, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = card(ps_ov, 40, 14, 720, 452);

    lv_obj_t *h = label(panel, "", &lv_font_montserrat_24, C_TXT);
    lv_label_set_text_fmt(h, LV_SYMBOL_IMAGE "  Print: %s  x%d%s", arts[ps_idx].name, ps_copies, ps_test ? "  (TEST)" : "");
    lv_obj_set_pos(h, 24, 18);

    // preview as it comes out: white 6x4 photo with a small caption
    lv_obj_t *photo = lv_obj_create(panel);
    lv_obj_remove_style_all(photo);
    lv_obj_set_size(photo, 360, 240);
    lv_obj_set_pos(photo, 24, 70);
    lv_obj_set_style_bg_color(photo, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(photo, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(photo, 4, 0);
    lv_obj_set_style_shadow_width(photo, 24, 0);
    lv_obj_set_style_shadow_color(photo, lv_color_black(), 0);
    lv_obj_t *ph = plain(photo, 14, 12, 332, 200);
    lv_obj_t *img = lv_image_create(photo);
    lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_set_size(img, 332, 200);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CENTER);
    set_art_image(img, ph, ps_idx, 150);
    lv_obj_t *cap = label(photo, "", &lv_font_montserrat_14, 0x222222);
    lv_label_set_text_fmt(cap, "%s  -  BitPopArt", arts[ps_idx].name);
    lv_obj_align(cap, LV_ALIGN_BOTTOM_MID, 0, -6);

    printer_info_t p;
    lv_obj_t *pl = label(panel, "", &lv_font_montserrat_16, C_DIM);
    if (printer_load(&p)) {
        lv_label_set_text_fmt(pl, "Printer: %.30s", p.name[0] ? p.name : p.host);
    } else {
        lv_label_set_text(pl, "Printer: not set up");
    }
    lv_obj_set_width(pl, 300);
    lv_label_set_long_mode(pl, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(pl, 404, 74);
    lv_obj_t *sz = label(panel, "", &lv_font_montserrat_14, C_DIM);
    {
        char v[4];
        cfg_get("paper", v, sizeof(v), "6");
        const char *jm = printer_job_media();
        lv_label_set_text_fmt(sz, "Paper: %s inch  %s", v[0] == '3' ? "3" : "6", jm[0] ? jm : "");
    }
    lv_obj_set_pos(sz, 404, 102);

    ps_msg = label(panel, "", &lv_font_montserrat_16, C_TXT);
    lv_obj_set_width(ps_msg, 300);
    lv_label_set_long_mode(ps_msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(ps_msg, 404, 140);

    ps_btn = button(panel, 404, 270, 290, 52, LV_SYMBOL_IMAGE "  Print", C_PINK1, C_PINK2, ps_btn_cb, NULL);
    show(ps_btn, false);

    button(panel, 260, 392, 200, 46, "Done", 0x55555c, 0x1a1a1d, ps_close_cb, NULL);
    button(panel, 720 - 62, 10, 52, 44, LV_SYMBOL_CLOSE, 0x55555c, 0x1a1a1d, ps_close_cb, NULL);

    ps_send();
}

static void ps_timer_cb(lv_timer_t *t)
{
    lv_timer_delete(t);
    print_screen_open();
}

static void pay_done_ui(int kind, int idx)
{
    if (!pay) {
        return;
    }
    if (pay_close_removed) {
        lv_obj_add_event_cb(pay_btn, pay_close_cb, LV_EVENT_CLICKED, NULL);
        pay_close_removed = false;
    }
    if (kind >= 1) {
        arts[idx].zaps++;
    }
    lv_label_set_text(pay_title, "Zapped! Thank you");
    show(pay_qr, false);
    if (kind == 2) {
        lv_label_set_text(pay_msg, "Paid. Opening the print screen...");
        ps_idx = idx < N_ART ? idx : 0;
        ps_copies = copies;
        ps_test = s_test_pay;
        lv_timer_create(ps_timer_cb, 1800, NULL);
    } else {
        lv_label_set_text(pay_msg, "Payment received.");
    }
    btn_text(pay_btn, "Done");
    refresh_all();
    celebrate();
}


static void zap_status(const char *s)
{
    if (lvp_lock(-1)) {
        if (pay && pay_msg) {
            lv_label_set_text(pay_msg, s);
        }
        lvp_unlock();
    }
}

static bool still_open(void *ctx) { return pay && pay_gen == *(uint32_t *)ctx; }

static void pay_task(void *arg)
{
    pay_job_t job = *(pay_job_t *)arg;
    free(arg);
    invoice_t *inv = calloc(1, sizeof(invoice_t));
    char addr[96], comment[96];
    cfg_get("lnaddr", addr, sizeof(addr), "bitpopart@walletofsatoshi.com");
    if (job.kind == 0) {
        snprintf(comment, sizeof(comment), "ArtZapWall zap for the artist");
    } else {
        snprintf(comment, sizeof(comment), "ArtZapWall: %s%s", arts[job.idx].name, job.kind == 2 ? " (print)" : "");
    }

    bool ok = inv && net_make_invoice(addr, job.sats, comment, inv);

    if (lvp_lock(-1)) {
        if (pay && pay_gen == job.gen) {
            if (!ok) {
                lv_label_set_text(pay_title, "Could not get invoice");
                lv_label_set_text(pay_msg, inv ? inv->err : "Out of memory");
                btn_text(pay_btn, "Close");
            } else {
                // plain lowercase bolt11, no prefix: the form every wallet can read
                char *data = strdup(inv->pr);
                if (data) {
                    char *s = data;
                    if (strncasecmp(s, "lightning:", 10) == 0) {
                        s += 10;
                    }
                    for (char *c = s; *c; c++) {
                        if (*c >= 'A' && *c <= 'Z') {
                            *c += 32;
                        }
                    }
                    while (*s == ' ') {
                        s++;
                    }
                    lv_qrcode_update(pay_qr, s, strlen(s));
                    show(pay_qr, true);
                    ESP_LOGI(TAG, "invoice (%d chars): %s", (int)strlen(s), s);
                }
                free(data);
                lv_label_set_text(pay_title, "Scan with a Lightning wallet");
                if (inv->verify[0] || inv->nostr) {
                    lv_label_set_text(pay_msg, "Waiting for payment...");
                } else {
                    lv_label_set_text(pay_msg, "This wallet cannot confirm payments here.\nCheck your wallet app.");
                }
                btn_text(pay_btn, "Cancel");
            }
        }
        lvp_unlock();
    }

    // poll for the payment (LUD-21 verify) for up to 10 minutes
    if (ok && inv->verify[0]) {
        for (int i = 0; i < 200 && pay_gen == job.gen; i++) {
            vTaskDelay(pdMS_TO_TICKS(3000));
            bool settled = false;
            if (net_check_settled(inv->verify, &settled) && settled) {
                if (lvp_lock(-1)) {
                    if (pay_gen == job.gen) {
                        pay_done_ui(job.kind, job.idx);
                    }
                    lvp_unlock();
                }
                break;
            }
        }
    }
    // Nostr zap receipt: the wallet publishes it on the relays once the invoice is paid
    else if (ok && inv->nostr) {
        nostr_set_status_cb(zap_status);
        int r = nostr_wait_receipt(inv->pr, inv->zapper, inv->recipient, inv->since, 600, still_open, &job.gen);
        if (r == 1 && lvp_lock(-1)) {
            if (pay_gen == job.gen) {
                pay_done_ui(job.kind, job.idx);
            }
            lvp_unlock();
        }
    }
    free(inv);
    vTaskDelete(NULL);
}

static void start_pay(int kind, int idx, uint32_t sats)
{
    if (sats < 1) {
        return;
    }
    kb_hide();
    pay_close();
    pay_gen++;

    pay = plain(scr, 0, 0, 800, 480);
    lv_obj_set_style_bg_color(pay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(pay, LV_OPA_90, 0);
    lv_obj_t *panel = card(pay, 140, 20, 520, 440);

    char t[96], s[24];
    fmt_sats(s, sizeof(s), sats);
    if (kind == 0) {
        snprintf(t, sizeof(t), "%s sats to the artist", s);
    } else if (kind == 1) {
        snprintf(t, sizeof(t), "%s sats for %s", s, arts[idx].name);
    } else {
        snprintf(t, sizeof(t), "%s sats, print %s x%d", s, arts[idx].name, copies);
    }
    lv_obj_t *head = label(panel, t, &lv_font_montserrat_20, C_TXT);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 18);

    pay_title = label(panel, "Getting invoice...", &lv_font_montserrat_16, C_DIM);
    lv_obj_align(pay_title, LV_ALIGN_TOP_MID, 0, 52);

    pay_qr = lv_qrcode_create(panel);
    lv_qrcode_set_size(pay_qr, 250);
    lv_qrcode_set_dark_color(pay_qr, lv_color_black());
    lv_qrcode_set_light_color(pay_qr, lv_color_white());
    lv_obj_align(pay_qr, LV_ALIGN_TOP_MID, 0, 88);
    lv_obj_set_style_border_color(pay_qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(pay_qr, 6, 0);
    show(pay_qr, false);

    pay_msg = label(panel, net_connected() ? "Contacting the wallet..." : "No Wi-Fi yet. Set it up in Settings.",
                    &lv_font_montserrat_16, C_TXT);
    lv_obj_set_style_text_align(pay_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(pay_msg, LV_ALIGN_TOP_MID, 0, 350);

    pay_btn = button(panel, 160, 380, 200, 48, "Cancel", 0x55555c, 0x1a1a1d, pay_close_cb, NULL);
    pay_close_removed = false;
    button(panel, 520 - 62, 10, 52, 44, LV_SYMBOL_CLOSE, 0x55555c, 0x1a1a1d, pay_close_cb, NULL);

    if (s_test_pay) {
        // test mode: no invoice, go straight to the paid result
        lv_label_set_text(head, "TEST print (no sats)");
        pay_done_ui(kind, idx);
        arts[idx].zaps--;
        refresh_all();
        lv_label_set_text(pay_msg, "Test mode: nothing was paid.\nOpening the print screen...");
        return;
    }
    pay_job_t *j = malloc(sizeof(pay_job_t));
    j->gen = pay_gen;
    j->kind = kind;
    j->idx = idx;
    j->sats = sats;
    xTaskCreate(pay_task, "pay", 16 * 1024, j, 4, NULL);
}

static void zap_btn_cb(lv_event_t *e) { start_pay(target, sel, amount); }
static void zap_art_viewer_cb(lv_event_t *e) { start_pay(1, sel, amount); }
static void print_btn_cb(lv_event_t *e) { start_pay(2, sel, (uint32_t)PRICE_PRINT * copies); }

// -------------------------------------------------------------- home actions

static void seg_cb(lv_event_t *e)
{
    target = (int)(intptr_t)lv_event_get_user_data(e);
    refresh_all();
}

static void chip_cb(lv_event_t *e)
{
    amount = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    kb_hide();
    refresh_all();
}

static void amount_changed_cb(lv_event_t *e)
{
    const char *t = lv_textarea_get_text(h_amount);
    amount = (uint32_t)strtoul(t, NULL, 10);
}

static void copies_cb(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    copies += d;
    if (copies < 1) {
        copies = 1;
    }
    if (copies > 10) {
        copies = 10;
    }
    refresh_all();
}

// ----------------------------------------------------------------- settings

static void save_cb(lv_event_t *e)
{
    kb_hide();
    cfg_set("lnaddr", lv_textarea_get_text(s_ln));
    cfg_set("zapurl", lv_textarea_get_text(s_zap));
    net_wifi_apply(lv_textarea_get_text(s_ssid), lv_textarea_get_text(s_pass));
}

static void ap_pick_cb(lv_event_t *e)
{
    const char *name = lv_event_get_user_data(e);
    lv_textarea_set_text(s_ssid, name);
    lv_textarea_set_text(s_pass, "");
    lv_obj_send_event(s_pass, LV_EVENT_CLICKED, NULL);
}

static void scan_task(void *arg)
{
    net_ap_t *aps = calloc(16, sizeof(net_ap_t));
    int n = aps ? net_scan(aps, 16) : -1;
    if (lvp_lock(-1)) {
        lv_obj_clean(s_scan_list);
        if (n <= 0) {
            lv_obj_t *l = label(s_scan_list, n < 0 ? "Scan failed. Try again." : "No networks found.", &lv_font_montserrat_16, C_DIM);
            lv_obj_set_pos(l, 8, 8);
        }
        for (int i = 0; i < n; i++) {
            lv_obj_t *b = button(s_scan_list, 0, 0, 660, 44, "", 0x4a4a52, 0x24242a, ap_pick_cb, NULL);
            lv_obj_set_pos(b, 0, i * 50);
            lv_obj_set_size(b, lv_pct(100), 44);
            lv_obj_t *l = lv_obj_get_child(b, 0);
            const char *bars = aps[i].rssi > -60 ? "|||" : aps[i].rssi > -75 ? "||" : "|";
            lv_label_set_text_fmt(l, "%s%s    %s", aps[i].secure ? "* " : "", aps[i].ssid, bars);
            lv_obj_align(l, LV_ALIGN_LEFT_MID, 12, 0);
            // the callback gets a stable copy of the name
            char *copy = strdup(aps[i].ssid);
            lv_obj_remove_event_cb(b, ap_pick_cb);
            lv_obj_add_event_cb(b, ap_pick_cb, LV_EVENT_CLICKED, copy);
        }
        btn_text(s_scan_btn, LV_SYMBOL_REFRESH "  Scan");
        s_scanning = false;
        lvp_unlock();
    }
    free(aps);
    vTaskDelete(NULL);
}

static void scan_cb(lv_event_t *e)
{
    if (s_scanning) {
        return;
    }
    s_scanning = true;
    btn_text(s_scan_btn, "Scanning...");
    lv_obj_clean(s_scan_list);
    xTaskCreate(scan_task, "scan", 6 * 1024, NULL, 4, NULL);
}

// ---------------------------------------------------------- saved Wi-Fi
static void saved_pick_cb(lv_event_t *e)
{
    const char *ssid = lv_event_get_user_data(e);
    if (net_known_connect(ssid)) {
        lv_textarea_set_text(s_ssid, ssid);
        lv_textarea_set_text(s_pass, "");
    }
}

static void saved_forget_cb(lv_event_t *e)
{
    const char *ssid = lv_event_get_user_data(e);
    net_known_forget(ssid);
}

static void free_ud_cb(lv_event_t *e) { free(lv_event_get_user_data(e)); }

static void refresh_saved(void)
{
    if (!s_saved_list) {
        return;
    }
    char names[8][33];
    int n = net_known_list(names, 8);
    char cur[33];
    net_current_ssid(cur, sizeof(cur));
    s_saved_ver = net_known_version();
    snprintf(s_saved_cur, sizeof(s_saved_cur), "%s", cur);
    lv_obj_clean(s_saved_list);
    if (n == 0) {
        lv_obj_t *l = label(s_saved_list, "None yet. Each network that connects is saved here.", &lv_font_montserrat_14, C_DIM);
        lv_obj_set_width(l, 320);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_pos(l, 8, 8);
        return;
    }
    for (int i = 0; i < n; i++) {
        bool on = strcmp(names[i], cur) == 0;
        char *a = strdup(names[i]), *b = strdup(names[i]);
        lv_obj_t *row = button(s_saved_list, 0, i * 50, 272, 44, "", on ? 0x2f7a43 : 0x4a4a52, on ? 0x1d4a29 : 0x24242a,
                               saved_pick_cb, a);
        lv_obj_add_event_cb(row, free_ud_cb, LV_EVENT_DELETE, a);
        lv_obj_t *l = lv_obj_get_child(row, 0);
        lv_label_set_text_fmt(l, "%s%s", on ? LV_SYMBOL_OK "  " : "", names[i]);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 12, 0);
        lv_obj_t *x = button(s_saved_list, 280, i * 50, 52, 44, LV_SYMBOL_TRASH, 0x4a4a52, 0x24242a, saved_forget_cb, b);
        lv_obj_add_event_cb(x, free_ud_cb, LV_EVENT_DELETE, b);
    }
}

// ------------------------------------------------------------ test mode
static bool test_mode(void)
{
    char v[4];
    cfg_get("testmode", v, sizeof(v), "0");
    return v[0] == '1';
}

static void test_switch_cb(lv_event_t *e)
{
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    cfg_set("testmode", on ? "1" : "0");
    if (h_testbtn) {
        show(h_testbtn, on);
    }
}

static void test_paid_cb(lv_event_t *e)
{
    // the real Zap & print flow, but for 21 sats in total
    start_pay(2, sel, 21);
}

static void test_print_cb(lv_event_t *e)
{
    s_test_pay = true;
    start_pay(2, sel, (uint32_t)PRICE_PRINT * copies);
    s_test_pay = false;
}

static void status_timer_cb(lv_timer_t *t)
{
    if (s_status) {
        lv_label_set_text(s_status, net_status());
    }
    {
        char cur[33];
        net_current_ssid(cur, sizeof(cur));
        if (net_known_version() != s_saved_ver || strcmp(cur, s_saved_cur) != 0) {
            refresh_saved();
        }
    }
    uint32_t col = net_connected() ? 0x4cd964 : 0x6a6a72;
    if (wifi_ico_rail) {
        lv_obj_set_style_text_color(wifi_ico_rail, lv_color_hex(col), 0);
    }
    if (wifi_ico_set) {
        lv_obj_set_style_text_color(wifi_ico_set, lv_color_hex(col), 0);
    }
}

// -------------------------------------------------------------------- refresh

static void refresh_all(void)
{
    char buf[64], num[24];

    // home art card
    set_art_image(h_img, h_ph, sel, 106);
    lv_label_set_text(h_name, arts[sel].name);
    snprintf(buf, sizeof(buf), LV_SYMBOL_CHARGE " %lu zaps", (unsigned long)arts[sel].zaps);
    lv_label_set_text(h_zaps, buf);
    snprintf(buf, sizeof(buf), "%d / %d", sel + 1, N_ART);
    lv_label_set_text(h_count, buf);

    // zap card
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_bg_opa(h_seg[i], i == target ? LV_OPA_COVER : LV_OPA_30, 0);
    }
    if (target == 0) {
        snprintf(buf, sizeof(buf), "to the artist");
    } else {
        snprintf(buf, sizeof(buf), "to %s", arts[sel].name);
    }
    lv_label_set_text(h_target, buf);
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)amount);
    lv_textarea_set_text(h_amount, buf);

    // print card
    snprintf(buf, sizeof(buf), "%d", copies);
    lv_label_set_text(h_copies, buf);
    fmt_sats(num, sizeof(num), (uint32_t)PRICE_PRINT * copies);
    snprintf(buf, sizeof(buf), "%s sats", num);
    lv_label_set_text(h_total, buf);

    // viewer
    set_art_image(v_img, v_ph, sel, 302);
    lv_label_set_text(v_name, arts[sel].name);
    snprintf(buf, sizeof(buf), LV_SYMBOL_CHARGE " %lu zaps", (unsigned long)arts[sel].zaps);
    lv_label_set_text(v_zaps, buf);

    // zap list
    for (int i = 0; i < N_ART; i++) {
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)arts[i].zaps);
        lv_label_set_text(zlist_zaps[i], buf);
    }
}

// ------------------------------------------------------------------- builders

static void beamer_open_cb(lv_event_t *e);
static void refresh_saved(void);
static bool test_mode(void);
static void test_switch_cb(lv_event_t *e);
static void test_print_cb(lv_event_t *e);
static void test_paid_cb(lv_event_t *e);

static void build_rail(void)
{
    lv_obj_t *rail = plain(scr, 0, 0, 84, 480);
    lv_obj_set_style_bg_color(rail, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(rail, LV_OPA_50, 0);

    lv_obj_t *logo = label(rail, LV_SYMBOL_CHARGE, &lv_font_montserrat_32, C_ORANGE1);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_t *wall = label(rail, "ZAPWALL", &lv_font_montserrat_14, C_DIM);
    lv_obj_align(wall, LV_ALIGN_TOP_MID, 0, 56);

    wifi_ico_rail = label(rail, LV_SYMBOL_WIFI, &lv_font_montserrat_16, C_DIM);
    lv_obj_align(wifi_ico_rail, LV_ALIGN_TOP_MID, 0, 74);

    const char *icons[N_PAGES] = {LV_SYMBOL_IMAGE, LV_SYMBOL_LIST, LV_SYMBOL_SETTINGS, LV_SYMBOL_EDIT};
    const char *names[N_PAGES] = {"ART", "ZAPS", "SET", "ARTIST"};
    for (int i = 0; i < N_PAGES; i++) {
        lv_obj_t *b = button(rail, 10, 96 + i * 76, 64, 68, "", 0x6a6a72, 0x2a2a2e, rail_cb, (void *)(intptr_t)i);
        lv_obj_t *l = lv_obj_get_child(b, 0);
        lv_label_set_text_fmt(l, "%s\n%s", icons[i], names[i]);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        rail_btn[i] = b;
    }
    lv_obj_t *bb = button(rail, 10, 96 + N_PAGES * 76, 64, 68, "", 0x6a6a72, 0x2a2a2e, beamer_open_cb, NULL);
    lv_obj_t *bl = lv_obj_get_child(bb, 0);
    lv_label_set_text(bl, LV_SYMBOL_VIDEO "\nBEAMER");
    lv_obj_set_style_text_align(bl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(bl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_opa(bb, LV_OPA_40, 0);
}

static void build_home(lv_obj_t *p)
{
    const int cw = 222, ch = 456, gap = 12, top = 12;

    // ---- art card
    lv_obj_t *a = card(p, gap, top, cw, ch);
    lv_obj_add_event_cb(a, swipe_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_t *t = label(a, "LATEST ART", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(t, 16, 14);
    lv_obj_t *box = plain(a, 11, 44, 198, 140);
    lv_obj_set_style_radius(box, 14, 0);
    lv_obj_set_style_clip_corner(box, true, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(box, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(box, viewer_open_cb, LV_EVENT_CLICKED, NULL);
    h_ph = plain(box, 0, 0, 198, 140);
    lv_obj_remove_flag(h_ph, LV_OBJ_FLAG_CLICKABLE);
    h_img = lv_image_create(box);
    lv_obj_center(h_img);
    lv_obj_add_flag(h_img, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(h_img, LV_OBJ_FLAG_GESTURE_BUBBLE);

    h_name = label(a, "", &lv_font_montserrat_20, C_TXT);
    lv_obj_align(h_name, LV_ALIGN_TOP_MID, 0, 200);
    h_zaps = label(a, "", &lv_font_montserrat_16, C_ORANGE1);
    lv_obj_align(h_zaps, LV_ALIGN_TOP_MID, 0, 232);
    lv_obj_t *hint = label(a, "Tap the art to view it", &lv_font_montserrat_14, C_DIM);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 268);
    h_count = label(a, "", &lv_font_montserrat_16, C_DIM);
    lv_obj_align(h_count, LV_ALIGN_BOTTOM_MID, 0, -26);
    lv_obj_t *pb = button(a, 14, ch - 86, 72, 56, LV_SYMBOL_LEFT, 0x55555c, 0x1a1a1d, prev_cb, NULL);
    (void)pb;
    lv_obj_t *nb = button(a, cw - 14 - 72, ch - 86, 72, 56, LV_SYMBOL_RIGHT, 0x55555c, 0x1a1a1d, next_cb, NULL);
    (void)nb;

    // ---- zap card
    lv_obj_t *z = card(p, gap * 2 + cw, top, cw, ch);
    t = label(z, "ZAP", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(t, 16, 14);
    h_seg[0] = button(z, 11, 40, 98, 44, "Artist", 0x6a6a72, 0x2a2a2e, seg_cb, (void *)(intptr_t)0);
    h_seg[1] = button(z, 113, 40, 98, 44, "Art", 0x6a6a72, 0x2a2a2e, seg_cb, (void *)(intptr_t)1);
    h_target = label(z, "", &lv_font_montserrat_14, C_DIM);
    lv_obj_align(h_target, LV_ALIGN_TOP_MID, 0, 94);

    h_amount = lv_textarea_create(z);
    lv_textarea_set_one_line(h_amount, true);
    lv_textarea_set_accepted_chars(h_amount, "0123456789");
    lv_textarea_set_max_length(h_amount, 8);
    lv_obj_set_pos(h_amount, 11, 120);
    lv_obj_set_size(h_amount, 198, 62);
    lv_obj_set_style_text_font(h_amount, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_align(h_amount, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(h_amount, lv_color_white(), 0);
    lv_obj_set_style_bg_color(h_amount, lv_color_hex(0x15151a), 0);
    lv_obj_set_style_border_color(h_amount, lv_color_hex(C_ORANGE2), 0);
    lv_obj_set_style_radius(h_amount, 16, 0);
    lv_obj_add_event_cb(h_amount, ta_focus_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(h_amount, amount_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);
    t = label(z, "sats  (tap the number to edit)", &lv_font_montserrat_14, C_DIM);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 188);

    static const uint32_t chips[4] = {21, 210, 2100, 21000};
    for (int i = 0; i < 4; i++) {
        char s[16];
        snprintf(s, sizeof(s), "%lu", (unsigned long)chips[i]);
        lv_obj_t *c = button(z, 11 + (i % 2) * 102, 220 + (i / 2) * 50, 96, 42, s, 0x55555c, 0x1a1a1d, chip_cb,
                             (void *)(uintptr_t)chips[i]);
        (void)c;
    }

    lv_obj_t *zb = button(z, 71, 330, 80, 80, LV_SYMBOL_CHARGE, C_ORANGE1, C_ORANGE2, zap_btn_cb, NULL);
    lv_obj_set_style_radius(zb, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(zb, 0), &lv_font_montserrat_32, 0);
    lv_obj_set_style_shadow_width(zb, 30, 0);
    lv_obj_set_style_shadow_color(zb, lv_color_hex(C_ORANGE2), 0);
    lv_obj_set_style_shadow_opa(zb, LV_OPA_60, 0);
    t = label(z, "Tap to zap", &lv_font_montserrat_16, C_TXT);
    lv_obj_align(t, LV_ALIGN_BOTTOM_MID, 0, -14);

    // ---- print card
    lv_obj_t *pr = card(p, gap * 3 + cw * 2, top, cw, ch);
    t = label(pr, "PRINT", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(t, 16, 14);
    h_prn = button(pr, 14, 38, cw - 28, 40, "", 0x3a3a40, 0x202024, printer_open_cb, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(h_prn, 0), &lv_font_montserrat_16, 0);
    printer_label_refresh();
    h_paper6 = button(pr, 14, 86, (cw - 36) / 2, 36, "6 inch", 0x55555c, 0x1a1a1d, paper_cb, (void *)(intptr_t)6);
    h_paper3 = button(pr, 22 + (cw - 36) / 2, 86, (cw - 36) / 2, 36, "3 inch", 0x55555c, 0x1a1a1d, paper_cb, (void *)(intptr_t)3);
    lv_obj_set_style_text_font(lv_obj_get_child(h_paper6, 0), &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(h_paper3, 0), &lv_font_montserrat_14, 0);
    paper_refresh();
    t = label(pr, "Copies", &lv_font_montserrat_14, C_DIM);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 140);
    button(pr, 14, 164, 60, 52, "-", 0x55555c, 0x1a1a1d, copies_cb, (void *)(intptr_t)-1);
    h_copies = label(pr, "1", &lv_font_montserrat_32, C_TXT);
    lv_obj_align(h_copies, LV_ALIGN_TOP_MID, 0, 170);
    button(pr, cw - 14 - 60, 164, 60, 52, "+", 0x55555c, 0x1a1a1d, copies_cb, (void *)(intptr_t)1);
    t = label(pr, "Total", &lv_font_montserrat_14, C_DIM);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 250);
    h_total = label(pr, "", &lv_font_montserrat_24, C_ORANGE1);
    lv_obj_align(h_total, LV_ALIGN_TOP_MID, 0, 274);
    button(pr, 14, ch - 74, cw - 28, 56, "Zap & print", C_PINK1, C_PINK2, print_btn_cb, NULL);
    // test mode: a free test print and a cheap paid one (21 sats, real payment)
    h_testbtn = plain(pr, 14, ch - 116, cw - 28, 36);
    lv_obj_t *tb1 = button(h_testbtn, 0, 0, (cw - 34) / 2, 36, "Test (free)", 0x55555c, 0x1a1a1d, test_print_cb, NULL);
    lv_obj_t *tb2 = button(h_testbtn, (cw - 34) / 2 + 6, 0, (cw - 34) / 2, 36, "Test 21 sats", C_ORANGE1, C_ORANGE2, test_paid_cb, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(tb1, 0), &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(tb2, 0), &lv_font_montserrat_14, 0);
    show(h_testbtn, test_mode());
}

static void zrow_cb(lv_event_t *e)
{
    sel = (int)(intptr_t)lv_event_get_user_data(e);
    target = 1;
    go_page(0);
    refresh_all();
}

static void build_zaps(lv_obj_t *p)
{
    lv_obj_t *t = label(p, "Zap dashboard", &lv_font_montserrat_24, C_TXT);
    lv_obj_set_pos(t, 20, 16);
    lv_obj_t *s = label(p, "Tap an artwork to zap it", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(s, 22, 50);
    for (int i = 0; i < N_ART; i++) {
        int col = i % 2, row = i / 2;
        lv_obj_t *r = card(p, 12 + col * 352, 82 + row * 96, 340, 86);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, zrow_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *n = label(r, arts[i].name, &lv_font_montserrat_20, C_TXT);
        lv_obj_align(n, LV_ALIGN_LEFT_MID, 18, -12);
        lv_obj_t *h = label(r, "Zap this artwork", &lv_font_montserrat_14, C_DIM);
        lv_obj_align(h, LV_ALIGN_LEFT_MID, 18, 16);
        zlist_zaps[i] = label(r, "0", &lv_font_montserrat_32, C_ORANGE1);
        lv_obj_align(zlist_zaps[i], LV_ALIGN_RIGHT_MID, -18, 0);
    }
}

static void build_settings(lv_obj_t *p)
{
    lv_obj_t *t = label(p, "Settings", &lv_font_montserrat_24, C_TXT);
    lv_obj_set_pos(t, 20, 12);
    lv_obj_t *fw = label(p, "Firmware v" FW_VERSION, &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(fw, 540, 18);
    lv_obj_t *tm = label(p, "Test mode", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(tm, 236, 18);
    lv_obj_t *sw = lv_switch_create(p);
    lv_obj_set_size(sw, 56, 28);
    lv_obj_set_pos(sw, 320, 12);
    lv_obj_set_style_bg_color(sw, lv_color_hex(C_ORANGE1), LV_PART_INDICATOR | LV_STATE_CHECKED);
    if (test_mode()) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(sw, test_switch_cb, LV_EVENT_VALUE_CHANGED, NULL);
    wifi_ico_set = label(p, LV_SYMBOL_WIFI, &lv_font_montserrat_24, C_DIM);
    lv_obj_set_pos(wifi_ico_set, 140, 12);
    char v[100];

    s_ssid = field(p, 16, 48, 340, "Wi-Fi name", "Network", false);
    s_pass = field(p, 366, 48, 340, "Wi-Fi password", "Password", true);
    s_ln = field(p, 16, 128, 340, "Lightning address for zaps", "name@wallet.com", false);
    s_zap = field(p, 366, 128, 340, "Zapper URL", "https://bitpopart.com/zapper", false);

    cfg_get("ssid", v, sizeof(v), "");
    lv_textarea_set_text(s_ssid, v);
    cfg_get("pass", v, sizeof(v), "");
    lv_textarea_set_text(s_pass, v);
    cfg_get("lnaddr", v, sizeof(v), "bitpopart@walletofsatoshi.com");
    lv_textarea_set_text(s_ln, v);
    cfg_get("zapurl", v, sizeof(v), "https://bitpopart.com/zapper");
    lv_textarea_set_text(s_zap, v);

    button(p, 16, 210, 220, 52, "Save and connect", C_ORANGE1, C_ORANGE2, save_cb, NULL);
    s_scan_btn = button(p, 246, 210, 130, 52, LV_SYMBOL_REFRESH "  Scan", 0x55555c, 0x1a1a1d, scan_cb, NULL);
    button(p, 386, 210, 150, 52, LV_SYMBOL_IMAGE "  Printer", 0x55555c, 0x1a1a1d, printer_open_cb, NULL);
    s_status = label(p, net_status(), &lv_font_montserrat_14, C_DIM);
    lv_obj_set_width(s_status, 170);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(s_status, 546, 216);
    lv_obj_t *sl = label(p, "Saved Wi-Fi (tap to switch)", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(sl, 20, 272);
    s_saved_list = plain(p, 16, 294, 340, 176);
    lv_obj_set_scroll_dir(s_saved_list, LV_DIR_VER);
    lv_obj_add_flag(s_saved_list, LV_OBJ_FLAG_SCROLLABLE);
    refresh_saved();
    lv_obj_t *nl = label(p, "Nearby (press Scan, tap one)", &lv_font_montserrat_14, C_DIM);
    lv_obj_set_pos(nl, 372, 272);
    s_scan_list = plain(p, 366, 294, 340, 176);
    lv_obj_set_scroll_dir(s_scan_list, LV_DIR_VER);
    lv_obj_add_flag(s_scan_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_timer_create(status_timer_cb, 1000, NULL);
}

static const char *ARTIST_BIO =
    "I have drawn since childhood and never stopped, because it is what I love most. After 8 years of art school "
    "(4 in graphic and media design, 4 in animation and film), my cartoon style still shows in my graphic designs "
    "and animations. Most of my work starts as vector art in Adobe Illustrator. Lately I sketch on the iPad with "
    "Procreate, and I still use pencil and paper.\n\n"
    "Around 2020 I wanted to tell stories, not only draw cartoons. I started drawing simple human-like outline "
    "figures, made of just lines and colors. A friend's sticker machine printed the outlines and brought them to "
    "life. My style grew into pop art and I named it BitPopArt. People often think of Keith Haring. That was never "
    "my intention, but every artist reminds someone of something, and that is fine. The style makes me happy and "
    "fits on bags, T-shirts and my camper van, where I did my first Art Tour in 2022/23.\n\n"
    "The B stands for Bits and Bytes. As life gets more digital, I explore the freedom that still exists in the "
    "digital space, and how new technology can expand or limit it. Real freedom, I believe, exists offline. Can we "
    "escape the matrix, or are we here to learn from it?\n\n"
    "After art school I started traveling and never stopped. I have visited over 88 countries and call myself a "
    "world citizen with Frisian (Dutch) roots. My art is inspired by my travels, by cultures, and most of all by "
    "people: how we behave, how we see the world, and how unique and unpredictable we are.";

static void build_artist(lv_obj_t *p)
{
    lv_obj_t *t = label(p, "Artist", &lv_font_montserrat_24, C_TXT);
    lv_obj_set_pos(t, 20, 12);
    lv_obj_t *n = label(p, "Johannes Oppewal  -  BitPopArt", &lv_font_montserrat_16, C_ORANGE1);
    lv_obj_set_pos(n, 20, 48);

    lv_obj_t *box = plain(p, 12, 80, 692, 388);
    lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    lv_obj_t *bio = label(box, ARTIST_BIO, &lv_font_montserrat_16, C_TXT);
    lv_obj_set_width(bio, 660);
    lv_label_set_long_mode(bio, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(bio, 8, 0);
}

// ------------------------------------------------------------------ beamer
// The board has no video output, so a beamer (or Chromecast, smart TV, laptop)
// opens a web page instead: art slideshow, zap QR and the same celebration.
#define BEAMER_URL "https://bitpopart.com/zapartwall-app/beamer.html"
static lv_obj_t *beamer_ov;
static lv_obj_t *usb_btn, *usb_msg;

static void beamer_close_cb(lv_event_t *e)
{
    if (beamer_ov) {
        lv_obj_delete(beamer_ov);
        beamer_ov = NULL;
        usb_btn = usb_msg = NULL;
    }
}


static void usb_task(void *arg)
{
    esp_err_t err = usbdrive_start();
    if (lvp_lock(-1)) {
        if (beamer_ov && usb_msg) {
            if (err == ESP_OK) {
                lv_label_set_text(usb_msg, LV_SYMBOL_OK " USB drive ready. Open USB / Photos on the beamer.\n"
                                                        "Restart the display to use updates again.");
                btn_text(usb_btn, LV_SYMBOL_USB "  USB drive on");
            } else if (err == ESP_ERR_NOT_FOUND) {
                lv_label_set_text(usb_msg, "Needs a Full install once (new storage area).");
            } else {
                lv_label_set_text_fmt(usb_msg, "USB drive failed: %s", esp_err_to_name(err));
            }
        }
        lvp_unlock();
    }
    vTaskDelete(NULL);
}

static void usb_start_cb(lv_event_t *e)
{
    if (usbdrive_running()) {
        return;
    }
    lv_label_set_text(usb_msg, "Copying the art to the drive...");
    xTaskCreate(usb_task, "usbdrv", 6 * 1024, NULL, 4, NULL);
}

static void beamer_open_cb(lv_event_t *e)
{
    if (beamer_ov) {
        return;
    }
    beamer_ov = plain(lv_layer_top(), 0, 0, 800, 480);
    lv_obj_set_style_bg_color(beamer_ov, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(beamer_ov, LV_OPA_90, 0);
    lv_obj_add_flag(beamer_ov, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = card(beamer_ov, 40, 14, 720, 452);

    lv_obj_t *h = label(panel, LV_SYMBOL_VIDEO "  Show it on a beamer", &lv_font_montserrat_24, C_TXT);
    lv_obj_set_pos(h, 24, 16);

    // left: smart beamer with Wi-Fi and a browser
    lv_obj_t *l1 = label(panel, "Smart beamer (Wi-Fi)", &lv_font_montserrat_20, C_ORANGE1);
    lv_obj_set_pos(l1, 24, 62);
    lv_obj_t *qr = lv_qrcode_create(panel);
    lv_qrcode_set_size(qr, 170);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_obj_set_style_border_color(qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(qr, 5, 0);
    lv_qrcode_update(qr, BEAMER_URL, strlen(BEAMER_URL));
    lv_obj_set_pos(qr, 24, 98);
    lv_obj_t *t1 = label(panel,
                         "Open this page in the beamer's browser, a Chromecast or a laptop. Art, zap QR and live "
                         "celebrations.\nbitpopart.com/zapartwall-app/beamer.html",
                         &lv_font_montserrat_14, C_DIM);
    lv_obj_set_width(t1, 310);
    lv_label_set_long_mode(t1, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(t1, 24, 284);

    // right: any beamer with a USB port
    lv_obj_t *l2 = label(panel, "Any beamer with USB", &lv_font_montserrat_20, C_ORANGE1);
    lv_obj_set_pos(l2, 370, 62);
    lv_obj_t *t2 = label(panel,
                         "1. Connect the display's USB port to the beamer's USB port.\n"
                         "2. Press Start USB drive.\n"
                         "3. On the beamer open USB / Media / Photos and start the slideshow.",
                         &lv_font_montserrat_16, C_TXT);
    lv_obj_set_width(t2, 320);
    lv_label_set_long_mode(t2, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(t2, 370, 98);
    usb_btn = button(panel, 370, 262, 320, 52, usbdrive_running() ? LV_SYMBOL_USB "  USB drive on" : LV_SYMBOL_USB "  Start USB drive",
                     0xffd27a, 0xff8a1f, usb_start_cb, NULL);
    usb_msg = label(panel, usbdrive_running() ? "USB drive is on until the next restart." : "Art + a zap QR card, as photos.",
                    &lv_font_montserrat_14, C_DIM);
    lv_obj_set_width(usb_msg, 320);
    lv_label_set_long_mode(usb_msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(usb_msg, 370, 322);

    button(panel, 260, 392, 200, 46, "Close", 0x55555c, 0x1a1a1d, beamer_close_cb, NULL);
    button(panel, 720 - 62, 10, 52, 44, LV_SYMBOL_CLOSE, 0x55555c, 0x1a1a1d, beamer_close_cb, NULL);
}

static void build_viewer(void)
{
    viewer = plain(scr, 0, 0, 800, 480);
    lv_obj_set_style_bg_color(viewer, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(viewer, LV_OPA_COVER, 0);
    lv_obj_add_flag(viewer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(viewer, swipe_cb, LV_EVENT_GESTURE, NULL);

    v_ph = plain(viewer, 0, 0, 566, 400);
    lv_obj_set_style_radius(v_ph, 12, 0);
    lv_obj_align(v_ph, LV_ALIGN_CENTER, 0, -20);
    v_img = lv_image_create(viewer);
    lv_obj_align(v_img, LV_ALIGN_CENTER, 0, -20);
    lv_obj_add_flag(v_img, LV_OBJ_FLAG_GESTURE_BUBBLE);

    button(viewer, 10, 190, 64, 100, LV_SYMBOL_LEFT, 0x55555c, 0x1a1a1d, prev_cb, NULL);
    button(viewer, 726, 190, 64, 100, LV_SYMBOL_RIGHT, 0x55555c, 0x1a1a1d, next_cb, NULL);
    button(viewer, 736, 10, 54, 54, LV_SYMBOL_CLOSE, 0x55555c, 0x1a1a1d, viewer_close_cb, NULL);

    v_name = label(viewer, "", &lv_font_montserrat_20, C_TXT);
    lv_obj_set_pos(v_name, 24, 434);
    v_zaps = label(viewer, "", &lv_font_montserrat_16, C_ORANGE1);
    lv_obj_set_pos(v_zaps, 24, 458);
    button(viewer, 470, 428, 150, 46, LV_SYMBOL_CHARGE " Zap", C_ORANGE1, C_ORANGE2, zap_art_viewer_cb, NULL);
    button(viewer, 630, 428, 160, 46, "Zap & print", C_PINK1, C_PINK2, print_btn_cb, NULL);
    show(viewer, false);
}

void ui_start(void)
{
    // artwork image descriptors
    const uint8_t *src[3] = {_binary_art0_rgb565_start, _binary_art1_rgb565_start, _binary_art2_rgb565_start};
    for (int i = 0; i < 3; i++) {
        art_dsc[i].header.magic = LV_IMAGE_HEADER_MAGIC;
        art_dsc[i].header.cf = LV_COLOR_FORMAT_RGB565;
        art_dsc[i].header.w = ART_W;
        art_dsc[i].header.h = ART_H;
        art_dsc[i].header.stride = ART_W * 2;
        art_dsc[i].data_size = ART_W * ART_H * 2;
        art_dsc[i].data = src[i];
        arts[i].data = src[i];
    }

    scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG1), 0);
    lv_obj_set_style_bg_grad_color(scr, lv_color_hex(C_BG2), 0);
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    build_rail();
    for (int i = 0; i < N_PAGES; i++) {
        pages[i] = plain(scr, 84, 0, 716, 480);
    }
    build_home(pages[0]);
    build_zaps(pages[1]);
    build_settings(pages[2]);
    build_artist(pages[3]);
    build_viewer();

    kb = lv_keyboard_create(lv_layer_top());
    lv_obj_set_size(kb, 800, 230);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(kb, kb_cb, LV_EVENT_ALL, NULL);
    show(kb, false);

    go_page(0);
    refresh_all();
    ESP_LOGI(TAG, "UI ready");
}
