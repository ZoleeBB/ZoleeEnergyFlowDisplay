/* Natív, közvetlenül LVGL által használható szín- és alfa-síkok a flashben. */
#include "app_waste_assets.h"

/* A Windows-szimulátor és a RISC-V firmware is azonos, igazított képeket kap. */
#if defined(_MSC_VER)
#define WASTE_ALIGN __declspec(align(4))
#else
#define WASTE_ALIGN __attribute__((aligned(4)))
#endif

#define WASTE_IMAGE(name, width, height) \
    _Static_assert(sizeof(waste_pixels_##name) == (width) * (height) * 3, "RGB565A8 size"); \
    const lv_image_dsc_t app_waste_icon_##name = { \
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8, \
                   .w = width, .h = height, .stride = (width) * 2}, \
        .data_size = sizeof(waste_pixels_##name), .data = waste_pixels_##name \
    }
#include "app_waste_icon_data.inc"
#include "app_waste_extra_icon_data.inc"
#undef WASTE_IMAGE
#undef WASTE_ALIGN

#ifndef APP_WASTE_COMPACT_ONLY
/* A nagy címképes grafika közvetlenül a flashből olvasható, dekódolás
 * és futásidejű képpuffer nélkül. A 4B firmware nem tartalmazza. */
extern const uint8_t _binary_waste_popup_rgb565a8_start[];
const lv_image_dsc_t app_waste_popup_art = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8,
        .w = 330, .h = 220, .stride = 660,
    },
    .data_size = 330U * 220U * 3U,
    .data = _binary_waste_popup_rgb565a8_start,
};
#endif
