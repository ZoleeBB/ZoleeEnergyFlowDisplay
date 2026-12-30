#include "app_waste_calendar.h"

#include <string.h>

static bool leap(unsigned year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static unsigned month_length(unsigned year, unsigned month)
{
    static const uint8_t lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    return lengths[month - 1] + (month == 2 && leap(year));
}

bool app_waste_date_valid(app_waste_date_t date)
{
    unsigned year = date / 10000, month = date / 100 % 100, day = date % 100;
    return year >= 2000 && year <= 9999 && day >= 1 && day <= month_length(year, month);
}

app_waste_date_t app_waste_date_next(app_waste_date_t date)
{
    if (!app_waste_date_valid(date)) return 0;
    unsigned year = date / 10000, month = date / 100 % 100, day = date % 100;
    if (day < month_length(year, month)) return date + 1;
    if (month < 12) return year * 10000 + (month + 1) * 100 + 1;
    return year < 9999 ? (year + 1) * 10000 + 101 : 0;
}

static unsigned ordinal(app_waste_date_t date)
{
    unsigned year = date / 10000, month = date / 100 % 100, index = date % 100 - 1;
    for (unsigned m = 1; m < month; ++m) index += month_length(year, m);
    return index;
}

bool app_waste_year_add(app_waste_year_t *year, unsigned month_day, uint8_t kinds)
{
    if (!year || month_day > 1231 || !kinds || (kinds & ~app_waste_year_kinds(year))) return false;
    app_waste_date_t date = (uint32_t)year->year * 10000 + month_day;
    if (!app_waste_date_valid(date)) return false;
    unsigned day = ordinal(date) + 1;
    if (year->first_day && (day < year->first_day || day > year->last_day)) return false;
    year->days[day - 1] |= kinds;
    return true;
}

uint8_t app_waste_year_kinds(const app_waste_year_t *year)
{
    return year && year->supported ? year->supported : APP_WASTE_LEGACY_ALL;
}

bool app_waste_year_valid(const app_waste_year_t *year)
{
    if (!year || year->year < 2000 || year->year > 9999) return false;
    unsigned last = leap(year->year) ? 366 : 365;
    if ((year->first_day || year->last_day) &&
        (!year->first_day || year->first_day > year->last_day || year->last_day > last)) return false;
    uint8_t supported = app_waste_year_kinds(year);
    for (unsigned i = 0; i < sizeof year->days; ++i) {
        if (year->days[i] & ~supported) return false;
        if (year->days[i] && (i >= last || (year->first_day &&
            (i + 1 < year->first_day || i + 1 > year->last_day)))) return false;
    }
    return true;
}

static bool covers(const app_waste_year_t *year, app_waste_date_t date)
{
    if (!year || year->year != date / 10000) return false;
    if (!year->first_day) return true;
    unsigned day = ordinal(date) + 1;
    return day >= year->first_day && day <= year->last_day;
}

static const app_waste_year_t *year_for(const app_waste_year_t *a, const app_waste_year_t *b,
                                        app_waste_date_t date)
{
    if (covers(a, date)) return a;
    if (covers(b, date)) return b;
    return NULL;
}

bool app_waste_summarize(const app_waste_year_t *current, const app_waste_year_t *following,
                         app_waste_date_t today, unsigned local_minute, unsigned cutoff_minute,
                         app_waste_summary_t *out)
{
    if (!out || !app_waste_date_valid(today) || local_minute >= 1440 || cutoff_minute > 1440)
        return false;
    if (!app_waste_year_valid(current)) current = NULL;
    if (!app_waste_year_valid(following)) following = NULL;
    memset(out, 0, sizeof *out);
    out->today = today;
    out->window_complete = true;
    if (current) out->supported |= app_waste_year_kinds(current);
    if (following) out->supported |= app_waste_year_kinds(following);
    if (!out->supported) out->supported = APP_WASTE_LEGACY_ALL;
    out->today_known = year_for(current, following, today) != NULL;
    app_waste_date_t tomorrow = app_waste_date_next(today);
    out->tomorrow_known = tomorrow && year_for(current, following, tomorrow) != NULL;
    /* Legfeljebb két év: a 30 napos lista mellett a ritka hulladéktípusok
     * következő napjára is rákeresünk, megszakítatlan ismert lefedettséggel. */
    app_waste_date_t date = today;
    bool continuous = true;
    for (unsigned offset = 0; offset < 732 && date; ++offset, date = app_waste_date_next(date)) {
        const app_waste_year_t *year = year_for(current, following, date);
        if (!year) {
            continuous = false;
            if (offset < APP_WASTE_WINDOW_DAYS) out->window_complete = false;
            /* A következő évi ismert eseményeket akkor is mutatjuk, ha az idei
             * év hiányzik; a lefedettségi jelzés ilyenkor nem lesz teljes. */
            continue;
        }
        if (continuous) out->coverage_through = date;
        uint8_t kinds = year->days[ordinal(date)];
        if (!kinds) continue;
        if ((offset == 0 && local_minute < cutoff_minute) || offset == 1) out->active |= kinds;
        if (offset < APP_WASTE_WINDOW_DAYS) {
            out->events[out->count++] = (app_waste_event_t){date, kinds};
        }
        for (unsigned i = 0; i < APP_WASTE_KIND_COUNT; ++i) {
            if ((kinds & (1U << i)) && !out->next[i]) out->next[i] = date;
        }
    }
    return true;
}
