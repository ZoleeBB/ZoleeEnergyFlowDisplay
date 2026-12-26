/* BLE v1/v2 csomagok: explicit little-endian kódolás, C struktúraátfedés nélkül. */
#include "app_ble_protocol.h"

#include <math.h>
#include <string.h>

static void put16(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *dst, uint32_t value)
{
    put16(dst, (uint16_t)value);
    put16(dst + 2, (uint16_t)(value >> 16));
}

static uint16_t get16(const uint8_t *src)
{
    return (uint16_t)src[0] | ((uint16_t)src[1] << 8);
}

static uint32_t get32(const uint8_t *src)
{
    return (uint32_t)get16(src) | ((uint32_t)get16(src + 2) << 16);
}

uint16_t app_ble_packet_sequence(const uint8_t packet[APP_BLE_PACKET_SIZE])
{
    return get16(packet + 18);
}

void app_ble_clock_encode(int64_t epoch_ms,
                          int16_t offset_minutes,
                          uint16_t source_timeout,
                          bool synced,
                          uint16_t sequence,
                          uint8_t packet[APP_BLE_PACKET_SIZE])
{
    memset(packet, 0, APP_BLE_PACKET_SIZE);
    packet[0] = APP_BLE_PROTOCOL_VERSION;
    packet[1] = synced ? 1 : 0;
    put32(packet + 2, (uint32_t)(epoch_ms / 1000));
    put16(packet + 6, (uint16_t)(epoch_ms % 1000));
    put16(packet + 8, (uint16_t)offset_minutes);
    /* Régi Slave 3600 s felett az egész óracsomagot eldobná. */
    put16(packet + 10, source_timeout > 3600 ? 3600 : source_timeout);
    put16(packet + 18, sequence);
}

void app_ble_clock_sun(uint8_t packet[APP_BLE_PACKET_SIZE], bool night,
                       uint16_t sunrise, uint16_t sunset)
{
    if (sunrise > 1439 || sunset > 1439) return;
    packet[12] = (uint8_t)((packet[12] & ~3u) | 1u | (night ? 2u : 0u));
    put16(packet + 14, sunrise);
    put16(packet + 16, sunset);
}

void app_ble_clock_cadence(uint8_t packet[APP_BLE_PACKET_SIZE], uint16_t seconds)
{
    if (seconds <= 3600)
        put16(packet + 12, (get16(packet + 12) & 3u) | (uint16_t)(seconds << 2));
}

esp_err_t app_ble_clock_decode(const uint8_t *packet, size_t length, app_ble_clock_t *clock)
{
    if (!packet || !clock || length != APP_BLE_PACKET_SIZE || packet[0] != 1 || packet[1] != 1 ||
        get16(packet + 6) > 999)
        return ESP_ERR_INVALID_ARG;
    app_ble_clock_t next = {
        .epoch_ms = (int64_t)get32(packet + 2) * 1000 + get16(packet + 6),
        .utc_offset_minutes = (int16_t)get16(packet + 8),
        .source_timeout_seconds = get16(packet + 10),
    };
    if (next.epoch_ms < INT64_C(1577836800000) || next.epoch_ms > INT64_C(4102444800000) ||
        next.utc_offset_minutes < -720 || next.utc_offset_minutes > 840 ||
        next.source_timeout_seconds < 5 || next.source_timeout_seconds > 3600)
        return ESP_ERR_INVALID_ARG;
    next.integration_period_s = get16(packet + 12) >> 2;
    if (next.integration_period_s > 3600) return ESP_ERR_INVALID_ARG;
    if (next.source_timeout_seconds == 3600 && app_cloud_sample_timeout(next.integration_period_s) > 3600)
        next.source_timeout_seconds = app_cloud_sample_timeout(next.integration_period_s);
    if ((packet[12] & 1) && get16(packet + 14) < 1440 &&
        get16(packet + 16) < 1440) {
        next.sun_valid = true;
        next.night = (packet[12] & 2) != 0;
        next.sunrise = get16(packet + 14);
        next.sunset = get16(packet + 16);
    }
    *clock = next;
    return ESP_OK;
}

/* A rádió felől érkező adatot ugyanúgy tartományellenőrizzük, mint a JSON-t.
 * A kimenet csak teljes, azonos sorszámú és érvényes csomagpárnál módosul. */
esp_err_t app_ble_protocol_decode(const uint8_t *energy,
                                  size_t energy_length,
                                  const uint8_t *weather,
                                  size_t weather_length,
                                  int64_t now_us,
                                  app_energy_sample_t *sample)
{
    if (!energy || !weather || !sample || energy_length != 20 || weather_length != 20 ||
        (energy[0] < APP_BLE_PROTOCOL_VERSION || energy[0] > APP_BLE_OPTIONAL_VERSION) ||
        weather[0] != energy[0] ||
        app_ble_packet_sequence(energy) != app_ble_packet_sequence(weather) || (energy[1] & ~(energy[0] == APP_BLE_OPTIONAL_VERSION ? 127 : 15)) ||
        (weather[1] & 128))
        return ESP_ERR_INVALID_ARG;
    if (energy[1] & 8)
    {
        /* Külön vezérlőcsomag: energiaérvényesség/lejárat nem keverhető bele. */
        if ((energy[1] & 3) || energy[0] != APP_BLE_PROTOCOL_VERSION) return ESP_ERR_INVALID_ARG;
        for (unsigned i = 2; i < 18; i++)
            if (energy[i] || weather[i]) return ESP_ERR_INVALID_ARG;
        if (weather[1]) return ESP_ERR_INVALID_ARG;
        *sample = (app_energy_sample_t){.energy_flow_disabled = true,
                                       .night_mode = (energy[1] & 4) != 0};
        return ESP_OK;
    }
    if (!(energy[1] & 1) || (energy[1] & 2))
        return ESP_ERR_INVALID_STATE;
    app_energy_sample_t next = {0};
    static const unsigned power_scales[] = {1000, 100, 10, 1};
    double power_scale = power_scales[(energy[1] >> 5) & 3];
    next.power_grid_kw = (int16_t)get16(energy + 4) / power_scale;
    next.power_bat_kw = (int16_t)get16(energy + 6) / power_scale;
    next.power_pv_kw = (int16_t)get16(energy + 8) / power_scale;
    next.power_full_kw = (int16_t)get16(energy + 10) / power_scale;
    next.soc_bat_pct = get16(energy + 12) / 100.;
    next.battery_temperature_c = (int16_t)get16(energy + 14) / 100.;
    bool optional = energy[0] == APP_BLE_OPTIONAL_VERSION;
    next.battery_temperature_valid = next.battery_temperature_c >= -20 && next.battery_temperature_c <= 80;
    if (!next.battery_temperature_valid) next.battery_temperature_c = 0;
    if (optional) {
        next.battery_unavailable = (energy[1] & 16) != 0;
        next.grid_unavailable = (int16_t)get16(energy + 4) == INT16_MIN;
        next.battery_power_unavailable = (int16_t)get16(energy + 6) == INT16_MIN;
        next.home_unavailable = (int16_t)get16(energy + 10) == INT16_MIN;
        next.soc_unavailable = get16(energy + 12) == UINT16_MAX;
        if (next.grid_unavailable) next.power_grid_kw = 0;
        if (next.battery_power_unavailable) next.power_bat_kw = 0;
        if (next.home_unavailable) next.power_full_kw = 0;
        if (next.soc_unavailable) next.soc_bat_pct = 0;
        if (next.battery_unavailable && (next.battery_temperature_valid ||
            !next.battery_power_unavailable || !next.soc_unavailable)) return ESP_ERR_INVALID_ARG;
    }
    next.status = energy[2];
    next.night_mode = (energy[1] & 4) != 0;
    next.relative_humidity_valid = energy[0] == APP_BLE_HUMIDITY_VERSION || (optional && energy[3] != UINT8_MAX);
    next.relative_humidity_pct = next.relative_humidity_valid ? energy[3] : 0;
    next.temperature_valid = (weather[1] & 1) != 0;
    next.wind_speed_valid = (weather[1] & 2) != 0;
    next.precipitation_valid = (weather[1] & 4) != 0;
    next.has_precipitation = next.precipitation_valid && (weather[1] & 8);
    next.sun_radiation_valid = (weather[1] & 16) != 0;
    next.has_sun_radiation = next.sun_radiation_valid && (weather[1] & 32);
    next.sun_position_valid = (weather[1] & 64) != 0;
    next.temperature_c = next.temperature_valid ? (int16_t)get16(weather + 2) / 100. : 0;
    next.wind_speed_kmh = next.wind_speed_valid ? get16(weather + 4) / 100. : 0;
    next.sun_azimuth_deg = get16(weather + 6) / 10.;
    next.sun_altitude_deg = (int16_t)get16(weather + 8) / 100.;
    next.sunrise_minute = get16(weather + 10);
    next.sunset_minute = get16(weather + 12);
    if (optional) {
        if (next.sunrise_minute == UINT16_MAX) next.sunrise_minute = -1;
        if (next.sunset_minute == UINT16_MAX) next.sunset_minute = -1;
    }
    next.received_epoch_s = get32(weather + 14);
    next.received_monotonic_us = now_us - (int64_t)get16(energy + 16) * 1000000;
    double power_limit = optional ? INT16_MAX / power_scale : 15;
    if (fabs(next.power_grid_kw) > power_limit || fabs(next.power_bat_kw) > power_limit ||
        next.power_pv_kw < 0 || next.power_pv_kw > power_limit ||
        next.power_full_kw < 0 || next.power_full_kw > power_limit ||
        next.soc_bat_pct > 100 || next.status < 1 || next.status > 5 ||
        (energy[0] == APP_BLE_PROTOCOL_VERSION && energy[3] < 1) ||
        (energy[3] > 100 && !(optional && energy[3] == UINT8_MAX)) ||
        (next.temperature_valid && (next.temperature_c < (optional ? -90 : -35) || next.temperature_c > (optional ? 65 : 50))) ||
        (next.wind_speed_valid && next.wind_speed_kmh > (optional ? 500 : 150)) ||
        (next.sun_position_valid &&
         (next.sun_azimuth_deg > 360 || fabs(next.sun_altitude_deg) > 90 ||
          next.sunrise_minute > 1439 || next.sunset_minute > 1439)) ||
        next.received_epoch_s < 1577836800LL || next.received_epoch_s > 4102444800LL)
        return ESP_ERR_INVALID_ARG;
    *sample = next;
    return ESP_OK;
}

/* A hibás lebegőpontos érték sem okozhat túlcsorduló konverziót. */
static int16_t scaled(double value, double scale)
{
    if (!isfinite(value))
        return 0;
    double result = round(value * scale);
    if (result > INT16_MAX)
        return INT16_MAX;
    if (result < INT16_MIN)
        return INT16_MIN;
    return (int16_t)result;
}

void app_ble_protocol_encode(const app_energy_sample_t *sample,
                             const app_config_t *cfg,
                             int64_t now_us,
                             uint16_t sequence,
                             uint8_t energy[APP_BLE_PACKET_SIZE],
                             uint8_t weather[APP_BLE_PACKET_SIZE])
{
    app_ble_protocol_encode_timeout(sample, cfg, app_config_data_timeout(cfg), false, now_us, sequence, energy, weather);
}

void app_ble_protocol_encode_timeout(const app_energy_sample_t *sample, const app_config_t *cfg,
                                     uint32_t timeout_seconds, bool inverter_searching, int64_t now_us, uint16_t sequence,
                                     uint8_t energy[APP_BLE_PACKET_SIZE], uint8_t weather[APP_BLE_PACKET_SIZE])
{
    memset(energy, 0, APP_BLE_PACKET_SIZE);
    memset(weather, 0, APP_BLE_PACKET_SIZE);
    energy[0] = weather[0] = APP_BLE_PROTOCOL_VERSION;
    put16(energy + 18, sequence);
    put16(weather + 18, sequence);
    if (cfg->energy_flow_disabled && cfg->data_recept_mode == APP_DATA_LOXONE)
    {
        energy[1] = 8 | (sample && sample->night_mode ? 4 : 0);
        return;
    }
    if (!sample || inverter_searching)
    {
        if (inverter_searching && cfg->data_recept_mode == APP_DATA_INVERTER) {
            energy[0] = weather[0] = APP_BLE_OPTIONAL_VERSION;
            energy[2] = 1; /* Csak az explicit megszakadás kap okkódot. */
        }
        energy[1] = 2; /* Nincs minta: lejárt adatként kezelendő. */
        put16(energy + 16, UINT16_MAX);
        return;
    }

    int64_t age_us =
        now_us > sample->received_monotonic_us ? now_us - sample->received_monotonic_us : 0;
    uint64_t age_s = (uint64_t)age_us / 1000000;
    bool stale = age_us >= (int64_t)timeout_seconds * 1000000;
    energy[1] = 1 | (stale ? 2 : 0) | (sample->night_mode ? 4 : 0);
    energy[2] = (uint8_t)sample->status;
    if (sample->relative_humidity_valid && sample->relative_humidity_pct <= 100)
    {
        /* A Slave saját fényerőprofilt használ; a csomagméret változatlan.
         * Érvénytelen/hiányzó páratartalomnál visszatérünk a régi v1-hez. */
        energy[0] = weather[0] = APP_BLE_HUMIDITY_VERSION;
        energy[3] = sample->relative_humidity_pct;
    }
    else
        energy[3] = sample->night_mode ? cfg->display.night_brightness : cfg->display.day_brightness;
    bool direct = cfg->data_recept_mode == APP_DATA_INVERTER;
    double peak = fmax(fabs(sample->power_grid_kw), fmax(fabs(sample->power_bat_kw),
                  fmax(sample->power_pv_kw, sample->power_full_kw)));
    unsigned scale_code = 0, scale = 1000;
    while (direct && scale > 1 && peak * scale > INT16_MAX) {
        scale /= 10;
        ++scale_code;
    }
    put16(energy + 4, (uint16_t)scaled(sample->power_grid_kw, scale));
    put16(energy + 6, (uint16_t)scaled(sample->power_bat_kw, scale));
    put16(energy + 8, (uint16_t)scaled(sample->power_pv_kw, scale));
    put16(energy + 10, (uint16_t)scaled(sample->power_full_kw, scale));
    put16(energy + 12, (uint16_t)scaled(sample->soc_bat_pct, 100));
    put16(energy + 14, (uint16_t)scaled(sample->battery_temperature_c, 100));
    bool valid_battery_temp = sample->battery_temperature_valid && sample->battery_temperature_c >= -20 &&
                              sample->battery_temperature_c <= 80;
    bool polar = sample->sun_position_valid && (sample->sunrise_minute < 0 || sample->sunset_minute < 0);
    bool extended = polar || (direct && (peak > 15 || sample->integration_period_s ||
        (sample->temperature_valid && (sample->temperature_c < -35 || sample->temperature_c > 50)) ||
        (sample->wind_speed_valid && sample->wind_speed_kmh > 150)));
    if (extended || !valid_battery_temp || sample->battery_unavailable ||
        sample->grid_unavailable || sample->home_unavailable || sample->soc_unavailable ||
        sample->battery_power_unavailable) {
        energy[0] = weather[0] = APP_BLE_OPTIONAL_VERSION;
        energy[3] = sample->relative_humidity_valid ? sample->relative_humidity_pct : UINT8_MAX;
        energy[1] |= (uint8_t)(scale_code << 5);
        if (sample->battery_unavailable) energy[1] |= 16;
        if (sample->grid_unavailable) put16(energy + 4, (uint16_t)INT16_MIN);
        if (sample->battery_unavailable || sample->battery_power_unavailable)
            put16(energy + 6, (uint16_t)INT16_MIN);
        if (sample->home_unavailable) put16(energy + 10, (uint16_t)INT16_MIN);
        if (sample->battery_unavailable || sample->soc_unavailable) put16(energy + 12, UINT16_MAX);
        if (sample->battery_unavailable || !valid_battery_temp)
            put16(energy + 14, (uint16_t)INT16_MIN);
    }
    put16(energy + 16, age_s > UINT16_MAX ? UINT16_MAX : (uint16_t)age_s);

    weather[1] = (sample->temperature_valid ? 1 : 0) | (sample->wind_speed_valid ? 2 : 0) |
                 (sample->precipitation_valid ? 4 : 0) |
                 (sample->has_precipitation && sample->precipitation_valid ? 8 : 0) |
                 (sample->sun_radiation_valid ? 16 : 0) |
                 (sample->has_sun_radiation && sample->sun_radiation_valid ? 32 : 0) |
                 (sample->sun_position_valid ? 64 : 0);
    put16(weather + 2, (uint16_t)scaled(sample->temperature_c, 100));
    put16(weather + 4, (uint16_t)scaled(sample->wind_speed_kmh, 100));
    put16(weather + 6, (uint16_t)scaled(sample->sun_azimuth_deg, 10));
    put16(weather + 8, (uint16_t)scaled(sample->sun_altitude_deg, 100));
    put16(weather + 10, (uint16_t)sample->sunrise_minute);
    put16(weather + 12, (uint16_t)sample->sunset_minute);
    put32(weather + 14, sample->received_epoch_s > 0 ? (uint32_t)sample->received_epoch_s : 0);
}

#include "app_ble_display_policy.h"

void app_ble_policy_encode(const app_ble_display_profile_t *profile, uint8_t wire[APP_BLE_POLICY_SIZE])
{
    memset(wire, 0, APP_BLE_POLICY_SIZE);
    wire[0] = 1;
    wire[1] = profile->direct ? 1 : profile->intercom ? 2 : 0;
    if (!profile->direct) return;
    put16(wire + 2, profile->schedule.touch_wake_seconds);
    for (unsigned i = 0; i < 7; ++i) {
        const app_inverter_day_window_t *day = &profile->schedule.days[i];
        if (!day->enabled) continue;
        wire[4] |= (uint8_t)(1u << i);
        put16(wire + 5 + 4 * i, day->start_minute);
        put16(wire + 7 + 4 * i, day->end_minute);
    }
}

bool app_ble_policy_decode(const uint8_t wire[APP_BLE_POLICY_SIZE], app_ble_display_profile_t *out)
{
    if (wire[0] != 1 || wire[1] > 2 || (wire[4] & 128)) return false;
    app_ble_display_profile_t next = {.direct = wire[1] == 1, .intercom = wire[1] == 2};
    next.schedule.touch_wake_seconds = get16(wire + 2);
    if (next.direct && (!next.schedule.touch_wake_seconds || next.schedule.touch_wake_seconds > 3600))
        return false;
    for (unsigned i = 0; i < 7; ++i) {
        app_inverter_day_window_t *day = &next.schedule.days[i];
        day->enabled = (wire[4] & (1u << i)) != 0;
        day->start_minute = get16(wire + 5 + 4 * i);
        day->end_minute = get16(wire + 7 + 4 * i);
        if (day->start_minute >= 1440 || day->end_minute >= 1440) return false;
    }
    *out = next;
    return true;
}
