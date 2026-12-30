#include "app_waste_display.h"
#include "app_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    app_waste_display_t display={.enabled=true,.visible=false,.stale=true,.last_sync=1798502400};
    app_waste_year_t a={.year=2026},b={.year=2027};
    assert(app_waste_year_add(&a,1231,APP_WASTE_MIXED));
    assert(app_waste_year_add(&b,101,APP_WASTE_RECYCLING|APP_WASTE_GREEN));
    assert(app_waste_year_add(&b,129,APP_WASTE_TREE));
    assert(app_waste_summarize(&a,&b,20261231,479,480,&display.summary));
    app_waste_display_name(display.town,"Gödöllő");
    app_waste_display_name(display.street,"Árvíztűrő tükörfúrógép");
    app_waste_display_name(display.district,"Körzet 1");
    uint8_t bytes[APP_WASTE_WIRE_SIZE];
    assert(app_waste_wire_encode(&display,bytes));
    assert(bytes[0] == 1);
    app_waste_display_t decoded;
    assert(app_waste_wire_decode(bytes,sizeof bytes,&decoded));
    assert(decoded.enabled&&!decoded.visible&&decoded.stale&&decoded.last_sync==display.last_sync);
    assert(decoded.summary.active==7&&decoded.summary.count==3&&decoded.summary.events[2].date==20270129);
    assert(!strcmp(decoded.town,display.town)&&!strcmp(decoded.street,display.street));
    assert(decoded.summary.next[3]==20270129);
    for(unsigned i=0;i<sizeof bytes;i++){
        bytes[i]^=1;assert(!app_waste_wire_decode(bytes,sizeof bytes,&decoded));bytes[i]^=1;
    }
    assert(!app_waste_wire_decode(bytes,sizeof bytes-1,&decoded));
    display.summary.supported = APP_WASTE_ALL;
    display.summary.active = APP_WASTE_ALL;
    display.summary.events[0].kinds = APP_WASTE_ALL;
    for (unsigned i = 4; i < APP_WASTE_KIND_COUNT; ++i) display.summary.next[i] = 20270101;
    assert(app_waste_wire_encode(&display, bytes) && bytes[0] == 2);
    assert(app_waste_wire_decode(bytes, sizeof bytes, &decoded));
    assert(decoded.summary.supported == APP_WASTE_ALL && decoded.summary.active == APP_WASTE_ALL);
    assert(decoded.summary.events[0].kinds == APP_WASTE_ALL);
    assert(!memcmp(display.summary.next, decoded.summary.next, sizeof display.summary.next));
    assert(!strcmp(display.town, decoded.town) && !strcmp(display.street, decoded.street));
    for (unsigned i = 0; i < sizeof bytes; ++i) {
        bytes[i] ^= 1;
        assert(!app_waste_wire_decode(bytes, sizeof bytes, &decoded));
        bytes[i] ^= 1;
    }
    display.summary.supported = APP_WASTE_LEGACY_ALL;
    assert(!app_waste_wire_encode(&display, bytes));
    display.summary.supported = APP_WASTE_ALL;
    display.manual = true;
    display.stale = false;
    display.last_sync = 0;
    assert(app_waste_wire_encode(&display, bytes) && bytes[0] == 2 && (bytes[1] & 64));
    assert(app_waste_wire_decode(bytes, sizeof bytes, &decoded) && decoded.manual && !decoded.stale);
    app_waste_display_publish(&display);app_waste_display_get(&decoded);
    assert(decoded.summary.count==3);app_waste_display_clear();app_waste_display_get(&decoded);
    assert(!decoded.enabled&&!decoded.summary.count);
    char name[192];memset(name,'a',94);strcpy(name+94,"őü");
    app_waste_display_name(decoded.town,name);assert(strlen(decoded.town)==94);
    app_config_t cfg;
    app_config_set_defaults(&cfg);assert(!cfg.waste.enabled&&cfg.waste.show_master&&cfg.waste.cutoff_minute==480);
    char error[128];
    const char custom[] = "{\"project\":{\"language\":\"hu\"},\"wifi\":{\"ssid\":\"test\"},\"mqtt\":{\"broker\":\"localhost\"},\"waste\":{\"provider\":\"custom\",\"enabled\":1}}";
    assert(app_config_parse_json(custom, strlen(custom), &cfg, error, sizeof error) == ESP_OK);
    assert(cfg.waste.enabled && !strcmp(cfg.waste.provider, "custom") && !cfg.waste.town[0]);
    const char invalid[] = "{\"wifi\":{\"ssid\":\"test\"},\"mqtt\":{\"broker\":\"localhost\"},\"waste\":{\"provider\":\"other\",\"enabled\":1}}";
    assert(app_config_parse_json(invalid, strlen(invalid), &cfg, error, sizeof error) != ESP_OK);
    puts("PASS: waste display wire CRC, 30-day rollover, UTF-8, atomic snapshot, defaults");
}
