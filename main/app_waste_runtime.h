#pragma once
#include "app_config.h"
#include "app_waste_display.h"
#include "app_waste_provider.h"
#include "app_waste_manual.h"

void app_waste_runtime_init(const app_config_t *config);
void app_waste_runtime_tick(void);
/* Az OTA worker csak aktív naptárnál ébred periodikusan. */
bool app_waste_runtime_poll_needed(void);
bool app_waste_runtime_request(void);
bool app_waste_runtime_busy(void);
unsigned app_waste_runtime_catalog_year(void);
app_waste_result_t app_waste_runtime_locations(app_waste_location_level_t level,
    const app_waste_place_t *place, app_waste_location_fn emit, void *context);

/* A külön helyi naptár nem függ az aktív szolgáltatótól. A két év és a
 * revízió mindig az eszköz szinkronizált helyi idejéhez igazodik. */
typedef enum {
    APP_WASTE_MANUAL_OK = 0,
    APP_WASTE_MANUAL_BUSY,
    APP_WASTE_MANUAL_INVALID,
    APP_WASTE_MANUAL_CONFLICT,
    APP_WASTE_MANUAL_STORAGE,
} app_waste_manual_result_t;
app_waste_manual_result_t app_waste_runtime_manual_get(uint8_t *bytes, size_t size);
app_waste_manual_result_t app_waste_runtime_manual_save(const uint8_t *bytes, size_t size,
                                                       uint32_t *revision);
