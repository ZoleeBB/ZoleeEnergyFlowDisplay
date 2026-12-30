#pragma once

#include "app_waste_calendar.h"
#include <stddef.h>

/* A szolgáltató állományát nem kell a memóriába másolni. A feldolgozó a
 * staged SD-fájlt kis blokkokban olvassa; -1 I/O-hiba, 0 EOF. */
typedef struct {
    int (*read)(void *context, uint8_t *buffer, size_t capacity);
    bool (*rewind)(void *context);
    void *context;
} app_waste_reader_t;

typedef struct {
    const char *town;
    const char *street;
    const char *district;
} app_waste_place_t;

typedef enum {
    APP_WASTE_OK = 0,
    APP_WASTE_INVALID_FILE,
    APP_WASTE_NOT_FOUND,
    APP_WASTE_NEED_DISTRICT,
    APP_WASTE_IO_ERROR,
    APP_WASTE_NO_MEMORY,
} app_waste_result_t;

typedef struct {
    const char *id;
    bool (*url)(unsigned year, char *out, size_t capacity);
    /* Hiba esetén az out érintetlen marad: a korábban ellenőrzött naptár
     * nem írható felül hibás vagy csonka internetes válasszal. */
    app_waste_result_t (*extract)(app_waste_reader_t reader, unsigned year,
                                  const app_waste_place_t *place, app_waste_year_t *out);
} app_waste_provider_t;

extern const app_waste_provider_t app_waste_vertikal;
