#include "usbdrive.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_partition.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"
#include "wear_levelling.h"

static const char *TAG = "usbdrive";
static bool s_running = false;

#define SLIDE(n)                                                         \
    extern const uint8_t slide##n##_start[] asm("_binary_slide" #n "_jpg_start"); \
    extern const uint8_t slide##n##_end[] asm("_binary_slide" #n "_jpg_end");
SLIDE(1)
SLIDE(2)
SLIDE(3)
SLIDE(4)

typedef struct {
    const char *name;
    const uint8_t *start, *end;
} slide_t;

static bool write_file(const char *path, const uint8_t *data, size_t len)
{
    struct stat st;
    if (stat(path, &st) == 0 && st.st_size == (off_t)len) {
        return true;  // already there
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        ESP_LOGE(TAG, "cannot write %s", path);
        return false;
    }
    size_t w = fwrite(data, 1, len, f);
    fclose(f);
    return w == len;
}

bool usbdrive_running(void) { return s_running; }

esp_err_t usbdrive_start(void)
{
    if (s_running) {
        return ESP_OK;
    }
    const esp_partition_t *part =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "storage");
    if (!part) {
        ESP_LOGE(TAG, "no storage partition (needs a Full install once)");
        return ESP_ERR_NOT_FOUND;
    }
    wl_handle_t wl = WL_INVALID_HANDLE;
    esp_err_t err = wl_mount(part, &wl);
    if (err != ESP_OK) {
        return err;
    }

    tinyusb_msc_storage_config_t cfg = {
        .medium.wl_handle = wl,
        .mount_point = TINYUSB_MSC_STORAGE_MOUNT_APP,
        .fat_fs = {
            .base_path = (char *)"/usb",
            .config.max_files = 4,
            .format_flags = 0,
        },
    };
    tinyusb_msc_storage_handle_t st = NULL;
    err = tinyusb_msc_new_storage_spiflash(&cfg, &st);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "storage: %s", esp_err_to_name(err));
        return err;
    }

    const slide_t slides[] = {
        {"/usb/1 Connected.jpg", slide1_start, slide1_end},
        {"/usb/2 Summer POP 2026.jpg", slide2_start, slide2_end},
        {"/usb/3 Busy People.jpg", slide3_start, slide3_end},
        {"/usb/4 Zap the artist.jpg", slide4_start, slide4_end},
    };
    for (size_t i = 0; i < sizeof(slides) / sizeof(slides[0]); i++) {
        write_file(slides[i].name, slides[i].start, slides[i].end - slides[i].start);
    }

    // hand the drive to the USB host (the beamer)
    err = tinyusb_msc_set_storage_mount_point(st, TINYUSB_MSC_STORAGE_MOUNT_USB);
    if (err != ESP_OK) {
        return err;
    }
    tinyusb_config_t tcfg = TINYUSB_DEFAULT_CONFIG();
    err = tinyusb_driver_install(&tcfg);
    if (err == ESP_OK) {
        s_running = true;
        ESP_LOGI(TAG, "USB drive running");
    }
    return err;
}
