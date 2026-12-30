#pragma once
#include "app_config.h"
#include "app_waste_display.h"
#include "app_waste_provider.h"

void app_waste_runtime_init(const app_config_t *config);
void app_waste_runtime_tick(void);
/* Az OTA worker csak aktív naptárnál ébred periodikusan. */
bool app_waste_runtime_poll_needed(void);
bool app_waste_runtime_request(void);
bool app_waste_runtime_busy(void);
unsigned app_waste_runtime_catalog_year(void);
app_waste_result_t app_waste_runtime_locations(app_waste_location_level_t level,
    const app_waste_place_t *place, app_waste_location_fn emit, void *context);
