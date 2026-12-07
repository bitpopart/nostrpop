// ArtZapWall firmware for the Waveshare ESP32-S3-Touch-LCD-7 (800x480).
// Panel, touch and backlight bring-up come from Waveshare's official example.
#include "esp_log.h"
#include "lvgl_port.h"
#include "net.h"
#include "ui.h"
#include "waveshare_rgb_lcd_port.h"

static const char *TAG = "zapartwall";

void app_main(void)
{
    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_touch_handle_t touch = NULL;

    ESP_ERROR_CHECK(waveshare_esp32_s3_rgb_lcd_init(&panel, &touch));
    ESP_ERROR_CHECK(waveshare_rgb_lcd_backlight_on());

    lvp_init(panel, touch);
    net_init();

    ESP_LOGI(TAG, "Building ArtZapWall UI");
    if (lvp_lock(-1)) {
        ui_start();
        lvp_unlock();
    }
}
