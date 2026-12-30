/* Csak az ellenőrzött, éles adatforrások kerülhetnek ebbe a listába. */
#include "app_waste_provider.h"

#include <string.h>

const app_waste_provider_t *app_waste_provider_find(const char *id)
{
    static const app_waste_provider_t *const providers[] = {
        &app_waste_vertikal,
    };
    if (!id) return NULL;
    for (unsigned i = 0; i < sizeof providers / sizeof providers[0]; ++i) {
        if (!strcmp(id, providers[i]->id)) return providers[i];
    }
    return NULL;
}
