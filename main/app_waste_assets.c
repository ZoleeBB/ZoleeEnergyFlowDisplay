/* Natív, közvetlenül LVGL által használható szín- és alfa-síkok a flashben. */
#include "app_waste_assets.h"

#define WASTE_IMAGE(name, width, height) \
    _Static_assert(sizeof(waste_pixels_##name) == (width) * (height) * 3, "RGB565A8 size"); \
    const lv_image_dsc_t app_waste_icon_##name = { \
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8, \
                   .w = width, .h = height, .stride = (width) * 2}, \
        .data_size = sizeof(waste_pixels_##name), .data = waste_pixels_##name \
    }
#include "app_waste_icon_data.inc"
#undef WASTE_IMAGE
