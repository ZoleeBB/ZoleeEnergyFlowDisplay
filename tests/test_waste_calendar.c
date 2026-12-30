#include "app_waste_provider.h"
#include "app_waste_cache.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *json;
    size_t pos, size, chunk;
    bool fail_at_end;
} fixture_t;

static int read_fixture(void *context, uint8_t *buffer, size_t capacity)
{
    fixture_t *fixture = context;
    size_t n = fixture->size - fixture->pos;
    if (!n) return fixture->fail_at_end ? -1 : 0;
    if (n > fixture->chunk) n = fixture->chunk;
    if (n > capacity) n = capacity;
    memcpy(buffer, fixture->json + fixture->pos, n);
    fixture->pos += n;
    return (int)n;
}

static bool rewind_fixture(void *context)
{
    ((fixture_t *)context)->pos = 0;
    return true;
}

static app_waste_result_t parse(const char *json, const app_waste_place_t *place,
                                app_waste_year_t *out, size_t chunk, bool fail_at_end)
{
    fixture_t fixture = {json, 0, strlen(json), chunk, fail_at_end};
    app_waste_reader_t reader = {read_fixture, rewind_fixture, &fixture};
    return app_waste_vertikal.extract(reader, 2027, place, out);
}

static void test_provider(void)
{
    assert(app_waste_provider_find("vertikal") == &app_waste_vertikal);
    assert(!app_waste_provider_find("mohu") && !app_waste_provider_find(NULL));
    const char *fixture = "{\"year\":2027,\"towns\":[{\"n\":\"Kisv\u00e1ros\",\"s\":0},"
        "{\"u\":[[\"\u00c1rp\u00e1d utca\",[0,1]],[\"Fő út\",[1]]],\"n\":\"Veresegyh\\u00e1z\"}],"
        "\"sch\":[{\"k\":\"A\",\"d\":{\"v\":[101,108,108],\"s\":[101],\"z\":[],\"f\":[115]}},"
        "{\"d\":{\"v\":[102],\"s\":[109],\"z\":[401],\"f\":[110]},\"k\":\"B\"}],"
        "\"extra\":[null,true,false,1.5e-2,\"\\ud83c\\udf32\",{}]}";
    app_waste_year_t out = {0};
    app_waste_place_t place = {"Veresegyház", "Árpád utca", "A"};
    for (size_t chunk = 1; chunk < 32; ++chunk) {
        assert(parse(fixture, &place, &out, chunk, false) == APP_WASTE_OK);
        assert(out.year == 2027 && out.days[0] == (APP_WASTE_MIXED | APP_WASTE_RECYCLING));
        assert(out.days[7] == APP_WASTE_MIXED && out.days[14] == APP_WASTE_TREE && !out.days[1]);
    }
    place.district = "B";
    assert(parse(fixture, &place, &out, 8, false) == APP_WASTE_OK);
    assert(out.days[1] == APP_WASTE_MIXED && out.days[8] == APP_WASTE_RECYCLING);
    app_waste_year_t saved = out;
    place.district = NULL;
    assert(parse(fixture, &place, &out, 1, false) == APP_WASTE_NEED_DISTRICT);
    assert(!memcmp(&saved, &out, sizeof out));
    place.district = "Ismeretlen";
    assert(parse(fixture, &place, &out, 3, false) == APP_WASTE_NOT_FOUND);
    assert(!memcmp(&saved, &out, sizeof out));
    place.street = "Nincs";
    assert(parse(fixture, &place, &out, 5, false) == APP_WASTE_NOT_FOUND);
    place = (app_waste_place_t){"Kisváros", NULL, NULL};
    assert(parse(fixture, &place, &out, 5, false) == APP_WASTE_OK);
    assert(out.days[0] == 3);
    place = (app_waste_place_t){"Veresegyház", "Fő út", NULL};
    assert(parse(fixture, &place, &out, 2, false) == APP_WASTE_OK);
    assert(out.days[1] == 1);
    saved = out;
    assert(parse(fixture, &place, &out, 5, true) == APP_WASTE_IO_ERROR);
    assert(!memcmp(&saved, &out, sizeof out));
    char url[128];
    assert(app_waste_vertikal.url(2027, url, sizeof url));
    assert(strstr(url, "/data-2027.json"));
    assert(!app_waste_vertikal.url(2027, url, 8));
    const char *reordered = "{\"sch\":[{\"d\":{\"f\":[101]},\"k\":\"B\"}],"
                            "\"towns\":[{\"u\":[[\"Fő út\",[0]]],\"n\":\"Veresegyház\"}],\"year\":2027}";
    assert(parse(reordered, &place, &out, 2, false) == APP_WASTE_OK);
    assert(out.days[0] == APP_WASTE_TREE);
    saved = out;
    const char *bad[] = {
        "{}", "{\"year\":2027,\"towns\":[],\"sch\":[]}",
        "{\"year\":2026,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{}}]}",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":1}],\"sch\":[{\"d\":{}}]}",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{\"f\":[229]}}]}",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{\"f\":[101,]}}]}",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{}}]}x",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{}}]",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{\"f\":[429496729600]}}]}",
        "{\"year\":2027,\"towns\":[{\"n\":\"Veresegyház\",\"s\":0}],\"sch\":[{\"d\":{\"f\":[101],\"f\":[102]}}]}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        assert(parse(bad[i], &place, &out, 3, false) == APP_WASTE_INVALID_FILE);
        assert(!memcmp(&saved, &out, sizeof out));
    }
}

typedef struct {
    char names[4][APP_WASTE_MAX_NAME];
    unsigned count, limit;
} names_t;

static bool add_name(void *context, const char *name)
{
    names_t *names = context;
    if (names->count == names->limit) return false;
    assert(names->count < 4);
    strcpy(names->names[names->count++], name);
    return true;
}

static app_waste_result_t enumerate(const char *json, app_waste_location_level_t level,
                                    const app_waste_place_t *place, names_t *names)
{
    fixture_t fixture = {json, 0, strlen(json), 3, false};
    app_waste_reader_t reader = {read_fixture, rewind_fixture, &fixture};
    return app_waste_vertikal.locations(reader, 2027, level, place, add_name, names);
}

static void test_locations(void)
{
    const char *json = "{\"sch\":[{\"k\":\"Körzet 1\",\"d\":{}},{\"d\":{},\"k\":\"Körzet 2\"}],"
                       "\"towns\":[{\"u\":[[\"Fő út\",[0,1]],[\"Kis utca\",[1]]],\"n\":\"A város\"},"
                       "{\"n\":\"B\",\"s\":0}],\"year\":2027}";
    names_t names = {.limit = 4};
    assert(enumerate(json, APP_WASTE_TOWNS, NULL, &names) == APP_WASTE_OK);
    assert(names.count == 2 && !strcmp(names.names[0], "A város") && !strcmp(names.names[1], "B"));
    app_waste_place_t place = {"A város", NULL, NULL};
    names.count = 0;
    assert(enumerate(json, APP_WASTE_STREETS, &place, &names) == APP_WASTE_OK);
    assert(names.count == 2 && !strcmp(names.names[0], "Fő út") && !strcmp(names.names[1], "Kis utca"));
    names.count = 0;
    place.street = "Fő út";
    assert(enumerate(json, APP_WASTE_DISTRICTS, &place, &names) == APP_WASTE_OK);
    assert(names.count == 2 && !strcmp(names.names[0], "Körzet 1") && !strcmp(names.names[1], "Körzet 2"));
    names.count = 0;
    place.street = "Kis utca";
    assert(enumerate(json, APP_WASTE_DISTRICTS, &place, &names) == APP_WASTE_OK && !names.count);
    place.town = "Nincs";
    assert(enumerate(json, APP_WASTE_STREETS, &place, &names) == APP_WASTE_NOT_FOUND);
    place.town = "B";
    place.street = NULL;
    assert(enumerate(json, APP_WASTE_STREETS, &place, &names) == APP_WASTE_OK && !names.count);
    assert(enumerate(json, APP_WASTE_DISTRICTS, &place, &names) == APP_WASTE_OK && !names.count);
    names.limit = 1;
    assert(enumerate(json, APP_WASTE_TOWNS, NULL, &names) == APP_WASTE_CANCELLED && names.count == 1);
}

static void test_summary(void)
{
    app_waste_year_t old = {.year = 2026}, next = {.year = 2027};
    assert(app_waste_year_add(&old, 1231, APP_WASTE_MIXED));
    assert(app_waste_year_add(&next, 101, APP_WASTE_RECYCLING));
    assert(app_waste_year_add(&next, 101, APP_WASTE_GREEN));
    assert(app_waste_year_add(&next, 129, APP_WASTE_GREEN));
    assert(app_waste_year_add(&next, 130, APP_WASTE_TREE));
    assert(!app_waste_year_add(&next, 229, APP_WASTE_MIXED));
    assert(!app_waste_year_add(&next, 132, APP_WASTE_MIXED));
    assert(!app_waste_year_add(&next, 101, 16));
    app_waste_summary_t s;
    assert(app_waste_summarize(&old, &next, 20261231, 479, 480, &s));
    assert(s.active == 7 && s.today_known && s.tomorrow_known && s.window_complete);
    assert(s.count == 3 && s.events[0].date == 20261231 && s.events[1].date == 20270101);
    assert(s.events[1].kinds == 6 && s.events[2].date == 20270129);
    assert(s.next[0] == 20261231 && s.next[1] == 20270101 && s.next[2] == 20270101);
    assert(s.next[3] == 20270130 && s.coverage_through == 20271231);
    assert(app_waste_summarize(&old, &next, 20261231, 480, 480, &s));
    assert(s.active == 6); /* A mai szállítás jelzése megszűnik, a holnapi nem. */
    assert(app_waste_summarize(&old, NULL, 20261231, 480, 480, &s));
    assert(!s.active && s.today_known && !s.tomorrow_known && !s.window_complete);
    assert(s.coverage_through == 20261231 && !s.next[1]);
    assert(app_waste_summarize(NULL, &next, 20261231, 600, 480, &s));
    assert(s.active == 6 && !s.today_known && s.tomorrow_known && !s.coverage_through);
    assert(app_waste_summarize(NULL, NULL, 20261231, 600, 480, &s));
    assert(!s.active && !s.count && !s.today_known && !s.tomorrow_known);
    assert(!app_waste_summarize(&old, &next, 20261232, 0, 480, &s));
    assert(app_waste_date_next(20280228) == 20280229);
    assert(app_waste_date_next(20280229) == 20280301);
    assert(app_waste_date_next(21000228) == 21000301);
    app_waste_year_t leap = {.year = 2028};
    assert(app_waste_year_add(&leap, 229, APP_WASTE_GREEN));
    assert(app_waste_year_add(&leap, 1231, APP_WASTE_TREE));
    assert(leap.days[59] == APP_WASTE_GREEN && leap.days[365] == APP_WASTE_TREE);
    assert(app_waste_year_valid(&leap));
    next.days[365] = 4;
    assert(!app_waste_year_valid(&next));
}

static void test_cache(void)
{
    const uint64_t stamp = UINT64_C(1798588800);
    app_waste_place_t place = {"Veresegyház", "Fő út", "A"};
    app_waste_year_t source = {.year = 2027};
    assert(sizeof source == 374);
    assert(app_waste_year_add(&source, 101, APP_WASTE_MIXED | APP_WASTE_TREE));
    static uint8_t bytes[APP_WASTE_CACHE_MAX];
    size_t size = app_waste_cache_encode("vertikal", &place, &source, stamp, bytes, sizeof bytes);
    assert(size && size < sizeof bytes && bytes[4] == 1);
    app_waste_year_t result = {0};
    uint64_t sync = 0;
    assert(app_waste_cache_decode("vertikal", &place, 2027, bytes, size, &result, &sync));
    assert(sync == stamp && !memcmp(&source, &result, sizeof source));
    assert(!app_waste_cache_decode("vertikal", &place, 2026, bytes, size, &result, &sync));
    assert(!app_waste_cache_decode("other", &place, 2027, bytes, size, &result, &sync));
    const app_waste_place_t wrong = {"Veresegyház", "Fő út", "B"};
    assert(!app_waste_cache_decode("vertikal", &wrong, 2027, bytes, size, &result, &sync));
    assert(!app_waste_cache_decode("vertikal", &place, 2027, bytes, size - 1, &result, &sync));
    assert(!memcmp(&source, &result, sizeof source) && sync == stamp);
    for (size_t i = 0; i < size; ++i) {
        bytes[i] ^= 0x80;
        assert(!app_waste_cache_decode("vertikal", &place, 2027, bytes, size, &result, &sync));
        bytes[i] ^= 0x80;
    }
    assert(!memcmp(&source, &result, sizeof source) && sync == stamp);
    assert(!app_waste_cache_encode("vertikal", &place, &source, 0, bytes, sizeof bytes));
    assert(!app_waste_cache_encode("vertikal", &place, &source, stamp, bytes, size - 1));
    assert(!app_waste_cache_stale(stamp + APP_WASTE_STALE_SECONDS - 1, stamp));
    assert(app_waste_cache_stale(stamp + APP_WASTE_STALE_SECONDS, stamp));
    assert(!app_waste_cache_stale(stamp - 1, stamp));
    app_waste_refresh_state_t state = {stamp, 20261230, true};
    assert(!app_waste_refresh_due(true, false, false, stamp + 3600, 20261230, 200, true, &state));
    assert(!app_waste_refresh_due(true, false, false, stamp + 86400, 20261231, 179, true, &state));
    assert(app_waste_refresh_due(true, false, false, stamp + 86400, 20261231, 180, true, &state));
    assert(app_waste_refresh_due(true, false, true, stamp + 60, 20261230, 200, true, &state));
    assert(!app_waste_refresh_due(true, true, true, stamp + 60, 20261230, 200, true, &state));
    assert(!app_waste_refresh_due(false, false, true, stamp + 60, 20261230, 200, true, &state));
    assert(!app_waste_refresh_due(true, false, true, 0, 20261230, 200, true, &state));
    state.success = false;
    assert(!app_waste_refresh_due(true, false, false, stamp + APP_WASTE_RETRY_SECONDS - 1,
                                  20261230, 200, true, &state));
    assert(app_waste_refresh_due(true, false, false, stamp + APP_WASTE_RETRY_SECONDS,
                                 20261230, 200, true, &state));
    assert(app_waste_refresh_due(true, false, false, stamp, 20261230, 50, false, NULL));
}

static void test_extended_calendar(void)
{
    /* A közös modellnek nem szabad a lekérdezési ablakon kívüli napokat üresnek tekintenie. */
    app_waste_year_t a = {.year = 2026, .first_day = 361, .last_day = 365,
        .supported = APP_WASTE_MIXED | APP_WASTE_PAPER | APP_WASTE_PLASTIC_METAL | APP_WASTE_GLASS | APP_WASTE_BIO};
    app_waste_year_t b = {.year = 2027, .first_day = 1, .last_day = 14, .supported = a.supported};
    assert(!app_waste_year_add(&a, 1225, APP_WASTE_MIXED));
    assert(!app_waste_year_add(&a, 1231, APP_WASTE_GREEN));
    assert(app_waste_year_add(&a, 1231, APP_WASTE_PAPER | APP_WASTE_PLASTIC_METAL));
    assert(app_waste_year_add(&b, 101, APP_WASTE_GLASS | APP_WASTE_BIO));
    assert(!app_waste_year_add(&b, 115, APP_WASTE_GLASS));
    app_waste_summary_t s;
    assert(app_waste_summarize(&a, &b, 20261231, 479, 480, &s));
    assert(s.supported == a.supported && s.today_known && s.tomorrow_known && !s.window_complete);
    assert(s.active == (APP_WASTE_PAPER | APP_WASTE_PLASTIC_METAL | APP_WASTE_GLASS | APP_WASTE_BIO));
    assert(s.coverage_through == 20270114 && s.next[4] == 20261231 && s.next[7] == 20270101);
    assert(app_waste_summarize(&a, &b, 20270115, 479, 480, &s));
    assert(!s.today_known && !s.tomorrow_known && !s.active);
    const app_waste_place_t place = {"Minta", "Példa utca", "1"};
    static uint8_t bytes[APP_WASTE_CACHE_MAX];
    uint64_t stamp = UINT64_C(1798588800), sync = 0;
    size_t size = app_waste_cache_encode("test", &place, &a, stamp, bytes, sizeof bytes);
    assert(size && bytes[4] == 2);
    app_waste_year_t decoded = {0};
    assert(app_waste_cache_decode("test", &place, 2026, bytes, size, &decoded, &sync));
    assert(decoded.year == a.year && decoded.first_day == a.first_day && decoded.last_day == a.last_day &&
           decoded.supported == a.supported && !memcmp(decoded.days, a.days, sizeof a.days) && sync == stamp);
    for (size_t i = 0; i < size; ++i) {
        bytes[i] ^= 0x80;
        assert(!app_waste_cache_decode("test", &place, 2026, bytes, size, &decoded, &sync));
        bytes[i] ^= 0x80;
    }
    assert(!app_waste_cache_decode("vertikal", &place, 2026, bytes, size, &decoded, &sync));
    a.days[0] = APP_WASTE_PAPER;
    assert(!app_waste_year_valid(&a));
}

static int read_file(void *context, uint8_t *buffer, size_t capacity)
{
    FILE *f = context;
    size_t n = fread(buffer, 1, capacity, f);
    return !n && ferror(f) ? -1 : (int)n;
}

static bool rewind_file(void *context)
{
    return fseek(context, 0, SEEK_SET) == 0;
}

/* Opcionális, a valódi szolgáltatói fájllal végzett helyi ellenőrzés.
 * A szolgáltató adata nem kerül a tesztfixture-be vagy a repóba. */
int main(int argc, char **argv)
{
    if (argc == 6) {
        FILE *file = fopen(argv[1], "rb");
        if (!file) return 1;
        app_waste_reader_t reader = {read_file, rewind_file, file};
        app_waste_place_t place = {argv[3], *argv[4] ? argv[4] : NULL, *argv[5] ? argv[5] : NULL};
        app_waste_year_t year;
        app_waste_result_t result = app_waste_vertikal.extract(reader, (unsigned)atoi(argv[2]), &place, &year);
        fclose(file);
        if (result != APP_WASTE_OK) return 10 + result;
        for (size_t i = 0; i < sizeof year.days; ++i) printf("%x", year.days[i]);
        puts("");
        return 0;
    }
    test_provider();
    test_summary();
    test_locations();
    test_cache();
    test_extended_calendar();
    puts("Waste calendar tests passed");
    return 0;
}
