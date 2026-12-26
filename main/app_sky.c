/* A megjelenítő feladat LVGL-záron kívül készíti a perces pillanatképet.
 * A BLE host csak a rövid másolást végzi, sosem keres kelési időt. */
#include "app_sky.h"
#include "app_inverter.h"
#include "app_inverter_solar.h"
#include "freertos/FreeRTOS.h"
#include <time.h>

static portMUX_TYPE sky_lock = portMUX_INITIALIZER_UNLOCKED;
static app_moon_t current;
static app_solar_position_t local_sun;
static bool sun_ready;
static int local_minute = -1;

void app_sky_get(app_moon_t *out)
{
    portENTER_CRITICAL(&sky_lock);
    *out = current;
    portEXIT_CRITICAL(&sky_lock);
}

void app_sky_publish(const app_moon_t *moon)
{
    portENTER_CRITICAL(&sky_lock);
    current = *moon;
    portEXIT_CRITICAL(&sky_lock);
}

void app_sky_tick(void)
{
    static time_t last;
    static double old_lat, old_lon;
    time_t now = time(NULL);
    if (now/60 == last/60) return;
    last = now;
    double lat = 0, lon = 0;
    bool located = app_location_get(&lat, &lon);
    app_solar_position_t sun = {0};
    bool available = located && app_inverter_solar(now, lat, lon, &sun);
    struct tm tm;
    int minute = localtime_r(&now, &tm) ? tm.tm_hour*60 + tm.tm_min : -1;
    app_moon_t moon;
    app_sky_get(&moon);
    if (old_lat != lat || old_lon != lon) moon = (app_moon_t){0};
    old_lat = lat;
    old_lon = lon;
    app_moon_update(&moon, now, located, lat, lon);
    portENTER_CRITICAL(&sky_lock);
    current = moon;
    local_sun = sun;
    sun_ready = available;
    local_minute = minute;
    portEXIT_CRITICAL(&sky_lock);
}

void app_sky_apply(app_energy_sample_t *s, bool standalone_valid)
{
    portENTER_CRITICAL(&sky_lock);
    app_solar_position_t sun = local_sun;
    bool ready = sun_ready;
    int minute = local_minute;
    portEXIT_CRITICAL(&sky_lock);
    bool external = s->sun_position_valid;
    if (!external && ready) {
        s->sun_position_valid = true;
        s->sun_azimuth_deg = sun.azimuth;
        s->sun_altitude_deg = sun.altitude;
        s->sunrise_minute = sun.rise_minute;
        s->sunset_minute = sun.set_minute;
    }
    if (s->night_valid || standalone_valid) return;
    int rise = s->sunrise_minute, set = s->sunset_minute;
    if (external && minute >= 0 && rise >= 0 && set >= 0 && rise < 1440 && set < 1440 && rise != set)
        s->night_mode = (minute - rise + 1440)%1440 >= (set - rise + 1440)%1440;
    else if (ready)
        s->night_mode = sun.night;
}
