#pragma once
#include <stdbool.h>
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

// Starts LVGL (display, touch, tick and the handler task).
void lvp_init(esp_lcd_panel_handle_t panel, esp_lcd_touch_handle_t touch);

// LVGL is not thread safe: hold this lock around every lv_* call made outside the LVGL task.
bool lvp_lock(int timeout_ms);   // timeout_ms < 0 waits forever
void lvp_unlock(void);

#ifdef __cplusplus
}
#endif
