#pragma once

#include "app_waste_provider.h"

#define APP_WASTE_PROVIDER_ID_MAX 32U
#define APP_WASTE_CACHE_MAX (24U + APP_WASTE_PROVIDER_ID_MAX + 3U * APP_WASTE_MAX_NAME + 366U + 4U)
#define APP_WASTE_STALE_SECONDS (7U * 24U * 60U * 60U)
#define APP_WASTE_RETRY_SECONDS (3U * 60U * 60U)
#define APP_WASTE_REFRESH_MINUTE 180U

/* Kis, verziózott, CRC32-vel védett helyi állomány; a teljes helyszín az
 * állományhoz kötött. A hívó végzi az atomi SD-cserét, zárat és staginget. */
size_t app_waste_cache_encode(const char *provider, const app_waste_place_t *place,
                              const app_waste_year_t *year, uint64_t last_sync,
                              uint8_t *buffer, size_t capacity);
bool app_waste_cache_decode(const char *provider, const app_waste_place_t *place,
                            unsigned expected_year, const uint8_t *buffer, size_t size,
                            app_waste_year_t *year, uint64_t *last_sync);

/* A rendszer UTC idejét csak szinkronizált óra esetén adja át a hívó. */
bool app_waste_cache_stale(uint64_t now, uint64_t last_sync);

typedef struct {
    uint64_t last_attempt;
    app_waste_date_t attempt_day;
    bool success;
} app_waste_refresh_state_t;

/* A kényszerített webes frissítés sem előzheti meg az OTA-/sablonmunkát. */
bool app_waste_refresh_due(bool enabled, bool foreground_busy, bool forced,
                           uint64_t now, app_waste_date_t day, unsigned minute,
                           bool has_current_cache, const app_waste_refresh_state_t *state);
