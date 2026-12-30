#include "app_waste_manual.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static app_waste_manual_t manual, decoded;
static uint8_t bytes[APP_WASTE_MANUAL_SIZE];

int main(int argc, char **argv)
{
    /* A JS-kódolót és a firmware-dekódolót ugyanazzal a valódi bájtfolyammal teszteljük. */
    if (argc == 2) {
        FILE *f = fopen(argv[1], "rb");
        assert(f && fread(bytes, 1, sizeof bytes, f) == sizeof bytes && fgetc(f) == EOF);
        fclose(f);
        assert(app_waste_manual_decode(bytes, sizeof bytes, &decoded));
        assert(decoded.revision == 42 && decoded.years[0].year == 2026);
        assert(decoded.supported == (APP_WASTE_MIXED | APP_WASTE_PAPER));
        assert(decoded.years[0].days[1][0] == APP_WASTE_MIXED);
        assert(decoded.years[1].days[4][30] == APP_WASTE_PAPER);
        assert(app_waste_manual_encode(&decoded, bytes, sizeof bytes));
        f = fopen(argv[1], "rb");
        assert(f);
        for (size_t i = 0; i < sizeof bytes; ++i) assert(fgetc(f) == bytes[i]);
        fclose(f);
        puts("PASS: JavaScript/C manual calendar byte-for-byte codec");
        return 0;
    }
    app_waste_manual_init(&manual, 2027);
    assert(manual.years[0].year == 2027 && manual.years[1].year == 2028);
    assert(!manual.years[0].ready && manual.supported == APP_WASTE_LEGACY_ALL);
    manual.revision = 42;
    manual.supported = APP_WASTE_PAPER | APP_WASTE_BIO;
    manual.years[0].ready = true;
    manual.years[0].days[2][364] = APP_WASTE_PAPER | APP_WASTE_GLASS;
    manual.years[0].days[3][364] = APP_WASTE_PAPER;
    manual.years[0].rules[7] = APP_WASTE_PAPER;
    manual.years[1].ready = true;
    manual.years[1].days[4][59] = APP_WASTE_BIO;
    manual.years[1].days[0][365] = APP_WASTE_GLASS;
    assert(app_waste_manual_encode(&manual, bytes, sizeof bytes));
    assert(app_waste_manual_decode(bytes, sizeof bytes, &decoded));
    assert(decoded.revision == 42 && decoded.supported == manual.supported);
    assert(!memcmp(decoded.years[0].days, manual.years[0].days, sizeof manual.years[0].days));
    assert(!memcmp(decoded.years[0].rules, manual.years[0].rules, sizeof manual.years[0].rules));
    app_waste_year_t a, b;
    app_waste_manual_summary_year(&decoded.years[0], decoded.supported, &a);
    app_waste_manual_summary_year(&decoded.years[1], decoded.supported, &b);
    assert(app_waste_year_valid(&a) && app_waste_year_valid(&b));
    assert(a.days[364] == APP_WASTE_PAPER);   /* Kikapcsolt üveg megmarad, de nem látszik. */
    assert(b.days[59] == APP_WASTE_BIO && !b.days[365]);
    app_waste_summary_t s;
    assert(app_waste_summarize(&a, &b, 20271230, 600, 480, &s));
    assert(s.active == APP_WASTE_PAPER && s.supported == manual.supported);
    assert(s.next[7] == 20280229 && s.window_complete);
    for (size_t i = 0; i < sizeof bytes; ++i) {
        bytes[i] ^= 0x80;
        assert(!app_waste_manual_decode(bytes, sizeof bytes, &decoded));
        bytes[i] ^= 0x80;
    }
    assert(!app_waste_manual_decode(bytes, sizeof bytes - 1, &decoded));
    assert(decoded.revision == 42);
    app_waste_manual_rebase(&decoded, 2028);
    assert(decoded.years[0].year == 2028 && decoded.years[0].ready &&
           decoded.years[0].days[4][59] == APP_WASTE_BIO);
    assert(decoded.years[1].year == 2029 && !decoded.years[1].ready);
    assert(decoded.revision == 42 && decoded.supported == manual.supported);
    app_waste_manual_summary_year(&decoded.years[1], decoded.supported, &b);
    assert(!b.year);
    assert(app_waste_manual_encode(&decoded, bytes, sizeof bytes));
    decoded.years[0].days[0][365] = APP_WASTE_TREE;
    assert(app_waste_manual_encode(&decoded, bytes, sizeof bytes)); /* szökőév */
    decoded.years[1].days[0][365] = APP_WASTE_TREE;
    assert(!app_waste_manual_encode(&decoded, bytes, sizeof bytes));
    decoded.years[1].ready = true;
    assert(!app_waste_manual_encode(&decoded, bytes, sizeof bytes)); /* nem szökőév */
    puts("PASS: custom calendar CRC, year rollover, preserved disabled types, bounds, no partial decode");
}
