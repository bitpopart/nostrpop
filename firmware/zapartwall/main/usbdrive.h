#pragma once
#include <stdbool.h>
#include "esp_err.h"

// Turns the board's USB port into a USB stick with the art slides, for beamers
// that play photos from USB. Runs until the next restart (updates need a restart).
esp_err_t usbdrive_start(void);
bool usbdrive_running(void);
