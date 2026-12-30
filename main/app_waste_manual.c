#include "app_waste_manual.h"
#include <string.h>

static unsigned year_days(unsigned year)
{
    return app_waste_date_valid(year * 10000U + 229U) ? 366U : 365U;
}

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (i * 8));
}

static uint32_t crc32(const uint8_t *p, size_t size)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1U) ? UINT32_C(0xedb88320) : 0U);
    }
    return ~crc;
}

void app_waste_manual_init(app_waste_manual_t *data, unsigned year)
{
    memset(data, 0, sizeof *data);
    data->supported = APP_WASTE_LEGACY_ALL;
    data->years[0].year = (uint16_t)year;
    data->years[1].year = (uint16_t)(year + 1);
}

void app_waste_manual_rebase(app_waste_manual_t *data, unsigned year)
{
    if (data->years[0].year == year) return;
    if (data->years[1].year == year) {
        data->years[0] = data->years[1];
    } else {
        memset(&data->years[0], 0, sizeof data->years[0]);
        data->years[0].year = (uint16_t)year;
    }
    memset(&data->years[1], 0, sizeof data->years[1]);
    data->years[1].year = (uint16_t)(year + 1);
}

static bool valid_year(unsigned year)
{
    return year >= 2000 && year <= 9998;
}

bool app_waste_manual_encode(const app_waste_manual_t *data, uint8_t *bytes, size_t size)
{
    if (!data || !bytes || size != APP_WASTE_MANUAL_SIZE || !data->supported ||
        !valid_year(data->years[0].year) || data->years[1].year != data->years[0].year + 1U)
        return false;
    memset(bytes, 0, size);
    memcpy(bytes, "ZWCM", 4);
    bytes[4] = 1;
    bytes[5] = data->supported;
    write32(bytes + 8, data->revision);
    for (unsigned y = 0; y < 2; ++y) {
        const app_waste_manual_year_t *year = &data->years[y];
        uint8_t *p = bytes + 12 + y * APP_WASTE_MANUAL_YEAR_SIZE;
        p[0] = (uint8_t)year->year;
        p[1] = (uint8_t)(year->year >> 8);
        p[2] = year->ready ? 1 : 0;
        unsigned limit = year_days(year->year);
        for (unsigned plane = 0; plane < APP_WASTE_MANUAL_PLANES; ++plane) {
            for (unsigned day = 0; day < APP_WASTE_MANUAL_DAYS; ++day) {
                uint8_t mask = year->days[plane][day];
                if (mask && (!year->ready || day >= limit)) return false;
                p[4 + plane * APP_WASTE_MANUAL_DAYS + day] = mask;
            }
        }
        for (unsigned i = 0; i < APP_WASTE_MANUAL_RULES; ++i) {
            if (!year->ready && year->rules[i]) return false;
            p[4 + sizeof year->days + i] = year->rules[i];
        }
    }
    write32(bytes + size - 4, crc32(bytes, size - 4));
    return true;
}

bool app_waste_manual_decode(const uint8_t *bytes, size_t size, app_waste_manual_t *data)
{
    if (!bytes || !data || size != APP_WASTE_MANUAL_SIZE || memcmp(bytes, "ZWCM", 4) ||
        bytes[4] != 1 || !bytes[5] || bytes[6] || bytes[7] ||
        read32(bytes + size - 4) != crc32(bytes, size - 4)) return false;
    unsigned first = bytes[12] | ((unsigned)bytes[13] << 8);
    if (!valid_year(first)) return false;
    /* Minden mezőt ellenőrzünk, mielőtt a hívó állapotát módosítanánk. */
    for (unsigned y = 0; y < 2; ++y) {
        const uint8_t *p = bytes + 12 + y * APP_WASTE_MANUAL_YEAR_SIZE;
        unsigned year = p[0] | ((unsigned)p[1] << 8);
        if (year != first + y || p[2] > 1 || p[3]) return false;
        unsigned limit = year_days(year);
        for (unsigned plane = 0; plane < APP_WASTE_MANUAL_PLANES; ++plane) {
            for (unsigned day = 0; day < APP_WASTE_MANUAL_DAYS; ++day)
                if ((!p[2] || day >= limit) && p[4 + plane * APP_WASTE_MANUAL_DAYS + day])
                    return false;
        }
        if (!p[2])
            for (unsigned i = 0; i < APP_WASTE_MANUAL_RULES; ++i)
                if (p[4 + APP_WASTE_MANUAL_PLANES * APP_WASTE_MANUAL_DAYS + i]) return false;
    }
    memset(data, 0, sizeof *data);
    data->supported = bytes[5];
    data->revision = read32(bytes + 8);
    for (unsigned y = 0; y < 2; ++y) {
        const uint8_t *p = bytes + 12 + y * APP_WASTE_MANUAL_YEAR_SIZE;
        data->years[y].year = (uint16_t)(first + y);
        data->years[y].ready = p[2] != 0;
        memcpy(data->years[y].days, p + 4, sizeof data->years[y].days);
        memcpy(data->years[y].rules, p + 4 + sizeof data->years[y].days, sizeof data->years[y].rules);
    }
    return true;
}

void app_waste_manual_summary_year(const app_waste_manual_year_t *source, uint8_t supported,
                                  app_waste_year_t *out)
{
    memset(out, 0, sizeof *out);
    if (!source || !source->ready || !supported) return;
    out->year = source->year;
    out->supported = supported;
    for (unsigned day = 0; day < APP_WASTE_MANUAL_DAYS; ++day) {
        uint8_t mask = 0;
        for (unsigned plane = 0; plane < APP_WASTE_MANUAL_PLANES; ++plane)
            mask |= source->days[plane][day];
        out->days[day] = mask & supported;
    }
}
