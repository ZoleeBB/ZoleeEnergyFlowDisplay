/* Ritka Master-háttérmunka a meglévő OTA workeren. A Slave nem linkeli. */
#include "app_waste_runtime.h"
#include "app_waste_cache.h"
#include "app_ota.h"
#include "app_storage.h"
#include "app_wifi.h"
#include "app_events.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include <stdatomic.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#define WASTE_LIMIT (1024U * 1024U)
#define WASTE_BLOCK 2048U
#define WASTE_STAGE APP_SD_MOUNT_POINT "/waste-stage.tmp"
#define WASTE_MANUAL_PATH APP_SD_MOUNT_POINT "/waste-manual.cache"

static const char *const catalog_paths[] = {APP_SD_MOUNT_POINT "/waste-0.json", APP_SD_MOUNT_POINT "/waste-1.json"};
static const char *const meta_paths[] = {APP_SD_MOUNT_POINT "/waste-0.meta", APP_SD_MOUNT_POINT "/waste-1.meta"};
static const char *const cache_paths[] = {APP_SD_MOUNT_POINT "/waste-0.cache", APP_SD_MOUNT_POINT "/waste-1.cache"};

typedef struct {
    unsigned year;
    char etag[128], modified[64];
} validator_t;

typedef struct {
    int fd;
    uint8_t *dma;
} reader_t;

static const app_waste_config_t *s_config;
static const app_waste_provider_t *s_provider;
static bool s_custom_mode;
static atomic_flag s_custom_lock = ATOMIC_FLAG_INIT;
static atomic_uint s_custom_loaded_year;
static atomic_uint s_custom_supported = APP_WASTE_LEGACY_ALL;
static int64_t s_custom_retry_us; /* Csak az OTA worker kezeli. */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static app_waste_year_t s_years[2];
static uint64_t s_sync[2];
static atomic_uint s_catalog_years[2];
static atomic_bool s_loaded, s_pending, s_manual;
static atomic_flag s_catalog_lock = ATOMIC_FLAG_INIT;
static app_waste_refresh_state_t s_refresh;
static app_waste_date_t s_refresh_day;
static unsigned s_refresh_minute = 1440;

static app_waste_place_t selected_place(void)
{
    return (app_waste_place_t){s_config->town, s_config->street, s_config->district};
}

static bool local_now(uint64_t *epoch, app_waste_date_t *date, unsigned *minute, int *month)
{
    time_t now = time(NULL);
    struct tm tm;
    if (now < 946684800 || !localtime_r(&now, &tm)) return false;
    *epoch = (uint64_t)now;
    *date = (app_waste_date_t)((tm.tm_year + 1900) * 10000 + (tm.tm_mon+1)*100 + tm.tm_mday);
    *minute = (unsigned)(tm.tm_hour*60 + tm.tm_min);
    if (month) *month = tm.tm_mon + 1;
    return app_waste_date_valid(*date);
}

static void publish(void)
{
    if (!s_config) return;
    uint64_t now;
    app_waste_date_t date;
    unsigned minute;
    app_waste_display_t display = {.enabled=s_config->enabled, .visible=s_config->show_master, .manual=s_custom_mode};
    if (!display.enabled) { app_waste_display_clear(); return; }
    if (!s_custom_mode) {
        app_waste_display_name(display.town, s_config->town);
        app_waste_display_name(display.street, s_config->street);
        app_waste_display_name(display.district, s_config->district);
    }
    uint8_t supported = s_custom_mode ? (uint8_t)atomic_load(&s_custom_supported) :
                        (s_provider ? s_provider->supported : APP_WASTE_LEGACY_ALL);
    if (local_now(&now, &date, &minute, NULL)) {
        app_waste_year_t *years = malloc(sizeof s_years);
        if (!years) return; /* Az előző érvényes kijelzőállapot megmarad. */
        {
            uint64_t sync[2];
            portENTER_CRITICAL(&s_lock);
            memcpy(years, s_years, sizeof s_years);
            memcpy(sync, s_sync, sizeof sync);
            if (s_custom_mode) supported = (uint8_t)atomic_load(&s_custom_supported);
            portEXIT_CRITICAL(&s_lock);
            app_waste_summarize(years, years+1, date, minute, s_config->cutoff_minute, &display.summary);
            unsigned slot = date / 10000 % 2;
            if (years[slot].year == date / 10000) display.last_sync = sync[slot];
            if (years[1-slot].year == date / 10000 + 1 && (!display.last_sync || sync[1-slot] < display.last_sync))
                display.last_sync = sync[1-slot];
            display.stale = !s_custom_mode && app_waste_cache_stale(now, display.last_sync);
            free(years);
        }
    }
    display.summary.supported = supported;
    app_waste_display_publish(&display);
}

static int open_sd(const char *path, int flags)
{
    if (!app_storage_is_ok() || app_storage_priority_requested() || !app_storage_try_lock()) return -1;
    int fd = open(path, flags, 0666);
    if (fd < 0 && flags == O_RDONLY) {
        char backup[80];
        if (snprintf(backup, sizeof backup, "%s.bak", path) < (int)sizeof backup) fd = open(backup, flags);
    }
    app_storage_unlock();
    return fd;
}

static void close_sd(int fd)
{
    if (fd < 0) return;
    if (app_storage_lock() == ESP_OK) {
        close(fd);
        app_storage_unlock();
    }
}

static int reader_read(void *context, uint8_t *buffer, size_t capacity)
{
    reader_t *r = context;
    if (capacity > WASTE_BLOCK || app_storage_priority_requested() || !app_storage_try_lock()) return -1;
    int n = (int)read(r->fd, r->dma, capacity);
    app_storage_unlock();
    if (n > 0) memcpy(buffer, r->dma, (size_t)n);
    return n;
}

static bool reader_rewind(void *context)
{
    reader_t *r = context;
    if (!app_storage_try_lock()) return false;
    bool ok = lseek(r->fd, 0, SEEK_SET) == 0;
    app_storage_unlock();
    return ok;
}

static bool reader_open(reader_t *r, const char *path)
{
    r->dma = heap_caps_malloc(WASTE_BLOCK, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    r->fd = r->dma ? open_sd(path, O_RDONLY) : -1;
    if (r->fd >= 0) return true;
    free(r->dma);
    return false;
}

static void reader_close(reader_t *r)
{
    close_sd(r->fd);
    free(r->dma);
}

static bool read_small(const char *path, void *data, size_t cap, size_t *size)
{
    if (!app_storage_is_ok() || !app_storage_try_lock()) return false;
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        char backup[80];
        if (snprintf(backup, sizeof backup, "%s.bak", path) < (int)sizeof backup) fd = open(backup, O_RDONLY);
    }
    ssize_t n = fd < 0 ? -1 : read(fd, data, cap);
    char extra;
    bool ok = fd >= 0 && n > 0 && read(fd, &extra, 1) == 0;
    if (fd >= 0) close(fd);
    app_storage_unlock();
    if (ok) *size = (size_t)n;
    return ok;
}

/* FAT-on a régi állomány a tényleges csere befejezéséig megmarad. */
static bool replace_locked(const char *path, const char *stage)
{
    char backup[80];
    int n = snprintf(backup, sizeof backup, "%s.bak", path);
    if (n < 0 || (size_t)n >= sizeof backup) return false;
    bool had = access(path, F_OK) == 0;
    if (!had && access(backup, F_OK) == 0) {
        if (rename(backup, path) != 0) return false;
        had = true;
    }
    unlink(backup);
    if (had && rename(path, backup) != 0) return false;
    if (rename(stage, path) != 0) {
        if (had) (void)rename(backup, path);
        return false;
    }
    unlink(backup);
    return true;
}

static bool write_small(const char *path, const void *data, size_t size)
{
    char stage[80];
    int n = snprintf(stage, sizeof stage, "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof stage || !app_storage_try_lock()) return false;
    int fd = open(stage, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    bool ok = fd >= 0 && write(fd, data, size) == (ssize_t)size && fsync(fd) == 0;
    if (fd >= 0 && close(fd) != 0) ok = false;
    if (ok) ok = replace_locked(path, stage);
    if (!ok) unlink(stage);
    app_storage_unlock();
    return ok;
}

/* A helyi naptár külön, CRC-védett állomány. Csak bizonyítottan hiányzó
 * fájlból lehet új naptárat létrehozni; I/O- vagy CRC-hibát nem írunk felül. */
static app_waste_manual_result_t custom_read(unsigned year, app_waste_manual_t *data,
                                             uint8_t *bytes)
{
    if (!app_storage_is_ok() || app_storage_priority_requested() || !app_storage_try_lock())
        return APP_WASTE_MANUAL_BUSY;
    int fd = open(WASTE_MANUAL_PATH, O_RDONLY);
    int error = errno;
    if (fd < 0 && error == ENOENT) {
        fd = open(WASTE_MANUAL_PATH ".bak", O_RDONLY);
        error = errno;
    }
    if (fd < 0) {
        app_storage_unlock();
        if (error != ENOENT) return APP_WASTE_MANUAL_STORAGE;
        app_waste_manual_init(data, year);
        return APP_WASTE_MANUAL_OK;
    }
    ssize_t n = read(fd, bytes, APP_WASTE_MANUAL_SIZE);
    char extra;
    bool complete = n == (ssize_t)APP_WASTE_MANUAL_SIZE && read(fd, &extra, 1) == 0;
    close(fd);
    app_storage_unlock();
    if (!complete || !app_waste_manual_decode(bytes, APP_WASTE_MANUAL_SIZE, data))
        return APP_WASTE_MANUAL_STORAGE;
    if (data->years[0].year > year) return APP_WASTE_MANUAL_INVALID;
    app_waste_manual_rebase(data, year);
    return APP_WASTE_MANUAL_OK;
}

static void custom_publish_data(const app_waste_manual_t *data, unsigned year)
{
    if (!s_custom_mode) return;
    /* A két kis kivonat a meglévő BLE/UI rendszerben él tovább. A nagyobb
     * szerkesztési síkok csak a kérés idejére foglalnak memóriát. */
    app_waste_year_t *summary = malloc(sizeof s_years);
    if (!summary) {
        atomic_store(&s_custom_loaded_year, 0);
        return;
    }
    for (unsigned i = 0; i < 2; ++i)
        app_waste_manual_summary_year(&data->years[i], data->supported,
                                     &summary[data->years[i].year % 2]);
    portENTER_CRITICAL(&s_lock);
    memcpy(s_years, summary, sizeof s_years);
    memset(s_sync, 0, sizeof s_sync);
    atomic_store(&s_custom_supported, data->supported);
    atomic_store(&s_custom_loaded_year, year);
    portEXIT_CRITICAL(&s_lock);
    free(summary);
    publish();
}

static app_waste_manual_result_t custom_begin(unsigned *year)
{
    uint64_t now;
    app_waste_date_t date;
    unsigned minute;
    if (!s_config || !local_now(&now, &date, &minute, NULL) || date / 10000 >= 9999)
        return APP_WASTE_MANUAL_INVALID;
    if (app_ota_operation_active() || atomic_flag_test_and_set(&s_custom_lock))
        return APP_WASTE_MANUAL_BUSY;
    *year = date / 10000;
    return APP_WASTE_MANUAL_OK;
}

app_waste_manual_result_t app_waste_runtime_manual_get(uint8_t *bytes, size_t size)
{
    if (!bytes || size != APP_WASTE_MANUAL_SIZE) return APP_WASTE_MANUAL_INVALID;
    unsigned year;
    app_waste_manual_result_t result = custom_begin(&year);
    if (result != APP_WASTE_MANUAL_OK) return result;
    app_waste_manual_t *data = malloc(sizeof *data);
    result = data ? custom_read(year, data, bytes) : APP_WASTE_MANUAL_BUSY;
    if (result == APP_WASTE_MANUAL_OK && !app_waste_manual_encode(data, bytes, size))
        result = APP_WASTE_MANUAL_STORAGE;
    free(data);
    atomic_flag_clear(&s_custom_lock);
    return result;
}

app_waste_manual_result_t app_waste_runtime_manual_save(const uint8_t *bytes, size_t size,
                                                       uint32_t *revision)
{
    if (!bytes || !revision || size != APP_WASTE_MANUAL_SIZE) return APP_WASTE_MANUAL_INVALID;
    unsigned year;
    app_waste_manual_result_t result = custom_begin(&year);
    if (result != APP_WASTE_MANUAL_OK) return result;
    app_waste_manual_t *data = malloc(sizeof *data);
    uint8_t *scratch = malloc(APP_WASTE_MANUAL_SIZE);
    result = data && scratch ? custom_read(year, data, scratch) : APP_WASTE_MANUAL_BUSY;
    if (result == APP_WASTE_MANUAL_OK) {
        uint32_t previous = data->revision;
        if (!app_waste_manual_decode(bytes, size, data))
            result = APP_WASTE_MANUAL_INVALID;
        else if (data->years[0].year != year || previous != data->revision || previous == UINT32_MAX)
            result = APP_WASTE_MANUAL_CONFLICT;
        else {
            data->revision = previous + 1U;
            if (!app_waste_manual_encode(data, scratch, APP_WASTE_MANUAL_SIZE) ||
                app_storage_priority_requested() ||
                !write_small(WASTE_MANUAL_PATH, scratch, APP_WASTE_MANUAL_SIZE)) {
                result = APP_WASTE_MANUAL_STORAGE;
            } else {
                *revision = data->revision;
                custom_publish_data(data, year);
            }
        }
    }
    free(scratch);
    free(data);
    atomic_flag_clear(&s_custom_lock);
    return result;
}

static void custom_reload(unsigned year)
{
    if (atomic_flag_test_and_set(&s_custom_lock)) return;
    app_waste_manual_t *data = malloc(sizeof *data);
    uint8_t *bytes = malloc(APP_WASTE_MANUAL_SIZE);
    if (data && bytes && custom_read(year, data, bytes) == APP_WASTE_MANUAL_OK)
        custom_publish_data(data, year);
    free(bytes);
    free(data);
    atomic_flag_clear(&s_custom_lock);
}

static bool metadata(unsigned year, validator_t *out)
{
    size_t size = 0;
    memset(out, 0, sizeof *out);
    if (!read_small(meta_paths[year%2], out, sizeof *out, &size) || size != sizeof *out || out->year != year ||
        !memchr(out->etag, 0, sizeof out->etag) || !memchr(out->modified, 0, sizeof out->modified) ||
        strpbrk(out->etag, "\r\n") || strpbrk(out->modified, "\r\n")) return false;
    return true;
}

static void cache_load(unsigned year)
{
    validator_t meta;
    if (metadata(year, &meta)) atomic_store(&s_catalog_years[year%2], year);
    if (!s_config->enabled) return;
    uint8_t *bytes = malloc(APP_WASTE_CACHE_MAX);
    if (!bytes) return;
    size_t size;
    uint64_t stamp;
    app_waste_year_t calendar;
    app_waste_place_t place = selected_place();
    if (read_small(cache_paths[year%2], bytes, APP_WASTE_CACHE_MAX, &size) &&
        app_waste_cache_decode(s_config->provider, &place, year, bytes, size, &calendar, &stamp)) {
        portENTER_CRITICAL(&s_lock);
        s_years[year%2] = calendar;
        s_sync[year%2] = stamp;
        portEXIT_CRITICAL(&s_lock);
    }
    free(bytes);
}

static bool cache_save(const app_waste_year_t *calendar, uint64_t now)
{
    uint8_t *data = malloc(APP_WASTE_CACHE_MAX);
    if (!data) return false;
    app_waste_place_t place = selected_place();
    size_t n = app_waste_cache_encode(s_config->provider, &place, calendar, now, data, APP_WASTE_CACHE_MAX);
    bool ok = n && write_small(cache_paths[calendar->year%2], data, n);
    free(data);
    if (ok) {
        portENTER_CRITICAL(&s_lock);
        s_years[calendar->year%2] = *calendar;
        s_sync[calendar->year%2] = now;
        portEXIT_CRITICAL(&s_lock);
    }
    return ok;
}

static esp_err_t header_event(esp_http_client_event_t *event)
{
    if (event->event_id != HTTP_EVENT_ON_HEADER || !event->header_key || !event->header_value) return ESP_OK;
    validator_t *meta = event->user_data;
    char *value = event->header_value;
    if (strpbrk(value, "\r\n")) return ESP_OK;
    if (!strcasecmp(event->header_key, "ETag") && strlen(value) < sizeof meta->etag)
        strcpy(meta->etag, value);
    if (!strcasecmp(event->header_key, "Last-Modified") && strlen(value) < sizeof meta->modified)
        strcpy(meta->modified, value);
    return ESP_OK;
}

typedef enum {FETCH_ERROR, FETCH_NEW, FETCH_UNCHANGED, FETCH_MISSING} fetch_t;

static fetch_t download(unsigned year, validator_t *new_meta)
{
    if (app_ota_operation_active() || !app_ota_try_background_https()) return FETCH_ERROR;
    char url[128];
    validator_t previous;
    bool conditional = metadata(year, &previous) && atomic_load(&s_catalog_years[year%2]) == year;
    memset(new_meta, 0, sizeof *new_meta);
    new_meta->year = year;
    esp_http_client_handle_t client = NULL;
    uint8_t *block = NULL;
    int fd = -1;
    fetch_t result = FETCH_ERROR;
    if (!s_provider->url(year, url, sizeof url)) goto done;
    esp_http_client_config_t config = {.url=url, .crt_bundle_attach=esp_crt_bundle_attach,
        .timeout_ms=10000, .buffer_size=WASTE_BLOCK, .buffer_size_tx=1024, .disable_auto_redirect=true,
        .event_handler=header_event, .user_data=new_meta, .user_agent="ZoleeEnergyFlowDisplay-waste"};
    client = esp_http_client_init(&config);
    if (!client) goto done;
    if (conditional && previous.etag[0]) esp_http_client_set_header(client,"If-None-Match",previous.etag);
    if (conditional && previous.modified[0]) esp_http_client_set_header(client,"If-Modified-Since",previous.modified);
    if (esp_http_client_open(client, 0) != ESP_OK) goto done;
    int64_t length = esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status == 304 && conditional) { result = FETCH_UNCHANGED; goto done; }
    if (status == 404) { result = FETCH_MISSING; goto done; }
    if (status != 200 || length > WASTE_LIMIT || (length < 0 && !esp_http_client_is_chunked_response(client))) goto done;
    block = heap_caps_malloc(WASTE_BLOCK, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    fd = block ? open_sd(WASTE_STAGE, O_WRONLY | O_CREAT | O_TRUNC) : -1;
    if (fd < 0) goto done;
    size_t total = 0;
    int64_t deadline = esp_timer_get_time() + 30000000LL;
    for (;;) {
        if (esp_timer_get_time() >= deadline || app_ota_operation_active() || app_storage_priority_requested()) goto done;
        int n = esp_http_client_read(client, (char *)block, WASTE_BLOCK);
        if (n < 0) goto done;
        if (!n) break;
        if ((size_t)n > WASTE_LIMIT-total || !app_storage_try_lock()) goto done;
        bool written = write(fd, block, n) == n;
        app_storage_unlock();
        if (!written) goto done;
        total += (size_t)n;
    }
    if (!total || !esp_http_client_is_complete_data_received(client) || !app_storage_try_lock()) goto done;
    bool synced = fsync(fd) == 0;
    if (close(fd) != 0) synced = false;
    fd = -1;
    app_storage_unlock();
    if (synced) result = FETCH_NEW;
done:
    close_sd(fd);
    free(block);
    if (client) esp_http_client_cleanup(client);
    app_ota_end_background_https();
    return result;
}

static bool discard_name(void *context, const char *name)
{
    (void)context; (void)name;
    return true;
}

static bool refresh_year(unsigned year, uint64_t now, bool optional, bool *missing)
{
    if (app_ota_operation_active()) return false;
    validator_t meta;
    fetch_t result = download(year, &meta);
    *missing = result == FETCH_MISSING;
    if (result == FETCH_MISSING) return optional;
    if (result == FETCH_ERROR) return false;
    if (atomic_flag_test_and_set(&s_catalog_lock)) return false;
    const char *path = result == FETCH_NEW ? WASTE_STAGE : catalog_paths[year%2];
    reader_t reader;
    bool ok = reader_open(&reader, path);
    app_waste_year_t calendar;
    bool extracted = false;
    if (ok) {
        app_waste_reader_t source = {reader_read, reader_rewind, &reader};
        app_waste_place_t place = selected_place();
        app_waste_result_t parsed = s_config->enabled ? s_provider->extract(source, year, &place, &calendar)
            : s_provider->locations(source, year, APP_WASTE_TOWNS, NULL, discard_name, NULL);
        extracted = s_config->enabled && parsed == APP_WASTE_OK;
        /* Az új hely kiválasztása előtt akkor is menthető a katalógus, ha a
         * korábban kiválasztott hely már nem található. */
        ok = parsed == APP_WASTE_OK || parsed == APP_WASTE_NOT_FOUND || parsed == APP_WASTE_NEED_DISTRICT;
        reader_close(&reader);
    }
    if (ok && result == FETCH_NEW) {
        if (app_storage_try_lock()) {
            ok = replace_locked(catalog_paths[year%2], WASTE_STAGE);
            app_storage_unlock();
        } else ok = false;
        if (ok) ok = write_small(meta_paths[year%2], &meta, sizeof meta);
    }
    if (ok) atomic_store(&s_catalog_years[year%2], year);
    else if (result == FETCH_UNCHANGED) atomic_store(&s_catalog_years[year%2], 0);
    atomic_flag_clear(&s_catalog_lock);
    if (ok && extracted) ok = cache_save(&calendar, now);
    return ok && (!s_config->enabled || extracted);
}

static void worker(void *argument)
{
    (void)argument;
    uint64_t now;
    app_waste_date_t date;
    unsigned minute;
    int month;
    bool manual = atomic_exchange(&s_manual, false);
    if (!local_now(&now,&date,&minute,&month)) goto done;
    unsigned year = date/10000;
    if (s_custom_mode) {
        if (s_config->enabled && year < 9999 && !app_ota_operation_active()) {
            s_custom_retry_us = esp_timer_get_time() + 60000000LL;
            custom_reload(year);
        }
        goto done;
    }
    if (!atomic_load(&s_loaded) && app_storage_is_ok() && !app_storage_priority_requested()) {
        cache_load(year);
        cache_load(year+1);
        atomic_store(&s_loaded, true);
        publish();
    }
    if ((!s_config->enabled && !manual) || !app_wifi_is_connected() || app_ota_operation_active() ||
        !app_storage_is_ok()) goto done;
    bool missing = false, current = refresh_year(year, now, false, &missing), next = true;
    if (month == 12 && !app_ota_operation_active()) next = refresh_year(year+1, now, true, &missing);
    portENTER_CRITICAL(&s_lock);
    s_refresh = (app_waste_refresh_state_t){now, date, current && next};
    portEXIT_CRITICAL(&s_lock);
    app_events_add(current && next ? APP_EVENT_INFO : APP_EVENT_WARNING,
                   current && next ? "Hulladéknaptár ellenőrizve." : "Hulladéknaptár: hiányos vagy sikertelen frissítés.");
    publish();
done:
    atomic_store(&s_pending, false);
}

static bool schedule(void)
{
    bool idle = false;
    if (!atomic_compare_exchange_strong(&s_pending,&idle,true)) return true;
    if (app_ota_background_post(worker,NULL)) return true;
    atomic_store(&s_pending,false);
    return false;
}

void app_waste_runtime_init(const app_config_t *config)
{
    if (!config || config->data_recept_mode == APP_DATA_SLAVE) return;
    s_custom_mode = !strcmp(config->waste.provider, "custom");
    s_provider = s_custom_mode ? NULL : app_waste_provider_find(config->waste.provider);
    if (!s_custom_mode && !s_provider) return;
    s_config = &config->waste;
    publish();
}

void app_waste_runtime_tick(void)
{
    if (!s_config) return;
    uint64_t now;
    app_waste_date_t day;
    unsigned minute;
    if (!local_now(&now,&day,&minute,NULL)) return;
    if (s_config->enabled && (day != s_refresh_day || minute != s_refresh_minute)) {
        s_refresh_day = day;
        s_refresh_minute = minute;
        publish();
    }
    if (s_custom_mode) {
        if (s_config->enabled && day / 10000 < 9999 &&
            atomic_load(&s_custom_loaded_year) != day / 10000 &&
            esp_timer_get_time() >= s_custom_retry_us && app_storage_is_ok() && !app_ota_operation_active())
            (void)schedule();
        return;
    }
    if (atomic_load(&s_manual) || (s_config->enabled && !atomic_load(&s_loaded) && app_storage_is_ok())) { (void)schedule(); return; }
    if (!s_config->enabled || !app_wifi_is_connected() || !app_storage_is_ok()) return;
    app_waste_refresh_state_t state;
    bool current;
    portENTER_CRITICAL(&s_lock);
    state = s_refresh;
    current = s_years[day/10000%2].year == day/10000;
    portEXIT_CRITICAL(&s_lock);
    if (app_waste_refresh_due(true,app_ota_operation_active(),false,now,day,minute,current,&state)) (void)schedule();
}

bool app_waste_runtime_request(void)
{
    if (!s_config || s_custom_mode || !app_storage_is_ok() || app_ota_operation_active() || !app_wifi_is_connected()) return false;
    atomic_store(&s_manual,true);
    (void)schedule();
    return true; /* Elfogadva; foglalt worker esetén a következő tick ütemezi. */
}

bool app_waste_runtime_poll_needed(void)
{
    return s_config && (s_config->enabled || atomic_load(&s_pending) || atomic_load(&s_manual));
}

bool app_waste_runtime_busy(void) { return atomic_load(&s_pending) || atomic_load(&s_manual); }

unsigned app_waste_runtime_catalog_year(void)
{
    if (!s_config) return 0;
    uint64_t now; app_waste_date_t day; unsigned minute;
    if (!local_now(&now,&day,&minute,NULL)) return 0;
    unsigned year = day/10000;
    for (unsigned candidate=year; candidate<=year+1; ++candidate) {
        if (atomic_load(&s_catalog_years[candidate%2]) == candidate) return candidate;
        /* Kikapcsolt funkciónál is használható a korábban letöltött helylista,
         * csak a weboldal kérésére, internet és külön háttértask nélkül. */
        validator_t meta;
        if (metadata(candidate,&meta)) {
            int fd=open_sd(catalog_paths[candidate%2],O_RDONLY);
            if(fd>=0){close_sd(fd);atomic_store(&s_catalog_years[candidate%2],candidate);return candidate;}
        }
    }
    return 0;
}

app_waste_result_t app_waste_runtime_locations(app_waste_location_level_t level,
    const app_waste_place_t *place, app_waste_location_fn emit, void *context)
{
    unsigned year = app_waste_runtime_catalog_year();
    if (!year || atomic_flag_test_and_set(&s_catalog_lock)) return APP_WASTE_IO_ERROR;
    reader_t reader;
    app_waste_result_t result = APP_WASTE_IO_ERROR;
    if (reader_open(&reader,catalog_paths[year%2])) {
        const app_waste_provider_t *provider = s_provider ? s_provider : &app_waste_vertikal;
        result = provider->locations((app_waste_reader_t){reader_read,reader_rewind,&reader},
                                             year,level,place,emit,context);
        reader_close(&reader);
    }
    atomic_flag_clear(&s_catalog_lock);
    return result;
}
