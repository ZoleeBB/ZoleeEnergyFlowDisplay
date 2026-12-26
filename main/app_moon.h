#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Az események UTC másodpercek. A helyi naptári napot a Master rögzíti,
 * mert a Slave csak a pillanatnyi UTC-eltolást ismeri. */
typedef struct {
    int64_t stamp, rise, set, full, next_new;
    float fraction, angle, km, altitude, azimuth;
    bool waxing, located, above;
    int16_t minutes[4], days[4];
} app_moon_t;

void app_moon_update(app_moon_t *m, int64_t utc, bool located, double lat, double lon);
int app_moon_size(float km);
void app_moon_pixels(uint32_t *pixels, int size, const app_moon_t *m);
