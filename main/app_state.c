/*
 * Szálbiztos közös runtime állapot.
 *
 * Az MQTT, Wi-Fi, UI, OTA és web modulok ezen keresztül osztják meg
 * a pillanatnyi kapcsolat- és mérési állapotokat.
 */
#include "app_state.h"

#include <string.h>
#include <stdio.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t s_mutex;
static app_runtime_state_t s_runtime;
static app_energy_sample_t s_sample;
static int64_t sun_missing, night_missing, standalone_missing;

/* Közös állapot inicializálása. */
void app_state_init(void)
{
    if (!s_mutex)
    {
        s_mutex = xSemaphoreCreateMutex();
    }

    memset(&s_runtime, 0, sizeof(s_runtime));
    memset(&s_sample, 0, sizeof(s_sample));
    sun_missing = night_missing = standalone_missing = 0;
}

/* Belső zárolási segédfüggvények. */
static void lock(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_mutex);
}

/* SD-kártya állapot frissítése. */
void app_state_set_sd_ok(bool value)
{
    lock();
    s_runtime.sd_ok = value;
    unlock();
}

/* Konfiguráció érvényességének jelzése az OTA ellenőrzés felé is. */
void app_state_set_config_ok(bool value)
{
    lock();
    s_runtime.config_ok = value;
    unlock();
}

void app_state_set_cardless(bool value)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_runtime.cardless_slave = value;
    xSemaphoreGive(s_mutex);
}

void app_state_set_remote_stats(bool valid)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_runtime.remote_stats_valid = valid;
    xSemaphoreGive(s_mutex);
}

/* Wi-Fi kapcsolati állapot frissítése. */
void app_state_set_wifi_connected(bool value)
{
    lock();
    s_runtime.wifi_connected = value;
    unlock();
}

/* Sikeres időszinkron jelzése. */
void app_state_set_time_synced(bool value)
{
    lock();
    s_runtime.time_synced = value;
    unlock();
}

/*
 * MQTT brokerkapcsolat frissítése.
 * Kapcsolódáskor monotonic időbélyeget is rögzítünk az első payload timeoutjához.
 */
void app_state_set_mqtt_connected(bool value)
{
    lock();
    s_runtime.mqtt_connected = value;

    if (value)
    {
        s_runtime.mqtt_connected_monotonic_us = esp_timer_get_time();
    }

    unlock();
}

/*
 * Az utolsó teljesen validált energiaminta tárolása.
 * Hibás payload soha nem jut el idáig.
 */
void app_state_set_sample(const app_energy_sample_t *sample)
{
    if (!sample)
    {
        return;
    }

    lock();

    /* A türelmi idő az első hiányos csomaggal indul. A változatlan
     * Loxone-állapotot minden teljes mintában újra megkapjuk. */
    bool external = s_runtime.data_recept_mode == APP_DATA_LOXONE ||
                    s_runtime.data_recept_mode == APP_DATA_HTTP ||
                    s_runtime.data_recept_mode == APP_DATA_MQTT;
    app_energy_sample_t next = *sample;
    if (external && s_runtime.has_valid_sample) {
        int64_t now = esp_timer_get_time();
        if (!sample->sun_position_valid && s_sample.sun_position_valid) {
            if (!sun_missing) sun_missing = now;
            next.sun_position_valid = true;
            next.sun_azimuth_deg = s_sample.sun_azimuth_deg;
            next.sun_altitude_deg = s_sample.sun_altitude_deg;
            next.sunrise_minute = s_sample.sunrise_minute;
            next.sunset_minute = s_sample.sunset_minute;
        } else sun_missing = 0;
        if (!sample->night_valid && s_sample.night_valid) {
            if (!night_missing) night_missing = now;
            next.night_valid = true;
            next.night_mode = s_sample.night_mode;
        } else night_missing = 0;
    } else {
        sun_missing = night_missing = 0;
    }
    s_sample = next;
    s_runtime.has_valid_sample = true;
    s_runtime.last_valid_packet_monotonic_us = sample->received_monotonic_us;
    s_runtime.last_valid_packet_epoch_s = sample->received_epoch_s;

    unlock();
}

/* A runtime állapot atomi másolatának lekérése. */
void app_state_get_runtime(app_runtime_state_t *out)
{
    if (!out)
    {
        return;
    }

    lock();
    *out = s_runtime;
    unlock();
}

/* Az utolsó érvényes minta lekérése; false esetén még nem érkezett valid adat. */
bool app_state_get_sample(app_energy_sample_t *out)
{
    lock();

    bool valid = s_runtime.has_valid_sample;
    if (out && valid)
    {
        *out = s_sample;
        int64_t now = esp_timer_get_time();
        if (sun_missing && now - sun_missing >= 60000000) out->sun_position_valid = false;
        if (night_missing && now - night_missing >= 60000000) {
            out->night_valid = false;
            out->night_mode = false;
        }
    }

    unlock();
    return valid;
}

void app_state_set_data_mode(app_data_mode_t mode)
{
    lock();
    s_runtime.data_recept_mode = mode;
    unlock();
}

void app_state_set_slave(bool connected, bool stale, uint16_t source_timeout, bool packet, bool inverter_searching)
{
    lock();
    if (connected && !s_runtime.slave_connected)
        s_runtime.slave_connected_monotonic_us = esp_timer_get_time();
    s_runtime.slave_connected = connected;
    s_runtime.slave_source_stale = stale;
    s_runtime.slave_inverter_searching = inverter_searching;
    s_runtime.slave_source_timeout_seconds = source_timeout;
    if (packet)
        s_runtime.slave_packet_monotonic_us = esp_timer_get_time();
    unlock();
}

void app_state_set_ble(bool enabled, bool master, bool ready, bool advertising,
                       bool scanning, unsigned slaves, const char *address,
                       const char *peer, int rssi)
{
    lock();
    s_runtime.ble_enabled = enabled;
    s_runtime.ble_master = master;
    s_runtime.ble_ready = ready;
    s_runtime.ble_advertising = advertising;
    s_runtime.ble_scanning = scanning;
    s_runtime.ble_slaves = slaves;
    s_runtime.ble_rssi = rssi;
    snprintf(s_runtime.ble_address, sizeof(s_runtime.ble_address), "%s", address ? address : "");
    snprintf(s_runtime.ble_peer, sizeof(s_runtime.ble_peer), "%s", peer ? peer : "");
    unlock();
}
void app_state_set_inverter_read_failed(bool failed)
{
    lock();
    s_runtime.inverter_read_failed = failed;
    unlock();
}

void app_state_set_inverter_ready(bool ready)
{
    lock();
    if (ready && !s_runtime.inverter_ready)
        s_runtime.inverter_ready_monotonic_us = esp_timer_get_time();
    s_runtime.inverter_ready = ready;
    unlock();
}

void app_state_set_inverter_timeout(uint16_t seconds)
{
    lock();
    s_runtime.inverter_timeout_seconds = seconds;
    unlock();
}

void app_state_set_http_ready(bool ready)
{
    lock();
    if (ready && !s_runtime.http_ready)
        s_runtime.http_ready_monotonic_us = esp_timer_get_time();
    s_runtime.http_ready = ready;
    unlock();
}

/* A korábbi mérés nem használható egy új Loxone munkamenetben. */
void app_state_clear_sample(void)
{
    lock();
    s_runtime.has_valid_sample = false;
    unlock();
}
/* A módjelzés nem mérés: tiltáskor a korábbi minta sem maradhat érvényes. */
void app_state_set_energy_flow_disabled(bool disabled, bool night)
{
    lock();
    s_runtime.standalone_valid = false;
    standalone_missing = 0;
    s_runtime.energy_flow_disabled = disabled;
    s_runtime.standalone_night = night;
    if (disabled) s_runtime.has_valid_sample = false;
    unlock();
}
/* Az Otthon nézetben nincs mérési minta, a napszak önálló jel. */
void app_state_standalone_signal(bool valid, bool night)
{
    lock();
    if (valid) {
        standalone_missing = 0;
        s_runtime.standalone_valid = true;
        s_runtime.standalone_night = night;
    } else if (s_runtime.standalone_valid) {
        int64_t now = esp_timer_get_time();
        if (!standalone_missing) standalone_missing = now;
        if (now - standalone_missing >= 60000000) {
            s_runtime.standalone_valid = false;
            s_runtime.standalone_night = false;
        }
    }
    unlock();
}

/* Ritka felhőmérések között is átvezetjük a napszakváltást. A mérés
 * eredeti életkora, energiaértékei és a statisztika nem változhatnak. */
void app_state_refresh_sky(const app_energy_sample_t *sample)
{
    lock();
    if (s_runtime.has_valid_sample && s_sample.received_epoch_s == sample->received_epoch_s) {
        s_sample.night_mode = sample->night_mode;
        s_sample.sun_position_valid = sample->sun_position_valid;
        s_sample.sunrise_minute = sample->sunrise_minute;
        s_sample.sunset_minute = sample->sunset_minute;
        s_sample.sun_azimuth_deg = sample->sun_azimuth_deg;
        s_sample.sun_altitude_deg = sample->sun_altitude_deg;
    }
    unlock();
}

void app_state_set_loxone(bool configured, bool connected)
{
    lock();
    if (connected && !s_runtime.loxone_connected)
        s_runtime.loxone_connected_monotonic_us = esp_timer_get_time();
    s_runtime.loxone_configured = configured;
    s_runtime.loxone_connected = connected;
    unlock();
}
