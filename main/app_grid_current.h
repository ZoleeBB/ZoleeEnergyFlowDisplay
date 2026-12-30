#pragma once

#include <math.h>
#include <stdint.h>

/* A teljes sáv 125% terhelésig tart; a szaggatott határ 80%-nál áll. */
#define APP_GRID_CURRENT_BAR_MAX 1000
#define APP_GRID_CURRENT_LIMIT_MARK 800
#define APP_GRID_CURRENT_POPUP_US 300000000LL

static inline unsigned app_grid_current_bar(double amps, double breaker)
{
    if (!isfinite(amps) || !isfinite(breaker) || breaker <= 0)
        return 0;
    double position = fabs(amps) / breaker * APP_GRID_CURRENT_LIMIT_MARK;
    return (unsigned)lround(fmin(APP_GRID_CURRENT_BAR_MAX, position));
}

/* A zöld, citromsárga és narancs csomópontok között folytonos az átmenet;
 * 95%-tól a teljes kitöltés piros (nem csak a sáv vége). */
static inline uint32_t app_grid_current_color(double amps, double breaker)
{
    if (!isfinite(amps) || !isfinite(breaker) || breaker <= 0)
        return 0x8293A3;
    double ratio = fabs(amps) / breaker;
    if (ratio >= 0.95)
        return 0xF52232;
    const uint32_t colors[] = {0x16B854, 0xF4DE22, 0xFF8A15, 0xF52232};
    unsigned i = ratio < 0.5 ? 0 : ratio < 0.8 ? 1 : 2;
    const double stops[] = {0, 0.5, 0.8, 0.95};
    double t = (ratio - stops[i]) / (stops[i + 1] - stops[i]);
    uint32_t result = 0;
    for (unsigned shift = 0; shift <= 16; shift += 8)
    {
        int a = (colors[i] >> shift) & 255, b = (colors[i + 1] >> shift) & 255;
        result |= (uint32_t)lround(a + (b - a) * t) << shift;
    }
    return result;
}
