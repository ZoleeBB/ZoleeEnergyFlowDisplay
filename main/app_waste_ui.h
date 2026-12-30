#pragma once
#include "lvgl.h"
#include <stdbool.h>

/* Az ikonok sorrendje: autó, inaktív autó, kommunális, szelektív, zöld, fa.
 * Null értékhez a központi flashből érkezik a natív kép. */
#define APP_WASTE_UI_ICONS 6
void app_waste_ui_bind(lv_obj_t *parent, lv_obj_t *screen, int x, int y, bool night, bool hu, bool compact,
                       const lv_image_dsc_t *const overrides[APP_WASTE_UI_ICONS],
                       lv_obj_t *subtitle, lv_obj_t *subtitle_shadow);
void app_waste_ui_update(bool allowed);
void app_waste_ui_night(bool night);
void app_waste_ui_close(void);
/* A képernyő törlése után, mielőtt a téma képei felszabadulnak. */
void app_waste_ui_reset(void);
