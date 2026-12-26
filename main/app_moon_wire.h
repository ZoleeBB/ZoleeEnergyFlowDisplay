#pragma once
#include "app_moon.h"
#include <math.h>
#include <string.h>

/* Mindkét P4 little-endian. Fix méretű v1, a szerkezet paddingje nélkül.
 * A végén megismételt időbélyeggel elvetjük a percfordulón kevert olvasást. */
#define MOON_BYTES 64
static inline void moon_encode(const app_moon_t *m, uint8_t *data)
{
    uint32_t words[6] = {m->stamp, m->rise, m->set, m->full, m->next_new, m->stamp};
    float values[5] = {m->fraction, m->angle, m->km, m->altitude, m->azimuth};
    memset(data, 0, MOON_BYTES);
    data[0] = 1;
    data[1] = m->located | (m->above << 1) | (m->waxing << 2);
    memcpy(data + 4, words, 20);
    memcpy(data + 24, values, 20);
    memcpy(data + 44, m->minutes, 8);
    memcpy(data + 52, m->days, 8);
    memcpy(data + 60, words + 5, 4);
}

static inline bool moon_decode(const uint8_t *data, app_moon_t *m)
{
    uint32_t words[5];
    float v[5];
    memcpy(words, data + 4, 20);
    memcpy(v, data + 24, 20);
    if (data[0] != 1 || data[1] > 7 || memcmp(data + 4, data + 60, 4) ||
        words[0] < 946684800 || words[3] < words[0] || words[4] < words[0] ||
        !(v[0] >= 0 && v[0] <= 1 && fabsf(v[1]) <= 7 && v[2] >= 340000 &&
          v[2] <= 430000 && fabsf(v[3]) <= 90 && v[4] >= 0 && v[4] <= 360)) return false;
    *m = (app_moon_t){
        .stamp = words[0], .rise = words[1], .set = words[2],
        .full = words[3], .next_new = words[4], .fraction = v[0], .angle = v[1],
        .km = v[2], .altitude = v[3], .azimuth = v[4],
        .located = (data[1] & 1) != 0, .above = (data[1] & 2) != 0, .waxing = (data[1] & 4) != 0
    };
    memcpy(m->minutes, data + 44, 8);
    memcpy(m->days, data + 52, 8);
    for (int i = 0; i < 4; ++i)
        if (m->minutes[i] < 0 || m->minutes[i] >= 1440 || m->days[i] < -4 || m->days[i] > 32)
            return false;
    return true;
}
