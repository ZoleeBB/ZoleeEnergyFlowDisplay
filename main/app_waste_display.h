#pragma once
#include "app_waste_calendar.h"

#define APP_WASTE_DISPLAY_NAME 96U
#define APP_WASTE_WIRE_SIZE 392U

typedef struct {
    bool enabled, visible, stale, manual;
    uint64_t last_sync;
    app_waste_summary_t summary;
    char town[APP_WASTE_DISPLAY_NAME], street[APP_WASTE_DISPLAY_NAME], district[APP_WASTE_DISPLAY_NAME];
} app_waste_display_t;

/* A szövegek UTF-8 határon rövidülnek a BLE-kerethez. */
void app_waste_display_name(char out[APP_WASTE_DISPLAY_NAME], const char *name);
void app_waste_display_publish(const app_waste_display_t *snapshot);
void app_waste_display_get(app_waste_display_t *snapshot);
void app_waste_display_clear(void);
/* Külön GATT karakterisztika, régi firmware-rel kompatibilis. */
bool app_waste_wire_encode(const app_waste_display_t *snapshot, uint8_t out[APP_WASTE_WIRE_SIZE]);
bool app_waste_wire_decode(const uint8_t *data, unsigned size, app_waste_display_t *out);
