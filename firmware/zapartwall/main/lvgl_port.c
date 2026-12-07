// Minimal LVGL 9 port for the Waveshare RGB panel + GT911 touch.
#include "lvgl_port.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

#define H_RES 800
#define V_RES 480
#define BUF_LINES 40

static const char *TAG = "lvp";
static SemaphoreHandle_t s_mtx;
static esp_lcd_panel_handle_t s_panel;
static esp_lcd_touch_handle_t s_touch;

bool lvp_lock(int timeout_ms)
{
    TickType_t t = timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_mtx, t) == pdTRUE;
}

void lvp_unlock(void) { xSemaphoreGiveRecursive(s_mtx); }

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    esp_lcd_panel_draw_bitmap(s_panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, px_map);
    lv_display_flush_ready(disp);
}

static void touch_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    uint16_t x[1] = {0}, y[1] = {0};
    uint8_t n = 0;
    esp_lcd_touch_read_data(s_touch);
    bool pressed = esp_lcd_touch_get_coordinates(s_touch, x, y, NULL, &n, 1);
    if (pressed && n > 0) {
        data->point.x = x[0];
        data->point.y = y[0];
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void tick_cb(void *arg) { lv_tick_inc(2); }

static void lvgl_task(void *arg)
{
    for (;;) {
        lvp_lock(-1);
        uint32_t wait = lv_timer_handler();
        lvp_unlock();
        if (wait < 5) {
            wait = 5;
        }
        if (wait > 30) {
            wait = 30;
        }
        vTaskDelay(pdMS_TO_TICKS(wait));
    }
}

void lvp_init(esp_lcd_panel_handle_t panel, esp_lcd_touch_handle_t touch)
{
    s_panel = panel;
    s_touch = touch;
    s_mtx = xSemaphoreCreateRecursiveMutex();

    lv_init();

    lv_display_t *disp = lv_display_create(H_RES, V_RES);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    size_t bytes = H_RES * BUF_LINES * 2;
    void *b1 = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
    void *b2 = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
    if (!b1 || !b2) {
        ESP_LOGE(TAG, "no memory for draw buffers");
        return;
    }
    lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush_cb);

    if (touch) {
        lv_indev_t *indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, touch_cb);
        lv_indev_set_display(indev, disp);
    }

    const esp_timer_create_args_t targs = {.callback = tick_cb, .name = "lvgl_tick"};
    esp_timer_handle_t timer;
    ESP_ERROR_CHECK(esp_timer_create(&targs, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, 2000));

    xTaskCreatePinnedToCore(lvgl_task, "lvgl", 12 * 1024, NULL, 3, NULL, 1);
}
