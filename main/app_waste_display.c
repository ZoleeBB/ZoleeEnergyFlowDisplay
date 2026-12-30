#include "app_waste_display.h"
#include <string.h>
#ifdef APP_WASTE_DESKTOP
/* A szimulátor egyetlen LVGL-szála kezeli a tesztállapotot. */
#define WASTE_LOCK() ((void)0)
#define WASTE_UNLOCK() ((void)0)
#else
#include "freertos/FreeRTOS.h"
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
#define WASTE_LOCK() portENTER_CRITICAL(&s_lock)
#define WASTE_UNLOCK() portEXIT_CRITICAL(&s_lock)
#endif
static app_waste_display_t s_display;

void app_waste_display_name(char out[APP_WASTE_DISPLAY_NAME], const char *name)
{
    memset(out, 0, APP_WASTE_DISPLAY_NAME);
    if (!name) return;
    size_t n = strlen(name);
    if (n >= APP_WASTE_DISPLAY_NAME) {
        n = APP_WASTE_DISPLAY_NAME - 1;
        while (n && ((unsigned char)name[n] & 0xc0) == 0x80) --n;
    }
    memcpy(out, name, n);
}

void app_waste_display_publish(const app_waste_display_t *snapshot)
{
    if (!snapshot) return;
    WASTE_LOCK();
    s_display = *snapshot;
    WASTE_UNLOCK();
}

void app_waste_display_get(app_waste_display_t *snapshot)
{
    if (!snapshot) return;
    WASTE_LOCK();
    *snapshot = s_display;
    WASTE_UNLOCK();
}

void app_waste_display_clear(void)
{
    WASTE_LOCK();
    memset(&s_display, 0, sizeof s_display);
    WASTE_UNLOCK();
}

static void put(uint8_t *p, uint64_t value, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) p[i] = (uint8_t)(value >> (i * 8));
}

static uint64_t get(const uint8_t *p, unsigned n)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value |= (uint64_t)p[i] << (i * 8);
    return value;
}

static uint32_t checksum(const uint8_t *p, unsigned n)
{
    uint32_t crc = UINT32_MAX;
    for (unsigned i = 0; i < n; ++i) {
        crc ^= p[i];
        for (unsigned b = 0; b < 8; ++b) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0);
    }
    return ~crc;
}

/* A v2 dátum az ismert, legfeljebb két éves ablakban 16 biten elfér:
 * 4 felső bit az évkülönbség, 12 alsó bit az MMDD. A nulla ismeretlent jelent.
 * Így a régi GATT karakterisztika mérete és a három UTF-8 mező nem változik. */
static bool encode_next(app_waste_date_t today, app_waste_date_t date, uint16_t *value)
{
    *value = 0;
    if (!date) return true;
    if (!app_waste_date_valid(today) || !app_waste_date_valid(date) || date < today ||
        date / 10000 - today / 10000 > 1) return false;
    *value = (uint16_t)(((date / 10000 - today / 10000) << 12) | (date % 10000));
    return true;
}

static app_waste_date_t decode_next(app_waste_date_t today, uint16_t value)
{
    if (!value) return 0;
    return (today / 10000 + (value >> 12)) * 10000 + (value & 0x0fff);
}

bool app_waste_wire_encode(const app_waste_display_t *s, uint8_t out[APP_WASTE_WIRE_SIZE])
{
    if (!s || !out || s->summary.count > APP_WASTE_WINDOW_DAYS) return false;
    uint8_t supported = s->summary.supported ? s->summary.supported : APP_WASTE_LEGACY_ALL;
    if (s->summary.active & ~supported) return false;
    bool extended = s->manual || supported != APP_WASTE_LEGACY_ALL;
    memset(out, 0, APP_WASTE_WIRE_SIZE);
    out[0] = extended ? 2 : 1;
    out[1] = (s->enabled ? 1 : 0) | (s->visible ? 2 : 0) | (s->stale ? 4 : 0) |
             (s->summary.today_known ? 8 : 0) | (s->summary.tomorrow_known ? 16 : 0) |
             (s->summary.window_complete ? 32 : 0) | (s->manual ? 64 : 0);
    out[2] = s->summary.active;
    out[3] = s->summary.count;
    put(out + 4, s->summary.today, 4);
    put(out + 8, s->last_sync, 8);
    put(out + 16, s->summary.coverage_through, 4);
    for (unsigned i = 0; i < APP_WASTE_KIND_COUNT; ++i) {
        if (s->summary.next[i] && !(supported & (1U << i))) return false;
        if (extended) {
            uint16_t packed;
            if (!encode_next(s->summary.today, s->summary.next[i], &packed)) return false;
            put(out + 20 + i * 2, packed, 2);
        } else if (i < APP_WASTE_LEGACY_COUNT) {
            put(out + 20 + i * 4, s->summary.next[i], 4);
        }
    }
    if (extended) out[384] = supported;
    app_waste_date_t date = s->summary.today;
    unsigned offset = 0;
    for (unsigned i = 0; i < s->summary.count; ++i) {
        while (offset < APP_WASTE_WINDOW_DAYS && date != s->summary.events[i].date) {
            date = app_waste_date_next(date);
            ++offset;
        }
        if (offset >= APP_WASTE_WINDOW_DAYS || (i && s->summary.events[i].date <= s->summary.events[i-1].date) || !s->summary.events[i].kinds || (s->summary.events[i].kinds & ~supported))
            return false;
        out[36 + i*2] = (uint8_t)offset;
        out[37 + i*2] = s->summary.events[i].kinds;
    }
    memcpy(out + 96, s->town, APP_WASTE_DISPLAY_NAME);
    memcpy(out + 192, s->street, APP_WASTE_DISPLAY_NAME);
    memcpy(out + 288, s->district, APP_WASTE_DISPLAY_NAME);
    put(out + APP_WASTE_WIRE_SIZE - 4, checksum(out, APP_WASTE_WIRE_SIZE - 4), 4);
    return true;
}

bool app_waste_wire_decode(const uint8_t *data, unsigned size, app_waste_display_t *out)
{
    if (!data || !out || size != APP_WASTE_WIRE_SIZE || (data[0] != 1 && data[0] != 2) || data[1] > (data[0] == 1 ? 63 : 127) ||
        data[3] > APP_WASTE_WINDOW_DAYS ||
        checksum(data, size-4) != get(data + size-4, 4) ||
        !memchr(data+96, 0, APP_WASTE_DISPLAY_NAME) || !memchr(data+192, 0, APP_WASTE_DISPLAY_NAME) ||
        !memchr(data+288, 0, APP_WASTE_DISPLAY_NAME)) return false;
    bool extended = data[0] == 2;
    uint8_t supported = extended ? data[384] : APP_WASTE_LEGACY_ALL;
    if (!supported || (data[2] & ~supported)) return false;
    app_waste_display_t s = {0};
    s.summary.supported = supported;
    s.enabled = (data[1] & 1) != 0;
    s.visible = (data[1] & 2) != 0;
    s.stale = (data[1] & 4) != 0;
    s.manual = (data[1] & 64) != 0;
    s.summary.today_known = (data[1] & 8) != 0;
    s.summary.tomorrow_known = (data[1] & 16) != 0;
    s.summary.window_complete = (data[1] & 32) != 0;
    s.summary.active = data[2];
    s.summary.count = data[3];
    s.summary.today = (app_waste_date_t)get(data+4, 4);
    s.last_sync = get(data+8, 8);
    s.summary.coverage_through = (app_waste_date_t)get(data+16, 4);
    if ((s.summary.today && !app_waste_date_valid(s.summary.today)) ||
        (!s.summary.today && (s.summary.active || s.summary.count || s.summary.today_known || s.summary.tomorrow_known)) ||
        (s.summary.coverage_through && (!app_waste_date_valid(s.summary.coverage_through) ||
         s.summary.coverage_through < s.summary.today))) return false;
    for (unsigned i = 0; i < (extended ? APP_WASTE_KIND_COUNT : APP_WASTE_LEGACY_COUNT); ++i) {
        if (extended) {
            uint16_t packed = (uint16_t)get(data + 20 + i * 2, 2);
            if ((packed >> 12) > 1 || (packed && (!(packed & 0x0fff) || !s.summary.today)))
                return false;
            s.summary.next[i] = decode_next(s.summary.today, packed);
        } else {
            s.summary.next[i] = (app_waste_date_t)get(data + 20 + i * 4, 4);
        }
        if (s.summary.next[i] && (!(supported & (1U << i)) ||
            !app_waste_date_valid(s.summary.next[i]) || s.summary.next[i] < s.summary.today)) return false;
    }
    app_waste_date_t date = s.summary.today;
    unsigned offset = 0;
    for (unsigned i = 0; i < s.summary.count; ++i) {
        unsigned target = data[36+i*2], mask = data[37+i*2];
        if (target >= APP_WASTE_WINDOW_DAYS || (i && target <= offset) || !mask || (mask & ~supported)) return false;
        while (offset < target) {
            date = app_waste_date_next(date);
            ++offset;
        }
        if (!date) return false;
        s.summary.events[i] = (app_waste_event_t){date, (uint8_t)mask};
    }
    memcpy(s.town, data+96, APP_WASTE_DISPLAY_NAME);
    memcpy(s.street, data+192, APP_WASTE_DISPLAY_NAME);
    memcpy(s.district, data+288, APP_WASTE_DISPLAY_NAME);
    *out = s;
    return true;
}
