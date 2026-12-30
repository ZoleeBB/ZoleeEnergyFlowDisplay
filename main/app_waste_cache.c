#include "app_waste_cache.h"

#include <string.h>

#define HEADER_V1 24U
#define HEADER_V2 28U
#define MIN_SYNC UINT64_C(946684800) /* 2000-01-01 UTC */
#define MAX_SYNC UINT64_C(253402300799) /* 9999-12-31 UTC */

static bool sync_valid(uint64_t stamp)
{
    return stamp >= MIN_SYNC && stamp <= MAX_SYNC;
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void put16(uint8_t *p, unsigned value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static uint64_t get64(const uint8_t *p, unsigned length)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < length; ++i) value |= (uint64_t)p[i] << (8 * i);
    return value;
}

static void put64(uint8_t *p, uint64_t value, unsigned length)
{
    for (unsigned i = 0; i < length; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static uint32_t crc32(const uint8_t *p, size_t size)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1U) ? UINT32_C(0xedb88320) : 0U);
        }
    }
    return ~crc;
}

static size_t names(const char *provider, const app_waste_place_t *place,
                    const char *fields[4], size_t lengths[4], size_t header_size)
{
    if (!provider || !place || !place->town || !*provider || !*place->town) return 0;
    fields[0] = provider;
    fields[1] = place->town;
    fields[2] = place->street ? place->street : "";
    fields[3] = place->district ? place->district : "";
    size_t total = header_size + sizeof(((app_waste_year_t *)0)->days) + 4;
    for (unsigned i = 0; i < 4; ++i) {
        size_t limit = i == 0 ? APP_WASTE_PROVIDER_ID_MAX : APP_WASTE_MAX_NAME;
        size_t n = 0;
        while (n < limit && fields[i][n]) ++n;
        if (n == limit) return 0;
        lengths[i] = n;
        total += n;
    }
    return total;
}

size_t app_waste_cache_encode(const char *provider, const app_waste_place_t *place,
                              const app_waste_year_t *year, uint64_t last_sync,
                              uint8_t *buffer, size_t capacity)
{
    if (!buffer || !app_waste_year_valid(year) || !sync_valid(last_sync)) return 0;
    const char *fields[4];
    size_t lengths[4];
    bool extended = year->supported || year->first_day || year->last_day;
    size_t header_size = extended ? HEADER_V2 : HEADER_V1;
    size_t size = names(provider, place, fields, lengths, header_size);
    if (!size || size > capacity) return 0;
    memcpy(buffer, "ZWCA", 4);
    buffer[4] = extended ? 2 : 1;
    buffer[5] = year->supported;
    put16(buffer + 6, year->year);
    put64(buffer + 8, last_sync, 8);
    size_t position = header_size;
    for (unsigned i = 0; i < 4; ++i) {
        put16(buffer + 16 + 2 * i, (unsigned)lengths[i]);
        memcpy(buffer + position, fields[i], lengths[i]);
        position += lengths[i];
    }
    if (extended) {
        put16(buffer + 24, year->first_day);
        put16(buffer + 26, year->last_day);
    }
    memcpy(buffer + position, year->days, sizeof year->days);
    position += sizeof year->days;
    put64(buffer + position, crc32(buffer, position), 4);
    return size;
}

bool app_waste_cache_decode(const char *provider, const app_waste_place_t *place,
                            unsigned expected_year, const uint8_t *buffer, size_t size,
                            app_waste_year_t *year, uint64_t *last_sync)
{
    if (!buffer || !year || !last_sync || size < HEADER_V1 + 366 + 4 ||
        size > APP_WASTE_CACHE_MAX || memcmp(buffer, "ZWCA", 4) || (buffer[4] != 1 && buffer[4] != 2) || (buffer[4] == 1 && buffer[5]) ||
        expected_year < 2000 || expected_year > 9999 || get16(buffer + 6) != expected_year ||
        crc32(buffer, size - 4) != get64(buffer + size - 4, 4)) return false;
    uint64_t stamp = get64(buffer + 8, 8);
    if (!sync_valid(stamp)) return false;
    const char *fields[4];
    size_t lengths[4];
    size_t header_size = buffer[4] == 2 ? HEADER_V2 : HEADER_V1;
    if (names(provider, place, fields, lengths, header_size) != size) return false;
    size_t position = header_size;
    for (unsigned i = 0; i < 4; ++i) {
        if (get16(buffer + 16 + 2 * i) != lengths[i] ||
            memcmp(buffer + position, fields[i], lengths[i])) return false;
        position += lengths[i];
    }
    app_waste_year_t candidate = {.year = (uint16_t)expected_year};
    if (buffer[4] == 2) {
        candidate.supported = buffer[5];
        candidate.first_day = get16(buffer + 24);
        candidate.last_day = get16(buffer + 26);
    }
    memcpy(candidate.days, buffer + position, sizeof candidate.days);
    if (!app_waste_year_valid(&candidate)) return false;
    *year = candidate;
    *last_sync = stamp;
    return true;
}

bool app_waste_cache_stale(uint64_t now, uint64_t last_sync)
{
    return sync_valid(now) && sync_valid(last_sync) && now >= last_sync &&
           now - last_sync >= APP_WASTE_STALE_SECONDS;
}

bool app_waste_refresh_due(bool enabled, bool foreground_busy, bool forced,
                           uint64_t now, app_waste_date_t day, unsigned minute,
                           bool has_current_cache, const app_waste_refresh_state_t *state)
{
    if (!enabled || foreground_busy || !sync_valid(now) || !app_waste_date_valid(day) || minute >= 1440)
        return false;
    if (forced || !state || !sync_valid(state->last_attempt)) return true;
    /* Órakorrekció ne indítson nagyszámú, egymás utáni lekérést. */
    if (now < state->last_attempt) return false;
    if (!state->success || !has_current_cache) return now - state->last_attempt >= APP_WASTE_RETRY_SECONDS;
    return day != state->attempt_day && minute >= APP_WASTE_REFRESH_MINUTE;
}
