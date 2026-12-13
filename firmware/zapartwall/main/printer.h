#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char name[64];  // as the printer announces itself
    char host[40];  // IPv4 address
    uint16_t port;
    char path[48];  // IPP resource path, usually "ipp/print"
} printer_info_t;

// Looks for IPP (AirPrint/Mopria) printers on the Wi-Fi network. Blocking, ~4 s.
int printer_find(printer_info_t *out, int max);
// Asks the printer for its model and whether it takes JPEG photos.
bool printer_check(const printer_info_t *p, char *model, size_t mcap, bool *jpeg_ok);
bool printer_load(printer_info_t *p);
void printer_save(const printer_info_t *p);
// Prints artwork 0..2 as a 6x4 inch photo. Blocking.
// status() gets progress lines while the printer works on the job.
bool printer_print(int art, int copies, char *err, size_t ecap, void (*status)(const char *));
// Photo formats the last checked printer listed.
const char *printer_formats(void);

// Paper the printer reports as loaded (e.g. jpn_hagaki_100x148mm).
const char *printer_media(void);
// Human-readable dump of what the printer reports, for troubleshooting.
void printer_diag(char *out, size_t cap);
// Paper the next print will use (from the 6/3 inch choice in settings).
const char *printer_job_media(void);
