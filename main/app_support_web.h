#pragma once

#include <stdbool.h>
#include <string.h>

#include "esp_http_server.h"
#include "app_config.h"
#include "app_support_links.h"

/* Közös támogatási blokk: nincs fizetési kérés, háttérkapcsolat vagy kijelzőállapot.
 * A kicsinyített logó is a flashben lévő HTML része, de nyelvtől független: egyetlen
 * példányban tároljuk, és a kártya két fele közé küldjük. A darabok közvetlenül a
 * flashből mennek, nem a sendf() verempufferén át; a PNG-t a böngésző dekódolja. */
static inline esp_err_t app_web_send_support(httpd_req_t *req, bool hu)
{
    const char *head = hu ? app_support_card_hu : app_support_card_en;
    const char *tail = hu ? app_support_card_hu_tail : app_support_card_en_tail;
    if (!head[0]) {
        return ESP_OK;
    }
    esp_err_t result = httpd_resp_send_chunk(req, head, strlen(head));
    if (result == ESP_OK && app_support_logo[0]) {
        result = httpd_resp_send_chunk(req, app_support_logo, strlen(app_support_logo));
    }
    if (result == ESP_OK && tail[0]) {
        result = httpd_resp_send_chunk(req, tail, strlen(tail));
    }
    return result;
}

/* A menü a flashből, az aktív adatforrás linkjével kerül a válaszba. */
static inline esp_err_t app_web_send_mode_nav(httpd_req_t *req, const char *text, size_t len,
                                          bool hu, app_data_mode_t mode)
{
    static const char loxone[] = "<a href='/loxone' data-nav='loxone'>Loxone</a>";
    const char *slot = mode == APP_DATA_LOXONE ? NULL : strstr(text, loxone);
    if (!slot || (size_t)(slot - text) + sizeof(loxone) - 1 > len)
        return httpd_resp_send_chunk(req, text, len);
    esp_err_t result = slot == text ? ESP_OK : httpd_resp_send_chunk(req, text, slot - text);
    if (result == ESP_OK && mode == APP_DATA_INVERTER) {
        const char *link = hu ? "<a href='/inverter' data-nav='inverter'>Inverter beállítások</a>" :
                                "<a href='/inverter' data-nav='inverter'>Inverter settings</a>";
        result = httpd_resp_send_chunk(req, link, strlen(link));
    }
    const char *tail = slot + sizeof(loxone) - 1;
    if (result == ESP_OK && tail < text + len)
        result = httpd_resp_send_chunk(req, tail, (text + len) - tail);
    return result;
}

/* A helyi Slave konfigurációban nincs szolgáltató vagy helyválasztás. */
static inline esp_err_t app_web_send_nav(httpd_req_t *req,const char *text,size_t len,bool hu,app_data_mode_t mode)
{
    if(mode!=APP_DATA_SLAVE)return app_web_send_mode_nav(req,text,len,hu,mode);
    const char *slot=strstr(text,"<a href='/waste' data-nav='waste'>");
    if(!slot || (size_t)(slot-text)>=len)return app_web_send_mode_nav(req,text,len,hu,mode);
    const char *end=strstr(slot,"</a>");
    if(!end || (size_t)(end+4-text)>len)return app_web_send_mode_nav(req,text,len,hu,mode);
    esp_err_t result=app_web_send_mode_nav(req,text,slot-text,hu,mode);
    if(result==ESP_OK && end+4<text+len)
        result=httpd_resp_send_chunk(req,end+4,text+len-(end+4));
    return result;
}

/* Az oldalt másolás és új heapfoglalás nélkül, a jelölt helyen egészítjük ki.
 * Üres linkkonfigurációval az eredeti oldal marad elérhető; nincs hibás gomb.
 * Az első küldési hibánál leállunk, a sikeres chunked választ egyszer zárjuk. */
static inline esp_err_t app_web_send_template(httpd_req_t *req, const char *page, bool hu, app_data_mode_t mode)
{
    static const char marker[] = "<!--APP_SUPPORT-->";
    const char *slot = strstr(page, marker);
    const char *card = hu ? app_support_card_hu : app_support_card_en;
    if (!slot || (mode == APP_DATA_LOXONE && !card[0])) {
        return httpd_resp_sendstr(req, page);
    }
    esp_err_t result = ESP_OK;
    if (slot != page) {
        result = app_web_send_nav(req, page, slot - page, hu, mode);
    }
    if (result == ESP_OK) {
        result = app_web_send_support(req, hu);
    }
    const char *tail = slot + sizeof(marker) - 1;
    if (result == ESP_OK && tail[0]) {
        result = httpd_resp_send_chunk(req, tail, strlen(tail));
    }
    if (result == ESP_OK) {
        result = httpd_resp_send_chunk(req, NULL, 0);
    }
    return result;
}
