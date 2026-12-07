#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Build the whole ArtZapWall UI. Call with the LVGL lock held.
void ui_start(void);

#ifdef __cplusplus
}
#endif
