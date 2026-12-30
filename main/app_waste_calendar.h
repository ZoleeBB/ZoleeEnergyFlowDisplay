#pragma once

#include <stdbool.h>
#include <stdint.h>

#define APP_WASTE_LEGACY_COUNT 4U
#define APP_WASTE_KIND_COUNT 8U
#define APP_WASTE_WINDOW_DAYS 30U
#define APP_WASTE_MAX_NAME 192U /* UTF-8, a lezáró nullával együtt. */
#define APP_WASTE_DEFAULT_CUTOFF 480U
#define APP_WASTE_LEGACY_ALL 0x0fU
#define APP_WASTE_ALL 0xffU

typedef enum {
    APP_WASTE_MIXED = 1U << 0,
    APP_WASTE_RECYCLING = 1U << 1,
    APP_WASTE_GREEN = 1U << 2,
    APP_WASTE_TREE = 1U << 3,
    APP_WASTE_PAPER = 1U << 4,
    APP_WASTE_PLASTIC_METAL = 1U << 5,
    APP_WASTE_GLASS = 1U << 6,
    APP_WASTE_BIO = 1U << 7,
} app_waste_kind_t;

/* Helyi naptári dátum, YYYYMMDD formában; 0 = nincs ismert időpont. */
typedef uint32_t app_waste_date_t;

typedef struct {
    uint16_t year;
    /* Naptári nap sorszáma, nullától: naponként egy bájt, időzónától függetlenül. */
    uint8_t days[366];
    /* 1-től számozott, inkluzív lefedettség. Két nulla: teljes naptári év. */
    uint16_t first_day, last_day;
    /* Nulla: a régi négy típus (VERTIKAL és v1 cache). */
    uint8_t supported;
} app_waste_year_t;

typedef struct {
    app_waste_date_t date;
    uint8_t kinds;
} app_waste_event_t;

typedef struct {
    app_waste_date_t today;
    app_waste_date_t next[APP_WASTE_KIND_COUNT];
    app_waste_date_t coverage_through;
    app_waste_event_t events[APP_WASTE_WINDOW_DAYS];
    uint8_t count, active, supported;
    bool today_known, tomorrow_known, window_complete;
} app_waste_summary_t;

bool app_waste_date_valid(app_waste_date_t date);
app_waste_date_t app_waste_date_next(app_waste_date_t date);
bool app_waste_year_add(app_waste_year_t *year, unsigned month_day, uint8_t kinds);
uint8_t app_waste_year_kinds(const app_waste_year_t *year);
bool app_waste_year_valid(const app_waste_year_t *year);
/* Nincs időzónaszámítás vagy heap-foglalás: a Master helyi dátumot és percet ad át. */
bool app_waste_summarize(const app_waste_year_t *current, const app_waste_year_t *following,
                         app_waste_date_t today, unsigned local_minute, unsigned cutoff_minute,
                         app_waste_summary_t *out);
