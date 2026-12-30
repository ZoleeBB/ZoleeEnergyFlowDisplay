/* A VERTIKAL éves JSON-formátumának kis memóriaigényű olvasója.
 * A formátum és az URL megismeréséhez: tamasmarton/ha-hulladeknaptar,
 * custom_components/hulladeknaptar/{schedule,source,const}.py (MIT).
 * Önálló C-megvalósítás: nincs Python, cJSON-fa vagy teljes fájlpuffer. */
#include "app_waste_provider.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DISTRICTS 16U
#define MAX_DEPTH 16U
#define READ_BUFFER 1024U
#define MAX_FILE_SIZE (1024U * 1024U)

typedef struct {
    app_waste_reader_t source;
    size_t pos, size, total;
    bool eof, io_error, too_large;
    uint8_t bytes[READ_BUFFER];
} parser_t;

typedef struct {
    unsigned ids[MAX_DISTRICTS];
    unsigned count;
    bool town_found;
    bool street_found;
} selection_t;

static int peek(parser_t *p)
{
    if (p->pos == p->size && !p->eof) {
        int n = p->source.read(p->source.context, p->bytes, sizeof p->bytes);
        p->pos = p->size = 0;
        if (n <= 0 || (size_t)n > sizeof p->bytes) {
            p->io_error = n < 0 || (n > 0 && (size_t)n > sizeof p->bytes);
            p->eof = true;
        } else {
            p->total += (size_t)n;
            if (p->total > MAX_FILE_SIZE) {
                p->too_large = p->eof = true;
            } else {
                p->size = (size_t)n;
            }
        }
    }
    return p->pos < p->size ? p->bytes[p->pos] : -1;
}

static int take(parser_t *p)
{
    int c = peek(p);
    if (c >= 0) ++p->pos;
    return c;
}

static void whitespace(parser_t *p)
{
    int c;
    while ((c = peek(p)) == ' ' || c == '\r' || c == '\n' || c == '\t') ++p->pos;
}

static bool accept(parser_t *p, int c)
{
    whitespace(p);
    if (peek(p) != c) return false;
    ++p->pos;
    return true;
}

static bool digit(int c)
{
    return c >= '0' && c <= '9';
}

static bool read_uint(parser_t *p, unsigned *value)
{
    whitespace(p);
    int c = take(p);
    if (!digit(c)) return false;
    unsigned n = (unsigned)(c - '0');
    if (!n && digit(peek(p))) return false;
    while (digit(peek(p))) {
        unsigned d = (unsigned)(take(p) - '0');
        if (n > (UINT_MAX - d) / 10) return false;
        n = n * 10 + d;
    }
    *value = n;
    return true;
}

static bool hex4(parser_t *p, unsigned *value)
{
    unsigned n = 0;
    for (unsigned i = 0; i < 4; ++i) {
        int c = take(p);
        if (digit(c)) c -= '0';
        else if (c >= 'a' && c <= 'f') c = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') c = c - 'A' + 10;
        else return false;
        n = n * 16 + (unsigned)c;
    }
    *value = n;
    return true;
}

static bool byte_out(char *out, size_t cap, size_t *used, unsigned byte)
{
    if (!out) return true;
    if (!byte || *used >= cap - 1) return false;
    out[(*used)++] = (char)byte;
    return true;
}

static bool unicode_out(char *out, size_t cap, size_t *used, unsigned code)
{
    if (code < 0x80) return byte_out(out, cap, used, code);
    if (code < 0x800) return byte_out(out, cap, used, 0xc0 | (code >> 6)) &&
                             byte_out(out, cap, used, 0x80 | (code & 63));
    if (code < 0x10000) return byte_out(out, cap, used, 0xe0 | (code >> 12)) &&
                               byte_out(out, cap, used, 0x80 | ((code >> 6) & 63)) &&
                               byte_out(out, cap, used, 0x80 | (code & 63));
    return byte_out(out, cap, used, 0xf0 | (code >> 18)) &&
           byte_out(out, cap, used, 0x80 | ((code >> 12) & 63)) &&
           byte_out(out, cap, used, 0x80 | ((code >> 6) & 63)) &&
           byte_out(out, cap, used, 0x80 | (code & 63));
}

static bool string(parser_t *p, char *out, size_t cap)
{
    if (!accept(p, '"')) return false;
    size_t used = 0;
    for (;;) {
        int c = take(p);
        if (c < 32) return false;
        if (c == '"') {
            if (out) out[used] = '\0';
            return true;
        }
        if (c == '\\') {
            c = take(p);
            switch (c) {
                case '"': case '\\': case '/': break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case 'u': {
                    unsigned code, low;
                    if (!hex4(p, &code)) return false;
                    if (code >= 0xd800 && code <= 0xdbff) {
                        if (take(p) != '\\' || take(p) != 'u' || !hex4(p, &low) ||
                            low < 0xdc00 || low > 0xdfff) return false;
                        code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
                    } else if (code >= 0xdc00 && code <= 0xdfff) {
                        return false;
                    }
                    if (!unicode_out(out, cap, &used, code)) return false;
                    continue;
                }
                default: return false;
            }
        } else if (c >= 0x80) {
            /* A nyers UTF-8 is érvényes legyen; az escape-elt és a natív
             * ékezetes cím azonos bájtsorozattá alakul. */
            unsigned lead = (unsigned)c, code, rest, minimum;
            if (lead >= 0xc2 && lead <= 0xdf) {
                code = lead & 31; rest = 1; minimum = 0x80;
            } else if (lead >= 0xe0 && lead <= 0xef) {
                code = lead & 15; rest = 2; minimum = 0x800;
            } else if (lead >= 0xf0 && lead <= 0xf4) {
                code = lead & 7; rest = 3; minimum = 0x10000;
            } else return false;
            while (rest--) {
                c = take(p);
                if (c < 0x80 || c > 0xbf) return false;
                code = (code << 6) | ((unsigned)c & 63);
            }
            if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ||
                !unicode_out(out, cap, &used, code)) return false;
            continue;
        }
        if (!byte_out(out, cap, &used, (unsigned)c)) return false;
    }
}

static bool literal(parser_t *p, const char *s)
{
    while (*s) if (take(p) != *s++) return false;
    return true;
}

static bool skip_number(parser_t *p)
{
    if (peek(p) == '-') take(p);
    int c = take(p);
    if (!digit(c)) return false;
    if (c != '0') while (digit(peek(p))) take(p);
    if (peek(p) == '.') {
        take(p);
        if (!digit(take(p))) return false;
        while (digit(peek(p))) take(p);
    }
    c = peek(p);
    if (c == 'e' || c == 'E') {
        take(p);
        c = peek(p);
        if (c == '+' || c == '-') take(p);
        if (!digit(take(p))) return false;
        while (digit(peek(p))) take(p);
    }
    return true;
}

static bool skip_value(parser_t *p, unsigned depth)
{
    if (depth > MAX_DEPTH) return false;
    whitespace(p);
    int c = peek(p);
    if (c == '"') return string(p, NULL, 0);
    if (c == 'n') return literal(p, "null");
    if (c == 't') return literal(p, "true");
    if (c == 'f') return literal(p, "false");
    if (c == '-' || digit(c)) return skip_number(p);
    if (c != '[' && c != '{') return false;
    take(p);
    int end = c == '[' ? ']' : '}';
    if (accept(p, end)) return true;
    do {
        if (c == '{' && (!string(p, NULL, 0) || !accept(p, ':'))) return false;
        if (!skip_value(p, depth + 1)) return false;
        if (accept(p, end)) return true;
    } while (accept(p, ','));
    return false;
}

static bool indices(parser_t *p, selection_t *s, bool keep)
{
    if (!accept(p, '[')) return false;
    if (accept(p, ']')) return true;
    do {
        unsigned n;
        if (!read_uint(p, &n)) return false;
        if (keep) {
            if (s->count >= MAX_DISTRICTS) return false;
            for (unsigned i = 0; i < s->count; ++i) if (s->ids[i] == n) return false;
            s->ids[s->count++] = n;
        }
        if (accept(p, ']')) return true;
    } while (accept(p, ','));
    return false;
}

static bool streets(parser_t *p, const app_waste_place_t *place, selection_t *s)
{
    if (!accept(p, '[')) return false;
    if (accept(p, ']')) return true;
    do {
        char name[APP_WASTE_MAX_NAME];
        if (!accept(p, '[') || !string(p, name, sizeof name) || !accept(p, ',')) return false;
        bool match = place->street && !strcmp(name, place->street);
        if (match && s->street_found) return false;
        if (!indices(p, s, match) || !accept(p, ']')) return false;
        if (match) s->street_found = true;
        if (accept(p, ']')) return true;
    } while (accept(p, ','));
    return false;
}

static bool town(parser_t *p, const app_waste_place_t *place, selection_t *result)
{
    if (!accept(p, '{')) return false;
    bool has_name = false, has_index = false, has_streets = false, match = false;
    unsigned index = 0;
    selection_t s = {0};
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        if (!strcmp(key, "n")) {
            if (has_name || !string(p, key, sizeof key) || !*key) return false;
            has_name = true;
            match = !strcmp(key, place->town);
        } else if (!strcmp(key, "s")) {
            if (has_index || !read_uint(p, &index)) return false;
            has_index = true;
        } else if (!strcmp(key, "u")) {
            if (has_streets || !streets(p, place, &s)) return false;
            has_streets = true;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) {
            if (!has_name || has_index == has_streets) return false;
            if (match) {
                if (result->town_found) return false;
                *result = s;
                result->town_found = true;
                if (has_index) {
                    result->street_found = true;
                    result->count = 1;
                    result->ids[0] = index;
                }
            }
            return true;
        }
    } while (accept(p, ','));
    return false;
}

static bool towns(parser_t *p, const app_waste_place_t *place, selection_t *s)
{
    if (!accept(p, '[') || accept(p, ']')) return false;
    do {
        if (!town(p, place, s)) return false;
        if (accept(p, ']')) return true;
    } while (accept(p, ','));
    return false;
}

static uint8_t kind(const char *key)
{
    if (key[0] && !key[1]) {
        switch (key[0]) {
            case 'v': return APP_WASTE_MIXED;
            case 's': return APP_WASTE_RECYCLING;
            case 'z': return APP_WASTE_GREEN;
            case 'f': return APP_WASTE_TREE;
        }
    }
    return 0;
}

static bool collection_days(parser_t *p, app_waste_year_t *year, uint8_t mask)
{
    if (!accept(p, '[')) return false;
    if (accept(p, ']')) return true;
    do {
        unsigned day;
        if (!read_uint(p, &day) || !app_waste_year_add(year, day, mask)) return false;
        if (accept(p, ']')) return true;
    } while (accept(p, ','));
    return false;
}

static bool days(parser_t *p, app_waste_year_t *year)
{
    if (!accept(p, '{')) return false;
    if (accept(p, '}')) return true;
    uint8_t seen = 0;
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        uint8_t mask = kind(key);
        if (mask) {
            if ((seen & mask) || !collection_days(p, year, mask)) return false;
            seen |= mask;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) return true;
    } while (accept(p, ','));
    return false;
}

static bool district(parser_t *p, unsigned year, const app_waste_place_t *place,
                     unsigned choices, app_waste_year_t *out, bool *match)
{
    if (!accept(p, '{')) return false;
    bool has_name = false, has_days = false;
    bool name_matches = false;
    app_waste_year_t entry = {.year = (uint16_t)year};
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        if (!strcmp(key, "k")) {
            if (has_name || !string(p, key, sizeof key)) return false;
            has_name = true;
            name_matches = place->district && !strcmp(key, place->district);
        } else if (!strcmp(key, "d")) {
            if (has_days || !days(p, &entry)) return false;
            has_days = true;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) {
            if (!has_days) return false;
            if (choices == 1 || name_matches) {
                if (*match) return false;
                *out = entry;
                *match = true;
            }
            return true;
        }
    } while (accept(p, ','));
    return false;
}

static bool schedules(parser_t *p, unsigned year, const app_waste_place_t *place,
                      const selection_t *selection, app_waste_year_t *out, bool *match)
{
    if (!accept(p, '[') || accept(p, ']')) return false;
    unsigned index = 0, found = 0;
    do {
        bool target = false;
        for (unsigned i = 0; i < selection->count; ++i) {
            if (selection->ids[i] == index) { target = true; break; }
        }
        if (target) {
            ++found;
            if (!district(p, year, place, selection->count, out, match)) return false;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, ']')) return found == selection->count;
        if (index == UINT_MAX) return false;
        ++index;
    } while (accept(p, ','));
    return false;
}

/* A szolgáltató mezősorrendje normál esetben year/towns/sch. Ha megváltozik,
 * egyetlen újraolvasással megoldjuk, teljes fájlpuffer nélkül. */
static bool document(parser_t *p, unsigned year, const app_waste_place_t *place,
                     selection_t *selection, app_waste_year_t *out, bool already_selected,
                     bool *deferred, bool *match)
{
    bool has_year = false, has_towns = false, has_schedules = false;
    if (!accept(p, '{')) return false;
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        if (!strcmp(key, "year")) {
            unsigned actual;
            if (has_year || !read_uint(p, &actual) || actual != year) return false;
            has_year = true;
        } else if (!strcmp(key, "towns")) {
            if (has_towns) return false;
            if (already_selected) {
                if (!skip_value(p, 0)) return false;
            } else if (!towns(p, place, selection)) return false;
            has_towns = true;
        } else if (!strcmp(key, "sch")) {
            if (has_schedules) return false;
            if (has_towns || already_selected) {
                if (!schedules(p, year, place, selection, out, match)) return false;
            } else {
                if (!skip_value(p, 0)) return false;
                *deferred = true;
            }
            has_schedules = true;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) {
            whitespace(p);
            return has_year && has_towns && has_schedules && peek(p) == -1 && !p->io_error && !p->too_large;
        }
    } while (accept(p, ','));
    return false;
}

static app_waste_result_t extract(app_waste_reader_t reader, unsigned year,
                                  const app_waste_place_t *place, app_waste_year_t *out)
{
    if (!reader.read || !place || !place->town || !*place->town || !out ||
        year < 2000 || year > 9999) return APP_WASTE_INVALID_FILE;
    parser_t *p = calloc(1, sizeof *p);
    if (!p) return APP_WASTE_NO_MEMORY;
    p->source = reader;
    selection_t selection = {0};
    app_waste_year_t candidate = {0};
    bool deferred = false, match = false;
    bool ok = document(p, year, place, &selection, &candidate, false, &deferred, &match);
    if (ok && deferred && selection.count) {
        if (!reader.rewind || !reader.rewind(reader.context)) {
            p->io_error = true;
            ok = false;
        } else {
            memset(p, 0, sizeof *p);
            p->source = reader;
            ok = document(p, year, place, &selection, &candidate, true, &deferred, &match);
        }
    }
    app_waste_result_t result;
    if (p->io_error) result = APP_WASTE_IO_ERROR;
    else if (!ok) result = APP_WASTE_INVALID_FILE;
    else if (!selection.town_found || !selection.street_found || !selection.count) result = APP_WASTE_NOT_FOUND;
    else if (selection.count > 1 && (!place->district || !*place->district)) result = APP_WASTE_NEED_DISTRICT;
    else if (!match) result = APP_WASTE_NOT_FOUND;
    else {
        *out = candidate;
        result = APP_WASTE_OK;
    }
    free(p);
    return result;
}

/* A beállítási oldal a neveket callbacken kapja: nincs állandó település-
 * vagy utcalista. Mezőfüggetlen sorrendhez az első átmenet a választott
 * település indexét vagy a körzetindexeket keresi, a második listáz. */
typedef struct {
    const app_waste_place_t *place;
    app_waste_location_level_t level;
    app_waste_location_fn emit;
    void *context;
    selection_t selection;
    unsigned town_index;
    bool town_found, cancelled;
} listing_t;

static bool emit_name(listing_t *list, const char *name)
{
    if (list->emit(list->context, name)) return true;
    list->cancelled = true;
    return false;
}

static bool list_streets(parser_t *p, listing_t *list)
{
    if (!accept(p, '[')) return false;
    if (accept(p, ']')) return true;
    do {
        char name[APP_WASTE_MAX_NAME];
        if (!accept(p, '[') || !string(p, name, sizeof name) || !*name || !accept(p, ',') ||
            !indices(p, NULL, false) || !accept(p, ']') || !emit_name(list, name)) return false;
        if (accept(p, ']')) return true;
    } while (accept(p, ','));
    return false;
}

static bool list_town(parser_t *p, listing_t *list, unsigned index, bool second)
{
    if (!accept(p, '{')) return false;
    bool has_name = false, has_index = false, has_streets = false;
    char name[APP_WASTE_MAX_NAME];
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        if (!strcmp(key, "n")) {
            if (has_name || !string(p, name, sizeof name) || !*name) return false;
            has_name = true;
        } else if (!strcmp(key, "s")) {
            unsigned district_index;
            if (has_index || !read_uint(p, &district_index)) return false;
            has_index = true;
        } else if (!strcmp(key, "u")) {
            if (has_streets) return false;
            if (second && list->town_index == index) {
                if (!list_streets(p, list)) return false;
            } else if (!skip_value(p, 0)) return false;
            has_streets = true;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) {
            if (!has_name || has_index == has_streets) return false;
            if (second) return true;
            if (list->level == APP_WASTE_TOWNS) return emit_name(list, name);
            if (!strcmp(name, list->place->town)) {
                if (list->town_found) return false;
                list->town_found = true;
                list->town_index = index;
            }
            return true;
        }
    } while (accept(p, ','));
    return false;
}

static bool list_towns(parser_t *p, listing_t *list, bool second)
{
    if (!accept(p, '[') || accept(p, ']')) return false;
    unsigned index = 0;
    do {
        if (!list_town(p, list, index, second)) return false;
        if (accept(p, ']')) return !second || list->town_index <= index;
        if (index == UINT_MAX) return false;
        ++index;
    } while (accept(p, ','));
    return false;
}

static bool list_district(parser_t *p, listing_t *list, unsigned year)
{
    if (!accept(p, '{')) return false;
    bool has_name = false, has_days = false;
    char name[APP_WASTE_MAX_NAME] = "";
    app_waste_year_t entry = {.year = (uint16_t)year};
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        if (!strcmp(key, "k")) {
            if (has_name || !string(p, name, sizeof name)) return false;
            has_name = true;
        } else if (!strcmp(key, "d")) {
            if (has_days || !days(p, &entry)) return false;
            has_days = true;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) {
            if (!has_days) return false;
            /* Egy teljes települést vagy egyetlen utcai körzetet nem kell
             * a felhasználónak külön megadnia. */
            if (list->selection.count == 1) return true;
            return *name && emit_name(list, name);
        }
    } while (accept(p, ','));
    return false;
}

static bool list_schedules(parser_t *p, listing_t *list, unsigned year)
{
    if (!accept(p, '[') || accept(p, ']')) return false;
    unsigned index = 0, found = 0;
    do {
        bool target = false;
        for (unsigned i = 0; i < list->selection.count; ++i) {
            if (list->selection.ids[i] == index) { target = true; break; }
        }
        if (target) {
            ++found;
            if (!list_district(p, list, year)) return false;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, ']')) return found == list->selection.count;
        if (index == UINT_MAX) return false;
        ++index;
    } while (accept(p, ','));
    return false;
}

static bool list_document(parser_t *p, unsigned year, listing_t *list, bool second)
{
    bool has_year = false, has_towns = false, has_schedules = false;
    if (!accept(p, '{')) return false;
    do {
        char key[APP_WASTE_MAX_NAME];
        if (!string(p, key, sizeof key) || !accept(p, ':')) return false;
        if (!strcmp(key, "year")) {
            unsigned actual;
            if (has_year || !read_uint(p, &actual) || actual != year) return false;
            has_year = true;
        } else if (!strcmp(key, "towns")) {
            if (has_towns) return false;
            if (list->level != APP_WASTE_DISTRICTS) {
                if (!list_towns(p, list, second)) return false;
            } else if (!second) {
                if (!towns(p, list->place, &list->selection)) return false;
            } else if (!skip_value(p, 0)) return false;
            has_towns = true;
        } else if (!strcmp(key, "sch")) {
            if (has_schedules) return false;
            if (second && list->level == APP_WASTE_DISTRICTS) {
                if (!list_schedules(p, list, year)) return false;
            } else if (!skip_value(p, 0)) return false;
            has_schedules = true;
        } else if (!skip_value(p, 0)) return false;
        if (accept(p, '}')) {
            whitespace(p);
            return has_year && has_towns && has_schedules && peek(p) == -1 &&
                   !p->io_error && !p->too_large;
        }
    } while (accept(p, ','));
    return false;
}

static app_waste_result_t locations(app_waste_reader_t reader, unsigned year,
                                    app_waste_location_level_t level, const app_waste_place_t *place,
                                    app_waste_location_fn emit, void *context)
{
    if (!reader.read || !emit || year < 2000 || year > 9999 ||
        (level != APP_WASTE_TOWNS && level != APP_WASTE_STREETS && level != APP_WASTE_DISTRICTS) ||
        (level != APP_WASTE_TOWNS && (!place || !place->town || !*place->town)))
        return APP_WASTE_INVALID_FILE;
    parser_t *p = calloc(1, sizeof *p);
    if (!p) return APP_WASTE_NO_MEMORY;
    p->source = reader;
    listing_t list = {.place = place, .level = level, .emit = emit, .context = context};
    bool ok = list_document(p, year, &list, false);
    bool found = level == APP_WASTE_TOWNS || (level == APP_WASTE_STREETS && list.town_found) ||
                 (level == APP_WASTE_DISTRICTS && list.selection.town_found &&
                  list.selection.street_found && list.selection.count);
    if (ok && found && level != APP_WASTE_TOWNS) {
        if (!reader.rewind || !reader.rewind(reader.context)) {
            p->io_error = true;
            ok = false;
        } else {
            memset(p, 0, sizeof *p);
            p->source = reader;
            ok = list_document(p, year, &list, true);
        }
    }
    app_waste_result_t result = list.cancelled ? APP_WASTE_CANCELLED :
        p->io_error ? APP_WASTE_IO_ERROR : !ok ? APP_WASTE_INVALID_FILE :
        !found ? APP_WASTE_NOT_FOUND : APP_WASTE_OK;
    free(p);
    return result;
}

static bool url(unsigned year, char *out, size_t capacity)
{
    if (!out || !capacity || year < 2000 || year > 9999) return false;
    int n = snprintf(out, capacity,
        "https://ugyfelszolgalat-vertikalgroup.hu/media/hulladeknaptar/data-%u.json", year);
    return n >= 0 && (size_t)n < capacity;
}

const app_waste_provider_t app_waste_vertikal = {
    .id = "vertikal",
    .supported = APP_WASTE_LEGACY_ALL,
    .url = url,
    .extract = extract,
    .locations = locations,
};
