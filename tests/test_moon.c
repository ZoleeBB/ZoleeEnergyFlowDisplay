/* Valós csillagászati számítások és adatforrásváltás rögzített idővel. */
#include "app_moon_wire.h"
#include "app_sky.h"
#include "app_payload.h"
#include "app_inverter_solar.h"
#include "freertos/semphr.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int64_t mono = 1;
static time_t clock_now = 1767225600;
time_t __wrap_time(time_t *p)
{
    if (p) *p = clock_now;
    return clock_now;
}
int64_t esp_timer_get_time(void) { return mono; }
SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    return &mutex;
}
int xSemaphoreTake(SemaphoreHandle_t mutex, unsigned wait)
{
    (void)wait;
    return !pthread_mutex_lock(mutex);
}
int xSemaphoreGive(SemaphoreHandle_t mutex) { return !pthread_mutex_unlock(mutex); }
bool app_location_get(double *lat, double *lon)
{
    *lat = 47.4979;
    *lon = 19.04;
    return true;
}
bool app_inverter_solar(int64_t utc, double lat, double lon, app_solar_position_t *sun)
{
    (void)utc;
    (void)lat;
    (void)lon;
    *sun = (app_solar_position_t){.rise_minute = 450, .set_minute = 960, .night = true};
    return true;
}

static void test_sources(void)
{
    app_config_t cfg;
    char error[128];
    const char valid[] = "{\"DataReceptMode\":\"http\",\"wifi\":{\"ssid\":\"test\"},\"time\":{\"latitude\":0,\"longitude\":0}}";
    assert(app_config_parse_json(valid, strlen(valid), &cfg, error, sizeof error) == ESP_OK);
    assert(cfg.time.location_valid);
    const char partial[] = "{\"DataReceptMode\":\"http\",\"wifi\":{\"ssid\":\"test\"},\"time\":{\"latitude\":0}}";
    assert(app_config_parse_json(partial, strlen(partial), &cfg, error, sizeof error) != ESP_OK);
    const char data[] = "{\"PowerGrid\":1,\"PowerBat\":0,\"PowerPV\":0,\"SocBat\":80,\"PowerFull\":1,"
                        "\"Temperature\":null,\"WindSpeed\":null,\"HasSunRadiation\":null,\"HasPrecipitation\":null,\"Status\":1}";
    app_energy_sample_t s;
    assert(app_payload_parse(data, strlen(data), &s, error, sizeof error) == ESP_OK);
    assert(!s.night_valid);
    app_sky_tick();
    app_sky_apply(&s, false);
    assert(s.night_mode && s.sunrise_minute == 450);
    app_state_init();
    app_state_set_data_mode(APP_DATA_MQTT);
    s.night_mode = false;
    s.night_valid = true;
    s.sunrise_minute = 400;
    app_state_set_sample(&s);
    app_state_set_sample(&(app_energy_sample_t){0});
    mono += 59999999;
    assert(app_state_get_sample(&s));
    app_sky_apply(&s, false);
    assert(!s.night_mode && s.sunrise_minute == 400);
    ++mono;
    assert(app_state_get_sample(&s));
    app_sky_apply(&s, false);
    assert(s.night_mode && s.sunrise_minute == 450);
    s.sunrise_minute = 20;
    app_sky_apply(&s, false);
    assert(!s.night_mode);
    s.night_valid = s.night_mode = true;
    app_state_set_sample(&s);
    assert(app_state_get_sample(&s));
    app_sky_apply(&s, false);
    assert(s.night_mode && s.sunrise_minute == 20);
    s.night_mode = false;
    s.received_monotonic_us = 91000;
    app_state_refresh_sky(&s);
    assert(app_state_get_sample(&s) && !s.night_mode && s.received_monotonic_us != 91000);
    app_state_set_energy_flow_disabled(true, false);
    app_state_standalone_signal(true, true);
    app_state_standalone_signal(false, false);
    app_runtime_state_t rt;
    app_state_get_runtime(&rt);
    assert(rt.standalone_valid && rt.standalone_night);
    mono += 60000000;
    app_state_standalone_signal(false, false);
    app_state_get_runtime(&rt);
    assert(!rt.standalone_valid);
}

int main(void)
{
    setenv("TZ", "Europe/Budapest", 1);
    tzset();
    app_moon_t m = {0}, copy;
    /* Budapest, 2026. január 1. és 2., timeanddate helyi táblázat.
     * UTC fázisidők január 3. 10:02 és január 18. 19:51. */
    app_moon_update(&m, clock_now, true, 47.4979, 19.04);
    assert(m.above && m.days[0] == -1 && m.days[1] == 0);
    assert(abs(m.minutes[1] - 342) <= 3);
    assert(llabs(m.full - 1767434520) < 180 && llabs(m.next_new - 1768765860) < 180);
    assert(m.waxing && m.fraction > .90 && m.fraction < .93);
    app_moon_t boundary = m;
    app_moon_update(&boundary, m.full, true, 47.4979, 19.04);
    assert(boundary.full > m.full + 28*86400);
    uint8_t bytes[MOON_BYTES];
    moon_encode(&m, bytes);
    assert(moon_decode(bytes, &copy) && copy.rise == m.rise && copy.angle == m.angle);
    bytes[60] ^= 1;
    assert(!moon_decode(bytes, &copy));
    app_moon_update(&m, clock_now + 8*3600, true, 47.4979, 19.04);
    assert(!m.above && m.days[0] == 0 && m.days[1] == 1);
    assert(abs(m.minutes[0] - 812) <= 3 && abs(m.minutes[1] - 418) <= 3);
    assert(app_moon_size(356400) == 48 && app_moon_size(406700) == 32);
    uint32_t pixels[48*48];
    for (int n = 32; n <= 48; ++n) {
        app_moon_pixels(pixels, n, &m);
        assert(!pixels[0] && (pixels[(n/2)*n+n/2] >> 24) == 255);
    }
    app_moon_update(&m, clock_now, false, 0, 0);
    assert(!m.located && !m.rise && !m.set && m.full && m.next_new);
    moon_encode(&m, bytes);
    assert(moon_decode(bytes, &copy) && !copy.located && !copy.rise && copy.full == m.full);
    for (int hour = 0; hour < 365*24; ++hour) {
        int64_t utc = clock_now + hour*3600;
        app_moon_update(&m, utc, true, 47.4979, 19.04);
        assert(m.rise && m.set > m.rise && m.set > utc && m.above == (m.rise <= utc));
        assert(m.full > utc && m.next_new > utc && m.fraction >= 0 && m.fraction <= 1);
        moon_encode(&m, bytes);
        assert(moon_decode(bytes, &copy));
    }
    test_sources();
    puts("PASS: Budapest 2026, lunar events, BLE, drawing, location and 60 s fallback");
}
