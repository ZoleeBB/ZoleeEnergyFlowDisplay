#pragma once

#include "app_waste_calendar.h"
#include <stddef.h>

#define APP_WASTE_MANUAL_PLANES 5U
#define APP_WASTE_MANUAL_DAYS 366U
#define APP_WASTE_MANUAL_RULES (7U + 14U + 21U + 31U)
#define APP_WASTE_MANUAL_YEAR_SIZE (4U + APP_WASTE_MANUAL_PLANES * APP_WASTE_MANUAL_DAYS + APP_WASTE_MANUAL_RULES)
#define APP_WASTE_MANUAL_SIZE (12U + 2U * APP_WASTE_MANUAL_YEAR_SIZE + 4U)

/* Az öt sík sorrendje: egyszeri, heti, kétheti, háromheti, havi.
 * Egy napon egy típus egyszer jelenik meg, de több ismétléshez is tartozhat. */
typedef struct {
    uint16_t year;
    bool ready;
    uint8_t days[APP_WASTE_MANUAL_PLANES][APP_WASTE_MANUAL_DAYS];
    /* Az aktív ismétlési fázisok: 7/14/21 napos maradékok, majd havi 1–31. */
    uint8_t rules[APP_WASTE_MANUAL_RULES];
} app_waste_manual_year_t;

typedef struct {
    uint32_t revision;
    uint8_t supported;
    app_waste_manual_year_t years[2];
} app_waste_manual_t;

void app_waste_manual_init(app_waste_manual_t *data, unsigned year);
void app_waste_manual_rebase(app_waste_manual_t *data, unsigned year);
bool app_waste_manual_encode(const app_waste_manual_t *data, uint8_t *bytes, size_t size);
bool app_waste_manual_decode(const uint8_t *bytes, size_t size, app_waste_manual_t *data);
void app_waste_manual_summary_year(const app_waste_manual_year_t *source, uint8_t supported,
                                  app_waste_year_t *out);
